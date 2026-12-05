// Full-capsule (shortSide / 2, circular curve) corner radius for:
// 1) All 1-row (Nx1) and 1-column (1xN) strip modules (buttons, Focus/Uptime,
//    4x1 Connectivity strip, 1-row NowPlaying strip, 4x1 wide C18Tile strips).
//    2x2 / 4x2 multi-row blocks (e.g. large Connectivity / large NowPlaying)
//    and 1x1 circles remain untouched.
// 2) All Brightness/Volume sliders (compact AND expanded, including expanded
//    auxiliary sliders and the native white valueIndicatorClippingView fill).
static inline BOOL C18PillIsStripRatio(CGFloat radius, CGFloat width, CGFloat height) {
    if (!isfinite(radius) || !isfinite(width) || !isfinite(height) || radius <= 0) return NO;
    CGFloat shortSide = MIN(width, height), longSide = MAX(width, height);
    if (shortSide < 2 || shortSide > 110 || longSide < shortSide * 1.25) return NO;
    CGFloat ratio = radius / shortSide;
    return ratio > 0.28 && ratio < 0.44;
}

static inline CGFloat C18PillRadiusForStrip(CGFloat originalRadius, CGFloat width,
                                            CGFloat height, BOOL confirmedStrip) {
    if (!isfinite(originalRadius) || originalRadius <= 0) return originalRadius;
    if (width >= 2 && height >= 2) {
        CGFloat shortSide = MIN(width, height);
        if (confirmedStrip) return shortSide * 0.5;
        if (C18PillIsStripRatio(originalRadius, width, height)) return shortSide * 0.5;
        return originalRadius;
    }
    return confirmedStrip ? originalRadius * (0.5 / 0.35) : originalRadius;
}

// Map both compact and expanded slider radii (native 0.35 * shortSide -> 0.50 * shortSide).
// Handles same-state layout (0.24..0.46), already-capsule idempotency (0.46..0.52),
// and cross-state expand (>0.52) / collapse (<0.24) transitions before bounds update.
static inline CGFloat C18PillRadiusForSlider(CGFloat radius, CGFloat width, CGFloat height) {
    if (!isfinite(radius) || radius <= 0) return radius;
    if (isfinite(width) && isfinite(height) && width >= 2 && height >= 2) {
        CGFloat shortSide = MIN(width, height), longSide = MAX(width, height);
        if (longSide < shortSide * 1.15) return radius;
        CGFloat half = shortSide * 0.5;
        CGFloat ratio = radius / shortSide;
        if (ratio > 0.46 && ratio <= 0.52) return half;
        if (ratio >= 0.24 && ratio <= 0.46) return half;
        // Expanding (ratio > 0.52) or collapsing (ratio < 0.24) while bounds still hold old state.
        return radius * (0.5 / 0.35);
    }
    return radius * (0.5 / 0.35);
}

static BOOL C18PillViewIsExpanded(id view) {
    if (!view) return NO;
    SEL sel = sel_registerName("isExpanded");
    if (!C18HookCanInstall(object_getClass(view), sel, "B", @[])) return NO;
    return ((BOOL(*)(id, SEL))objc_msgSend)(view, sel);
}

static BOOL C18PillModuleSpan(UIView *module, NSInteger *colsOut, NSInteger *rowsOut) {
    if (!C18GlassIs(module, "C18ModuleView")) return NO;
    Class cls = object_getClass(module);
    SEL colsSel = sel_registerName("spanColumns");
    SEL rowsSel = sel_registerName("spanRows");
    if (C18HookCanInstall(cls, colsSel, "q", @[]) && C18HookCanInstall(cls, rowsSel, "q", @[])) {
        NSInteger cols = ((NSInteger(*)(id, SEL))objc_msgSend)(module, colsSel);
        NSInteger rows = ((NSInteger(*)(id, SEL))objc_msgSend)(module, rowsSel);
        if (cols >= 1 && rows >= 1) {
            if (colsOut) *colsOut = cols;
            if (rowsOut) *rowsOut = rows;
            return YES;
        }
    }
    return NO;
}

static BOOL C18PillModuleIsStrip(UIView *module) {
    NSInteger cols = 0, rows = 0;
    if (C18PillModuleSpan(module, &cols, &rows))
        return (cols == 1 && rows >= 2) || (rows == 1 && cols >= 2);
    if (!C18GlassIs(module, "C18ModuleView")) return NO;
    SEL sizeSel = sel_registerName("size");
    if (C18HookCanInstall(object_getClass(module), sizeSel, "q", @[])) {
        NSInteger sz = ((NSInteger(*)(id, SEL))objc_msgSend)(module, sizeSel);
        return sz >= 1 && sz <= 3;
    }
    return NO;
}

// Strict 1-row horizontal strip check (excludes 2x2 / 4x2 large blocks).
static BOOL C18PillModuleIsHorizontalMinStrip(UIView *module, CGRect bounds) {
    if (!C18GlassFiniteRect(bounds)) return NO;
    if (bounds.size.height > 110.0 || bounds.size.width < bounds.size.height * 1.25) return NO;
    if (!module) return YES;
    NSInteger cols = 0, rows = 0;
    if (C18PillModuleSpan(module, &cols, &rows)) return rows == 1 && cols >= 2;
    SEL sizeSel = sel_registerName("size");
    if (C18HookCanInstall(object_getClass(module), sizeSel, "q", @[])) {
        NSInteger sz = ((NSInteger(*)(id, SEL))objc_msgSend)(module, sizeSel);
        return sz == 2 || sz == 3;
    }
    return NO;
}

static UIView *C18PillAncestorModule(UIView *view) {
    for (UIView *p = view; p; p = p.superview)
        if (C18GlassIs(p, "C18ModuleView")) return p;
    return nil;
}

static IMP c18PillModuleRadiusOriginal;
static CGFloat C18PillModuleCornerRadius(UIView *self, SEL cmd) {
    CGFloat r = c18PillModuleRadiusOriginal ? ((CGFloat(*)(id, SEL))c18PillModuleRadiusOriginal)(self, cmd) : 0;
    if (!NSThread.isMainThread) return r;
    BOOL strip = C18PillModuleIsStrip(self);
    CGRect b = self.bounds;
    return C18PillRadiusForStrip(r, b.size.width, b.size.height, strip);
}

static IMP c18PillButtonRadiusOriginal;
static CGFloat C18PillButtonCompactRadius(UIView *self, SEL cmd) {
    CGFloat r = c18PillButtonRadiusOriginal ? ((CGFloat(*)(id, SEL))c18PillButtonRadiusOriginal)(self, cmd) : 0;
    if (!NSThread.isMainThread) return r;
    UIView *module = C18PillAncestorModule(self);
    BOOL strip = module ? C18PillModuleIsStrip(module) : NO;
    CGRect b = self.bounds;
    return C18PillRadiusForStrip(r, b.size.width, b.size.height, strip);
}

static void C18PillApplyConnectivityRadius(UIView *self) {
    if (!NSThread.isMainThread || !C18GlassIs(self, "C18ConnectivityView") || C18PillViewIsExpanded(self)) return;
    UIView *module = C18PillAncestorModule(self);
    if (!C18PillModuleIsHorizontalMinStrip(module, self.bounds)) return;
    UIView *bg = C18GlassIvar(self, "_backgroundMaterial");
    if (![bg isKindOfClass:UIView.class] || !C18GlassFiniteRect(bg.bounds)) return;
    CGFloat pill = MIN(bg.bounds.size.width, bg.bounds.size.height) * 0.5;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    bg.layer.cornerCurve = kCACornerCurveCircular;
    if (fabs(bg.layer.cornerRadius - pill) > 0.1) bg.layer.cornerRadius = pill;
    [CATransaction commit];
}

static void C18PillApplyNowPlayingRadius(UIView *self) {
    if (!NSThread.isMainThread || !C18GlassIs(self, "C18NowPlayingView") || C18PillViewIsExpanded(self)) return;
    UIView *module = C18PillAncestorModule(self);
    if (!C18PillModuleIsHorizontalMinStrip(module, self.bounds)) return;
    UIView *mat = C18GlassIvar(self, "_material");
    UIView *glow = C18GlassIvar(self, "_glowClip");
    CGRect refBounds = ([mat isKindOfClass:UIView.class] && C18GlassFiniteRect(mat.bounds)) ? mat.bounds : self.bounds;
    if (!C18GlassFiniteRect(refBounds)) return;
    CGFloat pill = MIN(refBounds.size.width, refBounds.size.height) * 0.5;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    if ([mat isKindOfClass:UIView.class]) {
        mat.layer.cornerCurve = kCACornerCurveCircular;
        if (fabs(mat.layer.cornerRadius - pill) > 0.1) mat.layer.cornerRadius = pill;
    }
    if ([glow isKindOfClass:UIView.class]) {
        glow.layer.cornerCurve = kCACornerCurveCircular;
        if (fabs(glow.layer.cornerRadius - pill) > 0.1) glow.layer.cornerRadius = pill;
    }
    [CATransaction commit];
}

static void C18PillApplyFocusRadius(UIView *self) {
    if (!NSThread.isMainThread || !C18GlassIs(self, "C18FocusView") || C18PillViewIsExpanded(self)) return;
    CGRect b = self.bounds;
    if (b.size.width < 2 || b.size.height < 2) return;
    UIView *module = C18PillAncestorModule(self);
    UIView *bg = C18GlassIvar(self, "_background");
    BOOL strip = (module && C18PillModuleIsStrip(module)) ||
        (bg && C18PillIsStripRatio(bg.layer.cornerRadius, b.size.width, b.size.height));
    if (!strip) return;
    CGFloat pill = MIN(b.size.width, b.size.height) * 0.5;
    UIView *tile = C18GlassIvar(self, "_tile");
    SEL setR = sel_registerName("setCornerRadius:");
    if (tile && C18HookCanInstall(object_getClass(tile), setR, "v", @[@"d"])) {
        ((void(*)(id, SEL, CGFloat))objc_msgSend)(tile, setR, pill);
        [tile setNeedsLayout];
    }
    if (bg) {
        bg.layer.cornerCurve = kCACornerCurveCircular;
        bg.layer.cornerRadius = pill;
    }
}

static IMP c18PillFocusRadiusOriginal;
static void C18PillFocusUpdateRadius(UIView *self, SEL cmd) {
    if (c18PillFocusRadiusOriginal) ((void(*)(id, SEL))c18PillFocusRadiusOriginal)(self, cmd);
    C18PillApplyFocusRadius(self);
}

static void C18PillPrepareTile(UIView *tile) {
    if (!NSThread.isMainThread || !C18GlassIs(tile, "C18Tile")) return;
    Class cls = object_getClass(tile);
    SEL wideSel = sel_registerName("wide");
    SEL setR = sel_registerName("setCornerRadius:");
    if (!C18HookCanInstall(cls, wideSel, "B", @[]) ||
        !C18HookCanInstall(cls, setR, "v", @[@"d"])) return;
    if (!((BOOL(*)(id, SEL))objc_msgSend)(tile, wideSel)) return;
    CGRect b = tile.bounds;
    if (b.size.width < 2 || b.size.height < 2) return;
    if (MAX(b.size.width, b.size.height) < MIN(b.size.width, b.size.height) * 1.25) return;
    ((void(*)(id, SEL, CGFloat))objc_msgSend)(tile, setR, MIN(b.size.width, b.size.height) * 0.5);
}

static BOOL c18PillSettingSliderRadius;
static IMP c18PillSliderRadiusOriginal;
static IMP c18PillMRUSliderRadiusOriginal;

static BOOL C18PillSliderInCC18(UIView *slider) {
    if (!slider) return NO;
    UIView *root = C18GlassIvar(C18FiveLiveShell(), "_root");
    for (UIView *p = slider.superview; p; p = p.superview) {
        if (p == root || C18GlassIs(p, "C18BrightnessView") || C18GlassIs(p, "C18VolumeView")) return YES;
    }
    return NO;
}

static BOOL C18PillSliderShouldBeCapsule(UIView *slider) {
    if (!C18PillSliderInCC18(slider)) return NO;
    UIView *module = C18PillAncestorModule(slider);
    if (module && !C18PillModuleIsStrip(module)) return NO;
    CGRect b = slider.bounds;
    if (b.size.width >= 2 && b.size.height >= 2) {
        CGFloat shortSide = MIN(b.size.width, b.size.height), longSide = MAX(b.size.width, b.size.height);
        if (longSide < shortSide * 1.15) return NO;
    }
    return YES;
}

static char c18PillFillMaskKey;
// Must match C18BodyInset in C18GlassView.m (2/3 pt = 2 px @3x) so the white fill
// sits flush inside the glass body circular contour without spilling onto the rim.
static const CGFloat C18PillBodyInset = 2.0 / 3.0;

static UIView *C18PillSliderFillView(UIView *slider) {
    if (!slider) return nil;
    UIView *fill = C18FiveObject(slider, sel_registerName("valueIndicatorClippingView"));
    if (![fill isKindOfClass:UIView.class]) fill = C18GlassIvar(slider, "_valueIndicatorClippingView");
    return [fill isKindOfClass:UIView.class] ? fill : nil;
}

// Prefer the actual track background/anchor view (which C18GlassView mirrors) over
// slider.bounds so elastic overscroll stretches (pulling past 100% / 0%) move the
// white fill mask in exact lockstep with the glass capsule.
static UIView *C18PillSliderReferenceView(UIView *slider) {
    if (!slider) return nil;
    C18SliderSelection *selection = objc_getAssociatedObject(slider, &c18SliderSelectionKey);
    UIView *anchor = (selection.binding && selection.binding.sliderOwner == slider) ? selection.binding.anchor : nil;
    if ([anchor isKindOfClass:UIView.class] && anchor.window == slider.window && C18GlassFiniteRect(anchor.bounds))
        return anchor;
    UIView *bg = C18SliderCurrentBackground(slider);
    if ([bg isKindOfClass:UIView.class] && bg.window == slider.window && C18GlassFiniteRect(bg.bounds))
        return bg;
    return slider;
}

static BOOL C18PillSliderIsAnimating(UIView *slider, UIView *refView, UIView *fill) {
    return C18GlassChainInFlight(slider) ||
           (refView && refView != slider && C18GlassChainInFlight(refView)) ||
           (fill && fill != slider && C18GlassChainInFlight(fill));
}

// Clip the dynamic-height native white fill (valueIndicatorClippingView) to the
// track background's TRUE circular-arc capsule (CGPathCreateWithRoundedRect, NOT
// UIBezierPath's continuous squircle) inset by C18PillBodyInset.
// Keeps water-level flat across all percentages, prevents 1%/95% edge protrusion,
// and tracks elastic overscroll stretch 1:1 with the glass capsule.
static void C18PillUpdateSliderFillMask(UIView *slider, BOOL usePresentation) {
    if (!NSThread.isMainThread || !slider) return;
    if (!C18GlassSliderView(slider) && !C18GlassIs(slider, "MRUContinuousSliderView")) return;
    if (!C18PillSliderShouldBeCapsule(slider)) return;
    UIView *fill = C18PillSliderFillView(slider);
    if (!fill) return;
    UIView *refView = C18PillSliderReferenceView(slider);
    if (!refView) return;

    BOOL bothPresentation = usePresentation && refView.layer.presentationLayer && fill.layer.presentationLayer;
    CALayer *refLayer = bothPresentation ? refView.layer.presentationLayer : refView.layer;
    CALayer *fillLayer = bothPresentation ? fill.layer.presentationLayer : fill.layer;
    if (C18SliderLayerRoot(refLayer) != C18SliderLayerRoot(fillLayer)) {
        if (refView == slider) return;
        refView = slider;
        bothPresentation = usePresentation && refView.layer.presentationLayer && fill.layer.presentationLayer;
        refLayer = bothPresentation ? refView.layer.presentationLayer : refView.layer;
        fillLayer = bothPresentation ? fill.layer.presentationLayer : fill.layer;
        if (C18SliderLayerRoot(refLayer) != C18SliderLayerRoot(fillLayer)) return;
    }

    CGRect refBounds = refLayer.bounds;
    if (!C18GlassFiniteRect(refBounds)) refBounds = refView.bounds;
    if (!C18GlassFiniteRect(refBounds)) return;
    CGFloat shortSide = MIN(refBounds.size.width, refBounds.size.height);
    CGFloat longSide = MAX(refBounds.size.width, refBounds.size.height);
    if (longSide < shortSide * 1.15) return;

    CGRect insetRef = CGRectInset(refBounds, C18PillBodyInset, C18PillBodyInset);
    if (!C18GlassFiniteRect(insetRef)) return;
    CGFloat refRadius = MIN(insetRef.size.width, insetRef.size.height) * 0.5;

    CGRect capsuleInFill = [fillLayer convertRect:insetRef fromLayer:refLayer];
    if (!C18GlassFiniteRect(capsuleInFill)) return;

    CGFloat maxW = capsuleInFill.size.width * 0.5;
    CGFloat maxH = capsuleInFill.size.height * 0.5;
    CGFloat cornerW = MIN(refRadius * (capsuleInFill.size.width / insetRef.size.width), maxW);
    CGFloat cornerH = MIN(refRadius * (capsuleInFill.size.height / insetRef.size.height), maxH);
    if (!isfinite(cornerW) || !isfinite(cornerH) || cornerW < 0 || cornerH < 0) return;
    if (2.0 * cornerW > capsuleInFill.size.width) cornerW = nextafter(cornerW, 0.0);
    if (2.0 * cornerH > capsuleInFill.size.height) cornerH = nextafter(cornerH, 0.0);

    CGPathRef cgPath = CGPathCreateWithRoundedRect(capsuleInFill, cornerW, cornerH, NULL);
    if (!cgPath) return;

    CAShapeLayer *mask = objc_getAssociatedObject(fill, &c18PillFillMaskKey);
    if (!mask) {
        mask = [CAShapeLayer layer];
        mask.fillColor = UIColor.blackColor.CGColor;
        mask.actions = @{ @"path": NSNull.null, @"bounds": NSNull.null, @"position": NSNull.null };
        objc_setAssociatedObject(fill, &c18PillFillMaskKey, mask, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    // Never round the dynamic fill view itself; only the outer circular capsule mask clips it.
    if (fill.layer.cornerRadius != 0) fill.layer.cornerRadius = 0;
    mask.path = cgPath;
    if (!fill.layer.mask || fill.layer.mask == mask) fill.layer.mask = mask;
    [CATransaction commit];
    CGPathRelease(cgPath);
}

// Keep background layer circular; clip white fill strictly via full-slider capsule mask.
static void C18PillApplySliderFillRadius(UIView *slider, CGFloat radius, BOOL withoutAnimation) {
    if (!slider || !isfinite(radius) || radius <= 0) return;
    void (^apply)(void) = ^{
        slider.layer.cornerCurve = kCACornerCurveCircular;
        if (slider.layer.cornerRadius > 0 && ![slider.layer animationForKey:@"cornerRadius"] &&
            fabs(slider.layer.cornerRadius - radius) > 0.25) {
            slider.layer.cornerRadius = radius;
        }
        UIView *bg = C18SliderCurrentBackground(slider);
        if ([bg isKindOfClass:UIView.class]) {
            bg.layer.cornerCurve = kCACornerCurveCircular;
            if (![bg.layer animationForKey:@"cornerRadius"] && C18GlassFiniteRect(bg.bounds)) {
                CGFloat bgMax = MIN(bg.bounds.size.width, bg.bounds.size.height) * 0.5;
                CGFloat bgR = (bgMax > 0 && radius > bgMax && ![bg.layer animationForKey:@"bounds"]) ? bgMax : radius;
                if (fabs(bg.layer.cornerRadius - bgR) > 0.25) bg.layer.cornerRadius = bgR;
            }
        }
    };
    if (withoutAnimation) {
        [UIView performWithoutAnimation:^{
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            apply();
            [CATransaction commit];
        }];
    } else {
        apply();
    }
    UIView *refView = C18PillSliderReferenceView(slider);
    UIView *fill = C18PillSliderFillView(slider);
    BOOL animating = C18PillSliderIsAnimating(slider, refView, fill);
    C18PillUpdateSliderFillMask(slider, animating);
}

static void C18PillSetSliderRadiusCommon(UIView *self, SEL cmd, CGFloat radius, IMP original) {
    CGFloat out = radius;
    BOOL capsule = NO;
    if (NSThread.isMainThread && !c18PillSettingSliderRadius && isfinite(radius) && radius > 0) {
        if (C18PillSliderShouldBeCapsule(self)) {
            CGRect b = self.bounds;
            out = C18PillRadiusForSlider(radius, b.size.width, b.size.height);
            capsule = YES;
        }
    }
    if (original) ((void(*)(id, SEL, CGFloat))original)(self, cmd, out);
    if (capsule) C18PillApplySliderFillRadius(self, out, NO);
}

static void C18PillSetSliderRadius(UIView *self, SEL cmd, CGFloat radius) {
    C18PillSetSliderRadiusCommon(self, cmd, radius, c18PillSliderRadiusOriginal);
}

static void C18PillSetMRUSliderRadius(UIView *self, SEL cmd, CGFloat radius) {
    C18PillSetSliderRadiusCommon(self, cmd, radius, c18PillMRUSliderRadiusOriginal);
}

static void C18PillSyncSliderView(UIView *slider) {
    if (!NSThread.isMainThread || !slider) return;
    if (!C18GlassSliderView(slider) && !C18GlassIs(slider, "MRUContinuousSliderView")) return;
    if (!C18PillSliderShouldBeCapsule(slider)) return;
    CGRect b = slider.bounds;
    if (b.size.width < 2 || b.size.height < 2) return;
    CGFloat shortSide = MIN(b.size.width, b.size.height), longSide = MAX(b.size.width, b.size.height);
    if (longSide < shortSide * 1.15) return;
    CGFloat pill = shortSide * 0.5;
    Class cls = object_getClass(slider);
    SEL getR = sel_registerName("continuousSliderCornerRadius");
    SEL setR = sel_registerName("setContinuousSliderCornerRadius:");
    UIView *refView = C18PillSliderReferenceView(slider);
    UIView *fill = C18PillSliderFillView(slider);
    BOOL animating = C18PillSliderIsAnimating(slider, refView, fill);
    if (!animating && C18HookCanInstall(cls, getR, "d", @[]) && C18HookCanInstall(cls, setR, "v", @[@"d"])) {
        CGFloat cur = ((CGFloat(*)(id, SEL))objc_msgSend)(slider, getR);
        if (fabs(cur - pill) > 0.25) {
            [UIView performWithoutAnimation:^{
                c18PillSettingSliderRadius = YES;
                ((void(*)(id, SEL, CGFloat))objc_msgSend)(slider, setR, pill);
                c18PillSettingSliderRadius = NO;
            }];
        }
    }
    if (!animating) C18PillApplySliderFillRadius(slider, pill, YES);
    else C18PillUpdateSliderFillMask(slider, YES);
}

static void C18PillSyncSliders(UIView *owner) {
    if (!NSThread.isMainThread || !owner) return;
    NSMutableArray<UIView *> *queue = [NSMutableArray arrayWithObject:owner];
    NSUInteger budget = 64;
    while (queue.count && budget--) {
        UIView *v = queue.firstObject;
        [queue removeObjectAtIndex:0];
        if (C18GlassSliderView(v) || C18GlassIs(v, "MRUContinuousSliderView")) {
            C18PillSyncSliderView(v);
            continue;
        }
        for (UIView *sub in v.subviews) [queue addObject:sub];
    }
    if (C18GlassIs(owner, "C18BrightnessView")) {
        C18PillSyncSliderView(C18GlassIvar(owner, "_slider"));
        id bgvc = C18GlassIvar(owner, "_background");
        if ([bgvc isKindOfClass:UIViewController.class] && [(UIViewController *)bgvc isViewLoaded]) {
            UIView *bgView = [(UIViewController *)bgvc view];
            if (bgView && bgView != owner) {
                NSMutableArray<UIView *> *bq = [NSMutableArray arrayWithObject:bgView];
                NSUInteger bbudget = 64;
                while (bq.count && bbudget--) {
                    UIView *v = bq.firstObject;
                    [bq removeObjectAtIndex:0];
                    if (C18GlassSliderView(v) || C18GlassIs(v, "MRUContinuousSliderView")) {
                        C18PillSyncSliderView(v);
                        continue;
                    }
                    for (UIView *sub in v.subviews) [bq addObject:sub];
                }
            }
        }
    } else if (C18GlassIs(owner, "C18VolumeView")) {
        id sliders = C18FiveObject(owner, sel_registerName("_sliders"));
        if ([sliders isKindOfClass:NSArray.class])
            for (UIView *s in sliders) C18PillSyncSliderView(s);
        UIView *vol = C18GlassIvar(owner, "_volumeView");
        C18PillSyncSliderView(C18FiveObject(vol, sel_registerName("primarySlider")));
    }
}

static void C18GlassInstallPillRadius(void) {
    static BOOL installed[5];
    Class modCls = objc_getClass("C18ModuleView");
    SEL modSel = sel_registerName("_cornerRadius");
    if (!installed[0] && C18HookCanInstall(modCls, modSel, "d", @[])) {
        installed[0] = YES;
        MSHookMessageEx(modCls, modSel, (IMP)C18PillModuleCornerRadius, &c18PillModuleRadiusOriginal);
    }
    Class btnCls = objc_getClass("C18ButtonModuleView");
    SEL btnSel = sel_registerName("compactRadius");
    if (!installed[1] && C18HookCanInstall(btnCls, btnSel, "d", @[])) {
        installed[1] = YES;
        MSHookMessageEx(btnCls, btnSel, (IMP)C18PillButtonCompactRadius, &c18PillButtonRadiusOriginal);
    }
    Class focCls = objc_getClass("C18FocusView");
    SEL focSel = sel_registerName("_updateBackgroundRadius");
    if (!installed[2] && C18HookCanInstall(focCls, focSel, "v", @[])) {
        installed[2] = YES;
        MSHookMessageEx(focCls, focSel, (IMP)C18PillFocusUpdateRadius, &c18PillFocusRadiusOriginal);
    }
    Class sldCls = objc_getClass("CCUIBaseSliderView");
    SEL sldSel = sel_registerName("setContinuousSliderCornerRadius:");
    if (!installed[3] && C18HookCanInstall(sldCls, sldSel, "v", @[@"d"])) {
        installed[3] = YES;
        MSHookMessageEx(sldCls, sldSel, (IMP)C18PillSetSliderRadius, &c18PillSliderRadiusOriginal);
    }
    Class mruCls = objc_getClass("MRUContinuousSliderView");
    if (!installed[4] && mruCls && mruCls != sldCls) {
        Method baseM = sldCls ? class_getInstanceMethod(sldCls, sldSel) : NULL;
        Method mruM = class_getInstanceMethod(mruCls, sldSel);
        if (mruM && mruM != baseM && C18HookCanInstall(mruCls, sldSel, "v", @[@"d"])) {
            installed[4] = YES;
            MSHookMessageEx(mruCls, sldSel, (IMP)C18PillSetMRUSliderRadius, &c18PillMRUSliderRadiusOriginal);
        }
    }
}
