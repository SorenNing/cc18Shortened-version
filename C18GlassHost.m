#import "C18GlassHost.h"
#import "C18GlassView.h"
#import "C18HookRuntime.h"
#import "C18Five.h"
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <math.h>

extern void MSHookMessageEx(Class, SEL, IMP, IMP *);

typedef struct { const char *name; const char *ivar; BOOL material; } C18GlassTarget;
static const C18GlassTarget targets[] = {
    {"C18ModuleView", "_platter", YES},
    {"C18ConnectivityView", "_backgroundMaterial", YES},
    {"C18NowPlayingView", "_material", YES},
    {"C18ButtonModuleView", "_platter", YES},
    {"C18FocusView", "_background", YES},
    {"C18FocusButton", "_normal", NO},
    {"C18RoundButton", "_normalBackground", NO},
    {"C18Tile", "_material", YES},
    {"C18HomeView", "_platter", YES},
    {"C18HomeTile", "_platter", YES},
    {"C18EffectControl", "_backgroundView", YES},
    {"C18BrightnessView", NULL, NO},
    {"C18VolumeView", NULL, NO},
    {"C18FocusTile", NULL, NO}
};
static Class targetClasses[sizeof(targets)/sizeof(*targets)];
static NSHashTable *bindings;
static char bindingKey;
static Class materialClass;

@interface C18GlassBinding : NSObject
@property(nonatomic, weak) UIView *anchor;
@property(nonatomic, weak) UIView *module;
@property(nonatomic, strong) C18GlassView *glass;
@property(nonatomic, strong) CALayer *blank;
@property(nonatomic, strong) CALayer *originalMask;
@property(nonatomic) BOOL replace;
@end

static BOOL C18GlassFiniteRect(CGRect r) {
    return isfinite(r.origin.x) && isfinite(r.origin.y) && isfinite(r.size.width) &&
           isfinite(r.size.height) && r.size.width >= 2 && r.size.height >= 2;
}
static BOOL C18GlassIs(id view, const char *name) {
    Class c=objc_getClass(name);
    return c && [view isKindOfClass:c];
}
static id C18GlassIvar(id object, const char *name) {
    if (!object || !name) return nil;
    Ivar ivar=class_getInstanceVariable(object_getClass(object),name);
    const char *type=ivar ? ivar_getTypeEncoding(ivar) : NULL;
    return type && type[0]=='@' && type[1]!='?' ? object_getIvar(object,ivar) : nil;
}
static BOOL C18GlassVisibleInModule(UIView *view, UIView *module) {
    if (!view.window || !module.window || view.window!=module.window) return NO;
    BOOL inside=NO;
    for (UIView *v=view; v; v=v.superview) {
        if (v.hidden || v.alpha<=0.01) return NO;
        if (v==module) inside=YES;
        if (v==view.window) return inside;
    }
    return NO;
}
static BOOL C18GlassIsMaterial(id view) {
    return materialClass && [view isKindOfClass:materialClass];
}
static void C18GlassRestoreMask(C18GlassBinding *b) {
    if (b.blank && b.anchor.layer.mask==b.blank) b.anchor.layer.mask=b.originalMask;
    b.originalMask=nil;
}
static void C18GlassDetach(C18GlassBinding *b) {
    if (!b) return;
    C18GlassRestoreMask(b);
    b.glass.readinessChanged=nil;
    [b.glass removeFromSuperview];
    if (b.anchor) objc_setAssociatedObject(b.anchor,&bindingKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [bindings removeObject:b];
}
static void C18GlassApplyVisibility(C18GlassBinding *b) {
    UIView *a=b.anchor;
    if (!a || !b.module || !b.glass.superview || a.window!=b.glass.window ||
        !C18FiveIsPresented() || !b.glass.ready || !C18GlassVisibleInModule(a,b.module) ||
        (b.replace && (a.superview!=b.glass.superview || a.alpha<0.999))) {
        C18GlassRestoreMask(b);
        b.glass.hidden=YES;
        return;
    }
    // Touch only a verified, dedicated background. Preserve any pre-existing
    // mask, and never restore over a mask installed later by native code.
    if (b.replace && (!b.blank || a.layer.mask!=b.blank)) {
        b.originalMask=a.layer.mask;
        if (!b.blank) b.blank=[CALayer layer]; // zero extent, no contents
        a.layer.mask=b.blank;
    }
    if (b.glass.hidden) b.glass.hidden=NO;
}
@implementation C18GlassBinding
- (void)dealloc {
    [self.glass removeFromSuperview];
}
@end

static void C18GlassBind(UIView *anchor, UIView *module, BOOL replace, BOOL inside,
                         CGFloat corner, NSMutableSet<UIView *> *seen) {
    if (![anchor isKindOfClass:UIView.class] || !C18GlassVisibleInModule(anchor,module) ||
        !C18GlassFiniteRect(anchor.bounds) || !isfinite(corner)) return;
    UIView *parent=inside ? anchor : anchor.superview;
    if (!parent || (!inside && !CATransform3DIsAffine(anchor.layer.transform))) return;
    C18GlassBinding *b=objc_getAssociatedObject(anchor,&bindingKey);
    if (b && (b.glass.superview!=parent || b.replace!=replace || b.module!=module)) {
        C18GlassDetach(b);
        b=nil;
    }
    [seen addObject:anchor];
    if (!b) {
        b=[C18GlassBinding new];
        b.anchor=anchor; b.module=module; b.replace=replace;
        b.glass=[[C18GlassView alloc] initWithFrame:CGRectZero];
        b.glass.hidden=YES;
        b.glass.accessibilityElementsHidden=YES;
        b.glass.isAccessibilityElement=NO;
        __weak C18GlassBinding *weakBinding=b;
        b.glass.readinessChanged=^(__unused C18GlassView *view) {
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            C18GlassApplyVisibility(weakBinding);
            [CATransaction commit];
        };
        objc_setAssociatedObject(anchor,&bindingKey,b,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (!bindings) bindings=[NSHashTable weakObjectsHashTable];
        [bindings addObject:b];
        if (inside) [parent insertSubview:b.glass atIndex:0];
        else [parent insertSubview:b.glass aboveSubview:anchor];
    } else if (!inside) {
        NSArray *order=parent.subviews;
        NSUInteger i=[order indexOfObjectIdenticalTo:anchor];
        if (i!=NSNotFound && (i+1>=order.count || order[i+1]!=b.glass))
            [parent insertSubview:b.glass aboveSubview:anchor];
    }
    // Match the real affine geometry, not the bounding box after rotation;
    // a vertical slider may be hosted inside a rotated native rotor.
    if (inside) {
        if (!CGRectEqualToRect(b.glass.frame,anchor.bounds)) b.glass.frame=anchor.bounds;
    } else {
        if (!CGAffineTransformEqualToTransform(b.glass.transform,anchor.transform)) b.glass.transform=anchor.transform;
        if (!CGPointEqualToPoint(b.glass.layer.anchorPoint,anchor.layer.anchorPoint)) b.glass.layer.anchorPoint=anchor.layer.anchorPoint;
        if (!CGRectEqualToRect(b.glass.bounds,anchor.bounds)) b.glass.bounds=anchor.bounds;
        if (!CGPointEqualToPoint(b.glass.layer.position,anchor.layer.position)) b.glass.layer.position=anchor.layer.position;
        if (b.glass.layer.zPosition!=anchor.layer.zPosition) b.glass.layer.zPosition=anchor.layer.zPosition;
    }
    b.glass.glassCornerRadius=corner;
    C18GlassApplyVisibility(b);
}

static BOOL C18GlassSliderMaterial(UIView *view) {
    if (!C18GlassIsMaterial(view)) return NO;
    id group=C18FiveObject(view,sel_registerName("groupNameBase"));
    return [group isKindOfClass:NSString.class] && [group isEqualToString:@"ControlCenterModuleBackground"];
}
static BOOL C18GlassSliderView(id view) {
    return C18GlassIs(view,"CCUIBaseSliderView") || C18GlassIs(view,"CCUIContinuousSliderView") ||
        C18GlassIs(view,"CCUISteppedSliderView") || C18GlassIs(view,"MediaControlsVolumeSliderView");
}
static CGFloat C18GlassNativeRadius(UIView *view) {
    CGFloat r=view.layer.cornerRadius;
    SEL selector=sel_registerName("_cornerRadius");
    if (r<=0 && C18GlassIs(view,"C18ModuleView") && C18HookCanInstall(object_getClass(view),selector,"d",@[]))
        r=((CGFloat(*)(id,SEL))objc_msgSend)(view,selector);
    return r;
}
static UIView *C18GlassExplicitSurface(UIView *view) {
    for (NSUInteger i=0;i<sizeof(targets)/sizeof(*targets);i++) {
        if (!targets[i].ivar || !targetClasses[i] || ![view isKindOfClass:targetClasses[i]]) continue;
        id leaf=C18GlassIvar(view,targets[i].ivar);
        if (![leaf isKindOfClass:UIView.class] || ![leaf isDescendantOfView:view]) continue;
        if (targets[i].material && !C18GlassIsMaterial(leaf)) continue;
        return leaf;
    }
    return nil;
}

// Traverse only the contents of modules supplied by the live CC18 Shell.
// Never traverse SpringBoard's window, edit controls or the Settings UI.
static BOOL C18GlassCoveringSurface(UIView *surface, UIView *host) {
    CGRect a=[host convertRect:surface.bounds fromView:surface];
    CGRect b=host.bounds;
    return C18GlassFiniteRect(a) && C18GlassFiniteRect(b) &&
        CGRectContainsRect(CGRectInset(a,-2,-2),b);
}
static void C18GlassWalk(UIView *view, UIView *scope, BOOL slider,
                        NSMutableSet<UIView *> *seen, NSUInteger depth, NSUInteger *budget) {
    if (!view || depth>32 || !*budget || [view isKindOfClass:C18GlassView.class] ||
        !C18GlassVisibleInModule(view,scope)) return;
    --*budget;
    BOOL currentSlider=C18GlassSliderView(view);
    slider = slider || currentSlider || C18GlassIs(view,"C18BrightnessView") || C18GlassIs(view,"C18VolumeView");
    UIView *leaf=C18GlassExplicitSurface(view);
    if (leaf) C18GlassBind(leaf,scope,YES,NO,leaf.layer.cornerRadius,seen);
    if (slider && C18GlassSliderMaterial(view)) {
        C18GlassBind(view,scope,YES,NO,view.layer.cornerRadius,seen);
        return;
    }
    if (currentSlider) {
        // Some slider versions expose a system background getter instead of
        // the CC18 replacement group. Only a dedicated, full-size material is
        // eligible; never the valueIndicatorClippingView or glyph container.
        UIView *background=C18FiveObject(view,sel_registerName("backgroundView"));
        if (C18GlassIsMaterial(background) && background.superview==view &&
            C18GlassCoveringSurface(background,view)) {
            C18GlassBind(background,scope,YES,NO,background.layer.cornerRadius,seen);
        }
    }
    for (UIView *child in [view.subviews copy]) {
        if (child==leaf) continue;
        C18GlassWalk(child,scope,slider,seen,depth+1,budget);
    }
    if (currentSlider) {
        // Last resort for a native slider without an exposed pure background:
        // add a noninteractive backing under its contents, without suppressing
        // any unknown native view or interfering with its fill or gesture.
        BOOL found=NO;
        for (UIView *anchor in seen) {
            if (anchor!=view && [anchor isDescendantOfView:view]) { found=YES; break; }
        }
        if (!found) {
            CGFloat r=view.layer.cornerRadius;
            if (r<=0) r=fmin(view.bounds.size.width,view.bounds.size.height)/2;
            C18GlassBind(view,scope,NO,YES,r,seen);
        }
    }
}

static BOOL C18GlassHasCoveringBinding(UIView *host, NSSet<UIView *> *seen) {
    for (UIView *anchor in seen) {
        if ((anchor==host || [anchor isDescendantOfView:host]) &&
            C18GlassCoveringSurface(anchor,host)) return YES;
    }
    return NO;
}

// An unambiguous, dedicated backing must be first in the module, cover
// the whole card, and have no interactive or sibling content inside it.
static UIView *C18GlassPrimaryBacking(UIView *host) {
    UIView *first=nil;
    for (UIView *child in host.subviews) {
        if (![child isKindOfClass:C18GlassView.class]) { first=child; break; }
    }
    if (!C18GlassIsMaterial(first) || first.userInteractionEnabled ||
        !C18GlassVisibleInModule(first,host) || !C18GlassCoveringSurface(first,host)) return nil;
    return first;
}

static BOOL refreshing;
static BOOL pending;
void C18GlassRefreshModules(id shell) {
    if (!NSThread.isMainThread || !shell || shell!=C18FiveLiveShell() || refreshing) return;
    id list=C18FiveObject(shell,sel_registerName("moduleViews"));
    if (![list isKindOfClass:NSArray.class]) return;
    refreshing=YES;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    @try {
        NSMutableSet<UIView *> *seen=[NSMutableSet set];
        NSMutableArray *modules=[list mutableCopy];
        id expanded=C18GlassIvar(shell,"_expandedModule");
        if ([expanded isKindOfClass:UIView.class] && [modules indexOfObjectIdenticalTo:expanded]==NSNotFound)
            [modules addObject:expanded];
        for (UIView *wrapper in modules) {
            if (![wrapper isKindOfClass:UIView.class]) continue;
            UIView *content=C18FiveObject(wrapper,sel_registerName("contentView"));
            if ([content isKindOfClass:UIView.class] && content.window) {
                NSUInteger budget=2048;
                C18GlassWalk(content,content,NO,seen,0,&budget);
                if (!C18GlassHasCoveringBinding(content,seen) && C18GlassVisibleInModule(content,content)) {
                    UIView *background=C18GlassPrimaryBacking(content);
                    if (background)
                        C18GlassBind(background,content,YES,NO,background.layer.cornerRadius,seen);
                    else {
                        // Keep unknown content intact; this is only a visual fallback.
                        CGFloat radius=C18GlassNativeRadius(wrapper);
                        C18GlassBind(content,content,NO,YES,radius,seen);
                    }
                }
            } else {
                UIView *leaf=C18GlassExplicitSurface(wrapper);
                if (leaf) C18GlassBind(leaf,wrapper,YES,NO,leaf.layer.cornerRadius,seen);
            }
        }
        for (C18GlassBinding *b in bindings.allObjects) {
            if (!b.anchor || ![seen containsObject:b.anchor]) C18GlassDetach(b);
        }
    } @finally {
        [CATransaction commit];
        refreshing=NO;
    }
}
void C18GlassEndPresentation(void) {
    if (!NSThread.isMainThread) return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    for (C18GlassBinding *b in bindings.allObjects) C18GlassDetach(b);
    [CATransaction commit];
}
static void C18GlassQueueRefresh(void) {
    if (!NSThread.isMainThread || pending || refreshing || !C18FiveIsPresented()) return;
    pending=YES;
    const NSUInteger generation=C18FivePresentationGeneration();
    dispatch_async(dispatch_get_main_queue(), ^{
        pending=NO;
        id shell=C18FiveLiveShell();
        if (shell && generation==C18FivePresentationGeneration()) C18GlassRefreshModules(shell);
    });
}
#define C18_GLASS_LAYOUT(N) \
    static IMP c18Original##N; \
    static void c18Layout##N(id view, SEL cmd) { \
        if (c18Original##N) ((void(*)(id,SEL))c18Original##N)(view,cmd); \
        C18GlassQueueRefresh(); \
    }
C18_GLASS_LAYOUT(0) C18_GLASS_LAYOUT(1) C18_GLASS_LAYOUT(2) C18_GLASS_LAYOUT(3)
C18_GLASS_LAYOUT(4) C18_GLASS_LAYOUT(5) C18_GLASS_LAYOUT(6) C18_GLASS_LAYOUT(7)
C18_GLASS_LAYOUT(8) C18_GLASS_LAYOUT(9) C18_GLASS_LAYOUT(10) C18_GLASS_LAYOUT(11)
C18_GLASS_LAYOUT(12) C18_GLASS_LAYOUT(13)
#undef C18_GLASS_LAYOUT
static IMP relayoutOriginal, expandOriginal, collapseOriginal, finishOriginal;
static void C18GlassRelayout(id shell,SEL cmd) {
    if (relayoutOriginal) ((void(*)(id,SEL))relayoutOriginal)(shell,cmd);
    C18GlassQueueRefresh();
}
static void C18GlassExpand(id shell,SEL cmd,id module) {
    if (expandOriginal) ((void(*)(id,SEL,id))expandOriginal)(shell,cmd,module);
    C18GlassQueueRefresh();
}
static void C18GlassCollapse(id shell,SEL cmd) {
    if (collapseOriginal) ((void(*)(id,SEL))collapseOriginal)(shell,cmd);
    C18GlassQueueRefresh();
}
static void C18GlassFinish(id shell,SEL cmd,id module,BOOL animated) {
    if (finishOriginal) ((void(*)(id,SEL,id,BOOL))finishOriginal)(shell,cmd,module,animated);
    C18GlassQueueRefresh();
}
void C18GlassInstall(void) {
    if (!NSThread.isMainThread) return;
    materialClass=objc_getClass("MTMaterialView");
    SEL selector=@selector(layoutSubviews);
#define C18_PAIR(N) {(IMP)c18Layout##N, &c18Original##N}
    const struct { IMP hook; IMP *original; } hooks[]={
        C18_PAIR(0),C18_PAIR(1),C18_PAIR(2),C18_PAIR(3),C18_PAIR(4),C18_PAIR(5),
        C18_PAIR(6),C18_PAIR(7),C18_PAIR(8),C18_PAIR(9),C18_PAIR(10),C18_PAIR(11),C18_PAIR(12),C18_PAIR(13)
    };
#undef C18_PAIR
    _Static_assert(sizeof(hooks)/sizeof(*hooks)==sizeof(targets)/sizeof(*targets),"host/hook mismatch");
    Class shell=objc_getClass("C18Shell");
    static BOOL shellInstalled[4];
    const struct {const char *name; IMP hook; IMP *original;} lifecycle[]={
        {"relayoutExpandedModule",(IMP)C18GlassRelayout,&relayoutOriginal},
        {"expandModuleView:",(IMP)C18GlassExpand,&expandOriginal},
        {"collapseExpandedModule",(IMP)C18GlassCollapse,&collapseOriginal},
        {"_finishCollapse:animated:",(IMP)C18GlassFinish,&finishOriginal}
    };
    for (NSUInteger i=0;i<4;i++) {
        if (shellInstalled[i]) continue;
        SEL sel=sel_registerName(lifecycle[i].name);
        NSArray *types=i==1 ? @[@"@"] : i==3 ? @[@"@",@"B"] : @[];
        if (!C18HookCanInstall(shell,sel,"v",types)) continue;
        shellInstalled[i]=YES;
        MSHookMessageEx(shell,sel,lifecycle[i].hook,lifecycle[i].original);
    }
    static BOOL installed[sizeof(targets)/sizeof(*targets)];
    for (NSUInteger i=0;i<sizeof(targets)/sizeof(*targets);i++) {
        if (installed[i]) continue;
        Class cls=objc_getClass(targets[i].name);
        targetClasses[i]=cls;
        if (!C18HookCanInstall(cls,selector,"v",@[])) continue;
        installed[i]=YES;
        MSHookMessageEx(cls,selector,hooks[i].hook,hooks[i].original);
    }
}
