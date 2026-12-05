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
        C18SliderRelated(v,glyph)) return NO;
    for (UIView *p=v; p!=slider; p=p.superview) {
        if ([p isKindOfClass:C18GlassView.class] || [p isKindOfClass:UIControl.class] ||
            [p isKindOfClass:UIImageView.class] || [p isKindOfClass:UILabel.class]) return NO;
    }
    return YES;
}

// Do not rely on an un-seen binding being detached by the shell sweep: that
// sweep deliberately preserves live anchors during native reparenting.
@interface C18SliderSelection : NSObject
@property(nonatomic,weak) C18GlassBinding *binding;
@property(nonatomic,weak) C18SliderColorLease *colorLease;
@property(nonatomic) BOOL followingGeometry;
@property(nonatomic) NSUInteger settledFrames;
@end
@implementation C18SliderSelection
@end
static char c18SliderSelectionKey;
static NSHashTable<UIView *> *c18SliderAnimating;
static CADisplayLink *c18SliderLink;
static NSUInteger c18SliderGeneration;
static CFTimeInterval c18SliderDeadline;
static CFTimeInterval c18SliderArmUntil;
static void C18SliderAlignLayer(UIView *slider, C18SliderSelection *selection, BOOL livePresentation);

static void C18SliderStopObserving(void) {
    [c18SliderLink invalidate]; c18SliderLink=nil;
    for (UIView *slider in c18SliderAnimating.allObjects) {
        C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
        if (selection.binding.sliderOwner!=slider) continue;
        C18SliderAlignLayer(slider,selection,NO);
        if (selection.followingGeometry) {
            [selection.binding.glass endTransitionGeometry];
            selection.followingGeometry=NO;
        }
    }
    [c18SliderAnimating removeAllObjects];
}

static BOOL C18SliderCanFollowAnchor(UIView *slider, UIView *anchor) {
    UIView *root=C18GlassIvar(C18FiveLiveShell(),"_root");
    return root && slider && anchor && slider.window && slider.window==anchor.window &&
        [slider isDescendantOfView:root] && [anchor isDescendantOfView:root];
}

static BOOL C18SliderOwnsReparentedBinding(C18GlassBinding *binding, UIView *root) {
    UIView *slider=binding.sliderOwner;
    UIView *anchor=binding.anchor;
    C18SliderSelection *selection=slider ? objc_getAssociatedObject(slider,&c18SliderSelectionKey) : nil;
    if (!binding || binding.inside || !root || binding.shellRoot!=root || !binding.module ||
        !slider || !anchor || selection.binding!=binding || objc_getAssociatedObject(anchor,&bindingKey)!=binding ||
        !C18SliderCanFollowAnchor(slider,anchor) || !C18GlassSliderMaterial(anchor) ||
        !C18GlassDedicatedMaterial(anchor) || anchor.interactions.count) return NO;
    UIView *fill=C18FiveObject(slider,sel_registerName("valueIndicatorClippingView"));
    UIView *glyph=C18FiveObject(slider,sel_registerName("glyphContainerView"));
    if (![fill isKindOfClass:UIView.class]) fill=nil;
    if (![glyph isKindOfClass:UIView.class]) glyph=nil;
    return !C18SliderRelated(anchor,fill) && !C18SliderRelated(anchor,glyph);
}

// During expand/collapse Control Center can reparent the native slider's
// backdrop independently of its slider host. Move our sibling overlay with
// that backdrop before sampling its presentation geometry, or it remains as
// a stale compact-state plate behind the expanded control.
static BOOL C18SliderRehomeGlass(C18GlassBinding *binding, UIView *anchor) {
    C18GlassView *glass=binding.glass;
    if (!glass || !anchor) return NO;
    UIView *host=binding.inside ? anchor : anchor.superview;
    if (!host) return NO;
    if (glass.superview!=host) {
        if (binding.inside) [host insertSubview:glass atIndex:0];
        else [host insertSubview:glass aboveSubview:anchor];
    } else if (!binding.inside) {
        NSArray *views=host.subviews;
        NSUInteger i=[views indexOfObjectIdenticalTo:anchor];
        if (i!=NSNotFound && (i+1>=views.count || views[i+1]!=glass))
            [host insertSubview:glass aboveSubview:anchor];
    }
    return glass.superview==host;
}

static void C18SliderAlignLayer(UIView *slider, C18SliderSelection *selection, BOOL livePresentation) {
    C18GlassBinding *binding=selection.binding;
    UIView *anchor=binding.anchor;
    C18GlassView *glass=binding.glass;
    // The anchor may temporarily leave the slider subtree while the native
    // expanded module reparents it. Keep following it as long as both views
    // remain in the active Control Center root and same window.
    if (!binding || binding.sliderOwner!=slider || !C18SliderCanFollowAnchor(slider,anchor) ||
        !C18SliderRehomeGlass(binding,anchor)) return;
    CALayer *layer=livePresentation ? (anchor.layer.presentationLayer ?: anchor.layer) : anchor.layer;
    if (!C18GlassFiniteRect(layer.bounds) || !CATransform3DIsAffine(layer.transform) ||
        !isfinite(layer.position.x) || !isfinite(layer.position.y)) return;
    CGFloat radius=layer.cornerRadius>0 ? layer.cornerRadius : C18GlassNativeRadius(anchor);
    if (!isfinite(radius)) radius=0;
    CGRect geometry=binding.inside ? (CGRect){CGPointZero,layer.bounds.size} : layer.bounds;
    if (livePresentation) {
        if (!CGRectEqualToRect(glass.bounds,geometry) || fabs(glass.glassCornerRadius-radius)>=0.01 || !glass.ready) {
            selection.followingGeometry=YES;
            [glass followTransitionBounds:geometry radius:radius];
        }
    } else if (selection.followingGeometry || !CGRectEqualToRect(glass.bounds,geometry) ||
               fabs(glass.glassCornerRadius-radius)>=0.01 || !glass.ready) {
        // Commit final bounds and radius in a single geometry handoff, not
        // two setters that can start independent intermediate raster requests.
        [glass followTransitionBounds:geometry radius:radius];
        [glass endTransitionGeometry];
    }
    if (binding.inside) {
        // Child already inherits the anchor transform; never apply it twice.
        glass.layer.transform=CATransform3DIdentity;
        glass.layer.anchorPoint=CGPointMake(0.5,0.5);
        glass.layer.position=CGPointMake(CGRectGetMidX(layer.bounds),CGRectGetMidY(layer.bounds));
    } else if (glass.superview==anchor.superview) {
        glass.layer.anchorPoint=layer.anchorPoint;
        glass.layer.position=layer.position;
        glass.layer.transform=layer.transform;
    }
}

@interface C18SliderSpringObserver : NSObject
- (void)tick:(CADisplayLink *)link;
@end
@implementation C18SliderSpringObserver
- (void)tick:(CADisplayLink *)link {
    if (link!=c18SliderLink) return;
    UIView *root=C18GlassIvar(C18FiveLiveShell(),"_root");
    if (!root || c18SliderGeneration!=C18FivePresentationGeneration() || CACurrentMediaTime()>c18SliderDeadline) {
        C18SliderStopObserving();
        return;
    }
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    for (UIView *slider in c18SliderAnimating.allObjects) {
        C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
        if (selection.binding && selection.binding.sliderOwner!=slider) {
            selection.binding=nil;
            [c18SliderAnimating removeObject:slider];
            continue;
        }
        UIView *anchor=selection.binding.anchor;
        if (!slider.window || ![slider isDescendantOfView:root] || !anchor) {
            C18SliderAlignLayer(slider,selection,NO);
            [selection.binding.glass endTransitionGeometry];
            selection.followingGeometry=NO;
            [c18SliderAnimating removeObject:slider];
            continue;
        }
        BOOL moving=CACurrentMediaTime()<c18SliderArmUntil || C18GlassChainInFlight(anchor);
        selection.settledFrames=C18GlassSettledFrames((unsigned)selection.settledFrames,YES,moving);
        if (selection.settledFrames>=2) {
            C18SliderAlignLayer(slider,selection,NO);
            [selection.binding.glass endTransitionGeometry];
            selection.followingGeometry=NO;
            [c18SliderAnimating removeObject:slider];
            continue;
        }
        C18SliderAlignLayer(slider,selection,YES);
    }
    [CATransaction commit];
    if (!c18SliderAnimating.count) C18SliderStopObserving();
}
@end

static void C18SliderSyncGeometry(UIView *slider) {
    if (!NSThread.isMainThread || !slider.window) return;
    C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
    C18GlassBinding *binding=selection.binding;
    UIView *anchor=binding.anchor;
    if (!binding || binding.sliderOwner!=slider || !anchor || !binding.glass.superview) return;
    NSUInteger generation=C18FivePresentationGeneration();
    if (!generation) return;
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    BOOL animating=CACurrentMediaTime()<c18SliderArmUntil || C18GlassChainInFlight(anchor) ||
        [c18SliderAnimating containsObject:slider];
    if (animating) {
        if (c18SliderLink && c18SliderGeneration!=generation) C18SliderStopObserving();
        if (!c18SliderAnimating) c18SliderAnimating=[NSHashTable weakObjectsHashTable];
        if (![c18SliderAnimating containsObject:slider]) selection.settledFrames=0;
        [c18SliderAnimating addObject:slider];
        c18SliderGeneration=generation;
        c18SliderDeadline=CACurrentMediaTime()+3.0;
        if (!c18SliderLink) {
            c18SliderLink=[CADisplayLink displayLinkWithTarget:[C18SliderSpringObserver new] selector:@selector(tick:)];
            [c18SliderLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        }
        C18SliderAlignLayer(slider,selection,YES);
    } else {
        C18SliderAlignLayer(slider,selection,NO);
        if (selection.followingGeometry) {
            [binding.glass endTransitionGeometry];
            selection.followingGeometry=NO;
            [c18SliderAnimating removeObject:slider];
            if (!c18SliderAnimating.count && c18SliderLink) C18SliderStopObserving();
        }
    }
    [CATransaction commit];
}

static void C18SliderAdoptBinding(UIView *slider, C18SliderSelection *selection, C18GlassBinding *binding) {
    UIView *previous=binding.sliderOwner;
    if (previous && previous!=slider) {
        C18SliderSelection *oldSelection=objc_getAssociatedObject(previous,&c18SliderSelectionKey);
        if (oldSelection.binding==binding) oldSelection.binding=nil;
        [c18SliderAnimating removeObject:previous];
    }
    selection.binding=binding;
    binding.sliderOwner=slider;
}

static void C18SliderTrack(UIView *slider, UIView *scope, NSMutableSet<UIView *> *seen) {
    if (!C18GlassVisibleInModule(slider,scope)) return;
    UIView *fill=C18FiveObject(slider,sel_registerName("valueIndicatorClippingView"));
    UIView *glyph=C18FiveObject(slider,sel_registerName("glyphContainerView"));
    if (!C18SliderWithin(fill,slider) || fill==slider) fill=nil;
    if (!C18SliderWithin(glyph,slider) || glyph==slider) glyph=nil;
    UIView *bg=C18FiveObject(slider,sel_registerName("backgroundView"));
    if (!C18SliderWithin(bg,slider)) bg=C18GlassIvar(slider,"_backgroundView");
    BOOL explicitBG=C18SliderOnTrack(bg,slider,fill,glyph);
    C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
    C18GlassBinding *old=selection.binding;
    // A native material can be reused by another slider. Drop a stale local
    // selection without detaching the new owner's live binding.
    if (old && old.sliderOwner!=slider) {
        selection.binding=nil;
        [c18SliderAnimating removeObject:slider];
        old=nil;
    }
    // A live, already-owned material can move out of the slider subtree.
    // Do not let discovery detach that binding before the geometry follower
    // has moved its sibling overlay to the material's new parent.
    if (!C18SliderWithin(old.anchor,slider) &&
        C18SliderOwnsReparentedBinding(old,C18GlassIvar(C18FiveLiveShell(),"_root"))) {
        C18SliderSyncGeometry(slider);
        [seen addObject:old.anchor];
        C18GlassApplyVisibility(old);
        return;
    }
    UIView *anchor=nil;
    // Retain the previously identified track across transient layout/elastic frames.
    if (old && !old.inside && C18SliderWithin(old.anchor,slider) &&
        !C18SliderRelated(old.anchor,fill) && !C18SliderRelated(old.anchor,glyph) &&
        C18GlassDedicatedMaterial(old.anchor)) anchor=old.anchor;
    // Legacy restyle inserts the named material below the slider's content;
    // the factory variant can live under a native layout wrapper instead.
    NSMutableArray<UIView *> *todo=[NSMutableArray arrayWithObject:slider];
    NSUInteger budget=96;
    BOOL ambiguous=NO;
    if (!anchor) while (todo.count && budget && !ambiguous) {
        UIView *p=todo.lastObject; [todo removeLastObject];
        for (UIView *v in p.subviews) {
            if (!budget) break;
            --budget;
            if ((v.hidden && v!=old.anchor) || v==fill || v==glyph || [v isKindOfClass:C18GlassView.class]) continue;
            if (C18GlassIsMaterial(v)) {
                if (C18GlassSliderMaterial(v) && C18SliderOnTrack(v,slider,fill,glyph) &&
                    C18GlassDedicatedMaterial(v) && !v.interactions.count) {
                    if (anchor) { ambiguous=YES; break; }
                    anchor=v;
                }
            } else if (![v isKindOfClass:UIControl.class] &&
                       ![v isKindOfClass:UIImageView.class] && ![v isKindOfClass:UILabel.class] &&
                       !v.isAccessibilityElement) [todo addObject:v];
        }
    }
    if (ambiguous || !budget) anchor=nil;
    if (!anchor && explicitBG && C18GlassDedicatedMaterial(bg) && !bg.interactions.count) anchor=bg;
    BOOL inside=NO;
    if (!anchor && !ambiguous && budget) {
        // No geometry-only fallback. Accept a confirmed background getter's
        // plain color, or the adopted slider's own color with separate fill.
        UIView *base=(explicitBG && bg.class==UIView.class) ? bg : (fill ? slider : nil);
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
    C18SliderAdoptBinding(slider,selection,binding);
    // Always sample newly bound/reparented tracks. Animation keys may not exist
    // yet inside UIView's animation block, and may live on a parent rotor.
    C18SliderSyncGeometry(slider);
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
        UIView *primary=C18FiveObject(volume,sel_registerName("primarySlider"));
        if (C18SliderWithin(primary,volume)) C18SliderTrack(primary,scope,seen);
    } else if (view==scope && (C18GlassSliderView(view) || C18GlassIs(view,"MRUContinuousSliderView"))) {
        C18SliderTrack(view,scope,seen);
    } else return NO;
    return YES;
}

static void C18SliderRefreshOwner(UIView *owner) {
    if (!NSThread.isMainThread || !owner.window) return;
    UIView *root=C18GlassIvar(C18FiveLiveShell(),"_root");
    if (!root || ![owner isDescendantOfView:root]) return;
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    NSMutableSet<UIView *> *seen=[NSMutableSet set];
    C18GlassVisitSlider(owner,owner,seen);
    [CATransaction commit];
}

static BOOL C18SliderObservedAnchor(UIView *anchor) {
    for (UIView *slider in c18SliderAnimating.allObjects) {
        C18SliderSelection *s=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
        if (s.binding.anchor==anchor) return YES;
    }
    return NO;
}

static BOOL C18SliderRetainReparentedBinding(C18GlassBinding *binding, UIView *root) {
    if (!C18SliderOwnsReparentedBinding(binding,root)) return NO;
    // Ownership survives the settled frame; the display link does not.
    // SyncGeometry uses model geometry at rest and only arms a bounded
    // presentation follower when there is an actual native transition.
    C18SliderSyncGeometry(binding.sliderOwner);
    C18GlassApplyVisibility(binding);
    return YES;
}

static void C18SliderBeginShellTransition(id shell,id module) {
    if (!NSThread.isMainThread || shell!=C18FiveLiveShell()) return;
    UIView *owner=C18FiveObject(module,sel_registerName("contentView"));
    if (!C18GlassIs(owner,"C18BrightnessView") && !C18GlassIs(owner,"C18VolumeView")) return;
    // Cover transaction commit and the native's first layout turn; no visual
    // delay is added. The display link samples from the start, before keys exist.
    c18SliderArmUntil=CACurrentMediaTime()+0.12;
    C18SliderRefreshOwner(owner);
}

static IMP c18SliderLayoutOriginal[2];
static IMP c18SliderFluidOriginal[2];
static IMP c18SliderElasticOriginal[2];

static void C18SliderSyncHook(UIView *slider) {
    if (!NSThread.isMainThread || !slider.window) return;
    UIView *root=C18GlassIvar(C18FiveLiveShell(),"_root");
    if (!root || ![slider isDescendantOfView:root]) return;
    C18SliderSelection *selection=objc_getAssociatedObject(slider,&c18SliderSelectionKey);
    if (!selection.binding) {
        UIView *owner=slider.superview;
        while (owner && !C18GlassIs(owner,"C18BrightnessView") && !C18GlassIs(owner,"C18VolumeView")) owner=owner.superview;
        C18SliderRefreshOwner(owner ?: slider);
        return;
    }
    C18SliderSyncGeometry(slider);
}

#define C18_SLIDER_CLASS_HOOKS(I) \
static void C18SliderLayout##I(id self, SEL cmd) { \
    if (c18SliderLayoutOriginal[I]) ((void(*)(id,SEL))c18SliderLayoutOriginal[I])(self,cmd); \
    C18SliderSyncHook(self); \
} \
static void C18SliderFluid##I(id self, SEL cmd, id update) { \
    if (c18SliderFluidOriginal[I]) ((void(*)(id,SEL,id))c18SliderFluidOriginal[I])(self,cmd,update); \
    C18SliderSyncHook(self); \
} \
static void C18SliderElastic##I(id self, SEL cmd) { \
    if (c18SliderElasticOriginal[I]) ((void(*)(id,SEL))c18SliderElasticOriginal[I])(self,cmd); \
    C18SliderSyncHook(self); \
}
C18_SLIDER_CLASS_HOOKS(0)
C18_SLIDER_CLASS_HOOKS(1)
#undef C18_SLIDER_CLASS_HOOKS

static void C18GlassInstallSliders(void) {
    static BOOL installed[2][3];
    const char *classes[2]={"CCUIBaseSliderView","MRUContinuousSliderView"};
    const IMP layoutHooks[2]={(IMP)C18SliderLayout0,(IMP)C18SliderLayout1};
    const IMP fluidHooks[2]={(IMP)C18SliderFluid0,(IMP)C18SliderFluid1};
    const IMP elasticHooks[2]={(IMP)C18SliderElastic0,(IMP)C18SliderElastic1};
    SEL layoutSel=@selector(layoutSubviews);
    SEL fluidSel=sel_registerName("_handleFluidSliderInteractionUpdate:");
    SEL elasticSel=sel_registerName("layoutElasticContentViews");
    for (NSUInteger i=0;i<2;i++) {
        Class cls=objc_getClass(classes[i]);
        if (!cls) continue;
        if (!installed[i][0] && C18HookCanInstall(cls,layoutSel,"v",@[])) {
            installed[i][0]=YES;
            MSHookMessageEx(cls,layoutSel,layoutHooks[i],&c18SliderLayoutOriginal[i]);
        }
        if (!installed[i][1] && C18HookCanInstall(cls,fluidSel,"v",@[@"@"])) {
            installed[i][1]=YES;
            MSHookMessageEx(cls,fluidSel,fluidHooks[i],&c18SliderFluidOriginal[i]);
        }
        if (!installed[i][2] && C18HookCanInstall(cls,elasticSel,"v",@[])) {
            installed[i][2]=YES;
            MSHookMessageEx(cls,elasticSel,elasticHooks[i],&c18SliderElasticOriginal[i]);
        }
    }
}
