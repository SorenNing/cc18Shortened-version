// Full-capsule (shortSide / 2) corner radius for all 1-row (Nx1) and 1-column (1xN)
// strip modules in CC18, including any 1x1 button resized into a horizontal/vertical
// strip, Focus/Uptime 2x1 pills, Connectivity 4x1 tiles, and compact 1x2/2x1 sliders.
// 1x1 circles (already 0.50) and >=2x2 blocks (0.20) remain untouched.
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

static BOOL C18PillViewIsExpanded(id view) {
    if (!view) return NO;
    SEL sel = sel_registerName("isExpanded");
    if (!C18HookCanInstall(object_getClass(view), sel, "B", @[])) return NO;
    return ((BOOL(*)(id, SEL))objc_msgSend)(view, sel);
}

static BOOL C18PillModuleIsStrip(UIView *module) {
    if (!C18GlassIs(module, "C18ModuleView")) return NO;
    Class cls = object_getClass(module);
    SEL colsSel = sel_registerName("spanColumns");
    SEL rowsSel = sel_registerName("spanRows");
    SEL sizeSel = sel_registerName("size");
    NSInteger cols = 0, rows = 0;
    if (C18HookCanInstall(cls, colsSel, "q", @[]) && C18HookCanInstall(cls, rowsSel, "q", @[])) {
        cols = ((NSInteger(*)(id, SEL))objc_msgSend)(module, colsSel);
        rows = ((NSInteger(*)(id, SEL))objc_msgSend)(module, rowsSel);
    }
    if (cols >= 1 && rows >= 1) return (cols == 1 && rows >= 2) || (rows == 1 && cols >= 2);
    if (C18HookCanInstall(cls, sizeSel, "q", @[])) {
        NSInteger sz = ((NSInteger(*)(id, SEL))objc_msgSend)(module, sizeSel);
        return sz >= 1 && sz <= 3;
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
        SEL cont = sel_registerName("_setContinuousCornerRadius:");
        if (C18HookCanInstall(object_getClass(bg), cont, "v", @[@"d"]))
            ((void(*)(id, SEL, CGFloat))objc_msgSend)(bg, cont, pill);
        else {
            bg.layer.cornerRadius = pill;
            bg.layer.cornerCurve = kCACornerCurveContinuous;
        }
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

static UIView *C18PillSliderOwnerContainer(UIView *slider) {
    for (UIView *p = slider.superview; p; p = p.superview)
        if (C18GlassIs(p, "C18BrightnessView") || C18GlassIs(p, "C18VolumeView")) return p;
    return nil;
}

static void C18PillSetSliderRadius(UIView *self, SEL cmd, CGFloat radius) {
    CGFloat out = radius;
    if (NSThread.isMainThread && !c18PillSettingSliderRadius && isfinite(radius) && radius > 0) {
        UIView *owner = C18PillSliderOwnerContainer(self);
        if (owner && !C18PillViewIsExpanded(owner)) {
            UIView *module = C18PillAncestorModule(owner);
            // If still inside compact C18ModuleView, check strip shape directly;
            // if collapsing from _expandedHost, module is nil while owner.isExpanded is NO.
            BOOL strip = module ? C18PillModuleIsStrip(module) : YES;
            if (strip) {
                CGRect b = self.bounds;
                if (module && b.size.width >= 2 && b.size.height >= 2) {
                    CGFloat half = MIN(b.size.width, b.size.height) * 0.5;
                    if (radius < half * 0.96) out = half;
                } else if (radius < 38.0) {
                    // Collapsing while bounds are still expanded: CC18 passes 0.35 * cell.
                    out = radius * (0.5 / 0.35);
                }
            }
        }
    }
    if (c18PillSliderRadiusOriginal)
        ((void(*)(id, SEL, CGFloat))c18PillSliderRadiusOriginal)(self, cmd, out);
}

static void C18PillSyncSliderView(UIView *slider) {
    if (!slider || !C18GlassSliderView(slider)) return;
    CGRect b = slider.bounds;
    if (b.size.width < 2 || b.size.height < 2) return;
    Class cls = object_getClass(slider);
    SEL getR = sel_registerName("continuousSliderCornerRadius");
    SEL setR = sel_registerName("setContinuousSliderCornerRadius:");
    if (!C18HookCanInstall(cls, getR, "d", @[]) || !C18HookCanInstall(cls, setR, "v", @[@"d"])) return;
    CGFloat cur = ((CGFloat(*)(id, SEL))objc_msgSend)(slider, getR);
    CGFloat pill = MIN(b.size.width, b.size.height) * 0.5;
    if (C18PillIsStripRatio(cur, b.size.width, b.size.height) && fabs(cur - pill) > 0.25) {
        [UIView performWithoutAnimation:^{
            c18PillSettingSliderRadius = YES;
            ((void(*)(id, SEL, CGFloat))objc_msgSend)(slider, setR, pill);
            c18PillSettingSliderRadius = NO;
        }];
    }
}

static void C18PillSyncCompactSliders(UIView *owner) {
    if (!NSThread.isMainThread || !owner || C18PillViewIsExpanded(owner)) return;
    UIView *module = C18PillAncestorModule(owner);
    if (module && !C18PillModuleIsStrip(module)) return;
    if (C18GlassIs(owner, "C18BrightnessView")) {
        C18PillSyncSliderView(C18GlassIvar(owner, "_slider"));
    } else if (C18GlassIs(owner, "C18VolumeView")) {
        id sliders = C18FiveObject(owner, sel_registerName("_sliders"));
        if ([sliders isKindOfClass:NSArray.class])
            for (UIView *s in sliders) C18PillSyncSliderView(s);
        UIView *vol = C18GlassIvar(owner, "_volumeView");
        C18PillSyncSliderView(C18FiveObject(vol, sel_registerName("primarySlider")));
    }
}

static void C18GlassInstallPillRadius(void) {
    static BOOL installed[4];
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
}
