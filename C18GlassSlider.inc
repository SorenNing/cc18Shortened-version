// Include immediately before C18GlassWalk. YES claims a slider subtree,
// including an unrecognised layout: never let the generic walker mask its fill.
@interface C18SliderColorLease : NSObject
@property(nonatomic,weak) UIView *anchor;
@property(nonatomic,strong) UIColor *saved;
@property(nonatomic,strong) UIColor *clear;
- (void)restore;
@end
@implementation C18SliderColorLease
- (void)restore {
    if (_saved && [_anchor.backgroundColor isEqual:_clear]) _anchor.backgroundColor=_saved;
    _saved=nil;
}
- (void)dealloc { [self restore]; }
@end

static BOOL C18SliderDarkBase(UIView *v) {
    CGFloat r,g,b,a;
    UIColor *color=[v.backgroundColor resolvedColorWithTraitCollection:v.traitCollection];
    return [color getRed:&r green:&g blue:&b alpha:&a] && a>0.01 &&
        MAX(MAX(r,g),b)<=0.35 && MAX(MAX(r,g),b)-MIN(MIN(r,g),b)<=0.05;
}
static BOOL C18SliderWithin(id v, UIView *root) {
    return [v isKindOfClass:UIView.class] && (v==root || [v isDescendantOfView:root]);
}
static BOOL C18SliderRelated(UIView *a, UIView *b) {
    return b && (C18SliderWithin(a,b) || C18SliderWithin(b,a));
}
static BOOL C18SliderOnTrack(UIView *v, UIView *slider, UIView *fill, UIView *glyph) {
    if (v==slider || !C18SliderWithin(v,slider) || C18SliderRelated(v,fill) ||
        C18SliderRelated(v,glyph) || !C18GlassCoveringSurface(v,slider)) return NO;
    for (UIView *p=v; p!=slider; p=p.superview) {
        if (p.hidden || [p isKindOfClass:C18GlassView.class] || [p isKindOfClass:UIControl.class] ||
            [p isKindOfClass:UIImageView.class] || [p isKindOfClass:UILabel.class]) return NO;
    }
    return YES;
}

// Do not rely on an un-seen binding being detached by the shell sweep: that
// sweep deliberately preserves live anchors during native reparenting.
@interface C18SliderSelection : NSObject
@property(nonatomic,weak) C18GlassBinding *binding;
@property(nonatomic,weak) C18SliderColorLease *colorLease;
@end
@implementation C18SliderSelection
@end
static char c18SliderSelectionKey;
static void C18SliderTrack(UIView *slider, UIView *scope, NSMutableSet<UIView *> *seen) {
    if (!C18GlassVisibleInModule(slider,scope)) return;
    UIView *fill=C18FiveObject(slider,sel_registerName("valueIndicatorClippingView"));
    UIView *glyph=C18FiveObject(slider,sel_registerName("glyphContainerView"));
    if (!C18SliderWithin(fill,slider) || fill==slider) fill=nil;
    if (!C18SliderWithin(glyph,slider) || glyph==slider) glyph=nil;
    UIView *bg=C18FiveObject(slider,sel_registerName("backgroundView"));
    if (!C18SliderWithin(bg,slider)) bg=C18GlassIvar(slider,"_backgroundView");
    BOOL explicitBG=C18SliderOnTrack(bg,slider,fill,glyph);
    UIView *anchor=nil;
    // Legacy restyle inserts the named material below the slider's content;
    // the factory variant can live under a native layout wrapper instead.
    NSMutableArray<UIView *> *todo=[NSMutableArray arrayWithObject:slider];
    NSUInteger budget=96;
    BOOL ambiguous=NO;
    while (todo.count && budget && !ambiguous) {
        UIView *p=todo.lastObject; [todo removeLastObject];
        for (UIView *v in p.subviews) {
            if (!budget) break;
            --budget;
            if (v.hidden || v==fill || v==glyph || [v isKindOfClass:C18GlassView.class]) continue;
            if (C18GlassIsMaterial(v)) {
                if (C18GlassSliderMaterial(v) && C18SliderOnTrack(v,slider,fill,glyph) &&
                    C18GlassDedicatedMaterial(v) && !v.interactions.count) {
                    if (anchor) { ambiguous=YES; break; }
                    anchor=v;
                }
            } else if (v.class==UIView.class) [todo addObject:v];
        }
    }
    if (ambiguous || !budget) anchor=nil;
    if (!anchor && explicitBG && C18GlassDedicatedMaterial(bg) && !bg.interactions.count) anchor=bg;
    C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
    C18GlassBinding *old=selection.binding;
    BOOL inside=NO;
    if (!anchor && !ambiguous && budget) {
        // No geometry-only fallback. Accept a confirmed background getter's
        // plain color, or the adopted slider's own color with separate fill.
        UIView *base=(explicitBG && bg.class==UIView.class) ? bg : (!bg && fill ? slider : nil);
        C18SliderColorLease *lease=selection.colorLease;
        if (base && (C18SliderDarkBase(base) || (lease.anchor==base && lease.saved &&
            [base.backgroundColor isEqual:lease.clear]))) { anchor=base; inside=YES; }
    }
    if (old && (old.anchor!=anchor || old.inside!=inside)) C18GlassDetach(old);
    if (!anchor) return;
    C18GlassBind(anchor,scope,!inside,inside,anchor.layer.cornerRadius,seen);
    C18GlassBinding *binding=objc_getAssociatedObject(anchor,&bindingKey);
    if (!binding || ![seen containsObject:anchor]) return;
    if (!selection) {
        selection=[C18SliderSelection new];
        objc_setAssociatedObject(slider,&c18SliderSelectionKey,selection,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    selection.binding=binding;
    if (!inside) return;
    // The glass is below all native subviews. Never clear a slider layer's
    // mask, contents, filters or opacity. Release only the color we own.
    C18SliderColorLease *lease=selection.colorLease;
    if (!lease) {
        lease=[C18SliderColorLease new]; lease.anchor=anchor; lease.clear=UIColor.clearColor;
        selection.colorLease=lease;
        void (^previous)(C18GlassView *)=binding.glass.readinessChanged;
        // The callback is the sole strong owner after this visit. Detach
        // clears it synchronously, restoring even on presentation dismissal.
        binding.glass.readinessChanged=^(C18GlassView *glass) {
            if (previous) previous(glass);
            UIView *v=lease.anchor;
            if (!glass.ready) [lease restore];
            else if (C18SliderDarkBase(v)) { lease.saved=v.backgroundColor; v.backgroundColor=lease.clear; }
        };
    }
    if (anchor.subviews.firstObject!=binding.glass) [anchor sendSubviewToBack:binding.glass];
    if (binding.glass.ready && C18SliderDarkBase(anchor)) {
        lease.saved=anchor.backgroundColor; anchor.backgroundColor=lease.clear;
    }
}

static BOOL C18GlassVisitSlider(UIView *view,UIView *scope,NSMutableSet<UIView *> *seen) {
    if (C18GlassIs(view,"C18BrightnessView")) {
        UIView *slider=C18GlassIvar(view,"_slider");
        if (slider!=view && C18SliderWithin(slider,view)) C18SliderTrack(slider,scope,seen);
    } else if (C18GlassIs(view,"C18VolumeView")) {
        UIView *volume=C18GlassIvar(view,"_volumeView");
        id sliders=C18FiveObject(view,sel_registerName("_sliders"));
        if (C18SliderWithin(volume,view) && [sliders isKindOfClass:NSArray.class])
            for (UIView *slider in sliders) if (C18SliderWithin(slider,volume)) C18SliderTrack(slider,scope,seen);
    } else if (view==scope && (C18GlassSliderView(view) || C18GlassIs(view,"MRUContinuousSliderView"))) {
        C18SliderTrack(view,scope,seen);
    } else return NO;
    return YES;
}
