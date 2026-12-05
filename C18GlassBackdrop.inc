// Redirect CC18's fullscreen backdrop recipe from @"modulesBackground" (which
// collides with iOS CoreMaterial.framework's built-in global recipe cache of
// the same name) to our unique @"c18DarkBackdrop" recipe inside CC18's own
// Materials.bundle. Zero overlay/tint view; uses native MTMaterialView weighting.
static NSString *const kC18DarkBackdropRecipe = @"c18DarkBackdrop";
static IMP c18MaterialRecipeOriginal;
static char c18DarkBackdropCheckedKey;

static id C18BackdropMaterialFactoryHook(id self, SEL cmd, NSString *recipe, NSBundle *bundle,
                                         NSUInteger options, CGFloat weighting, id scaleAdjustment) {
    NSString *effective = recipe;
    if ([recipe isKindOfClass:NSString.class] && [recipe isEqualToString:@"modulesBackground"] &&
        [bundle isKindOfClass:NSBundle.class] &&
        [bundle.bundlePath hasSuffix:@"/ControlCenter18/Materials.bundle"] &&
        [bundle pathForResource:kC18DarkBackdropRecipe ofType:@"materialrecipe"].length) {
        effective = kC18DarkBackdropRecipe;
    }
    if (!c18MaterialRecipeOriginal) return nil;
    return ((id(*)(id, SEL, id, id, NSUInteger, CGFloat, id))c18MaterialRecipeOriginal)(
        self, cmd, effective, bundle, options, weighting, scaleAdjustment);
}

static void C18GlassInstallBackdropRecipe(void) {
    static BOOL installed;
    if (installed) return;
    Class cls = objc_getClass("MTMaterialView");
    Class meta = cls ? object_getClass(cls) : Nil;
    SEL sel = sel_registerName("materialViewWithRecipeNamed:inBundle:options:initialWeighting:scaleAdjustment:");
    if (meta && C18HookCanInstall(meta, sel, "@", @[@"@", @"@", @"Q", @"d", @"@?"])) {
        installed = YES;
        MSHookMessageEx(meta, sel, (IMP)C18BackdropMaterialFactoryHook, &c18MaterialRecipeOriginal);
    }
}

// Fallback if C18Shell._background was already instantiated before our hook ran:
// replace it once in-place with C18Material(@"c18DarkBackdrop", currentWeighting).
static void C18GlassEnsureShellBackdrop(id shell) {
    if (!NSThread.isMainThread || !shell) return;
    Ivar bgIvar = class_getInstanceVariable(object_getClass(shell), "_background");
    const char *bgType = bgIvar ? ivar_getTypeEncoding(bgIvar) : NULL;
    if (!bgIvar || !bgType || bgType[0] != '@' || bgType[1] == '?') return;
    UIView *bg = object_getIvar(shell, bgIvar);
    if (!bg || !C18GlassIsMaterial(bg)) return;
    if (objc_getAssociatedObject(bg, &c18DarkBackdropCheckedKey)) return;

    id curName = C18FiveObject(bg, sel_registerName("recipeName"));
    if ([curName isKindOfClass:NSString.class] && [curName isEqualToString:kC18DarkBackdropRecipe]) {
        objc_setAssociatedObject(bg, &c18DarkBackdropCheckedKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        return;
    }
    UIView *superview = bg.superview;
    if (!superview) return;

    UIView *fresh = C18FiveNativeMaterial(kC18DarkBackdropRecipe);
    if (!fresh || !C18GlassIsMaterial(fresh)) {
        objc_setAssociatedObject(bg, &c18DarkBackdropCheckedKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        return;
    }
    id freshName = C18FiveObject(fresh, sel_registerName("recipeName"));
    if (![freshName isKindOfClass:NSString.class] || ![freshName isEqualToString:kC18DarkBackdropRecipe]) {
        objc_setAssociatedObject(bg, &c18DarkBackdropCheckedKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        return;
    }

    // Mirror state from the original MTMaterialView so gesture weighting and layout stay identical.
    fresh.frame = bg.frame;
    fresh.autoresizingMask = bg.autoresizingMask;
    fresh.hidden = bg.hidden;
    fresh.alpha = bg.alpha;
    fresh.userInteractionEnabled = bg.userInteractionEnabled;

    id groupBase = C18FiveObject(bg, sel_registerName("groupNameBase"));
    SEL setGroup = sel_registerName("setGroupNameBase:");
    if ([groupBase isKindOfClass:NSString.class] &&
        C18HookCanInstall(object_getClass(fresh), setGroup, "v", @[@"@"])) {
        ((void(*)(id, SEL, id))objc_msgSend)(fresh, setGroup, groupBase);
    }

    SEL getZoom = sel_registerName("isZoomEnabled");
    SEL setZoom = sel_registerName("setZoomEnabled:");
    if (C18HookCanInstall(object_getClass(bg), getZoom, "B", @[]) &&
        C18HookCanInstall(object_getClass(fresh), setZoom, "v", @[@"B"])) {
        BOOL z = ((BOOL(*)(id, SEL))objc_msgSend)(bg, getZoom);
        ((void(*)(id, SEL, BOOL))objc_msgSend)(fresh, setZoom, z);
    }

    SEL getWeight = sel_registerName("weighting");
    SEL setWeight = sel_registerName("setWeighting:");
    if (C18HookCanInstall(object_getClass(bg), getWeight, "d", @[]) &&
        C18HookCanInstall(object_getClass(fresh), setWeight, "v", @[@"d"])) {
        CGFloat w = ((CGFloat(*)(id, SEL))objc_msgSend)(bg, getWeight);
        ((void(*)(id, SEL, CGFloat))objc_msgSend)(fresh, setWeight, w);
    }

    objc_setAssociatedObject(fresh, &c18DarkBackdropCheckedKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [superview insertSubview:fresh aboveSubview:bg];
    [bg removeFromSuperview];
    object_setIvarWithStrongDefault(shell, bgIvar, fresh);
}
