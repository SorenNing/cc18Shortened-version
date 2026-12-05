// Methods of C18GlassView. Explicit animations are installed in the SAME CA
// transaction as the native layer; no presentation sample is replayed here.
static NSString *C18NativeClockKey(NSString *key, NSString *part) {
    return [@"c18.slider.clock." stringByAppendingString:
        [NSString stringWithFormat:@"%@.%@",part,key]];
}

- (BOOL)prepareNativeClockBounds:(CGRect)bounds radius:(CGFloat)radius {
    if (!self.window || !isfinite(radius) || radius<0) return NO;
    [self followTransitionBounds:bounds radius:radius];
    if (!_installedRaster || !self.ready || !CGRectEqualToRect(self.bounds,bounds)) return NO;
    // Even a cached full raster must use its optical cap insets while its
    // actual layers run native bounds animations (never stretch whole corners).
    [self c18RetargetRaster:_desiredSpec];
    return YES;
}

- (BOOL)copyNativeClockAnimation:(CAAnimation *)animation forKey:(NSString *)key
                      fromLayer:(CALayer *)source inside:(BOOL)inside {
    if (!key.length || !source || !_installedRaster || !self.ready) return NO;
    NSMutableArray<CALayer *> *layers=[NSMutableArray array];
    NSMutableArray<CAAnimation *> *animations=[NSMutableArray array];
    NSMutableArray<NSString *> *keys=[NSMutableArray array];
    BOOL supported=YES;
    // Build the complete plan BEFORE touching any owned animation. A rejected
    // member cannot leave half a geometry animation active beside native paint.
    CAAnimation *root=C18SliderMapAnimation(animation,
        inside ? C18SliderAnimationBounds : C18SliderAnimationRoot,0,0,source,&supported);
    if (!supported) return NO;
    if (root) { [layers addObject:self.layer]; [animations addObject:root];
        [keys addObject:C18NativeClockKey(key,@"root")]; }
    if (inside) {
        CAAnimation *center=C18SliderMapAnimation(animation,C18SliderAnimationCenter,0,0,source,&supported);
        if (!supported) return NO;
        if (center) { [layers addObject:self.layer]; [animations addObject:center];
            [keys addObject:C18NativeClockKey(key,@"rootCenter")]; }
    }
    NSArray<CALayer *> *bodies=_gaussianLayer ?
        @[_material.layer,_gaussianLayer,_neutralTintLayer,_warmTintLayer] :
        @[_material.layer,_neutralTintLayer,_warmTintLayer];
    NSArray<CALayer *> *all=[bodies arrayByAddingObjectsFromArray:@[_shadeLayer,_glowLayer,_shadowLayer]];
    for (NSUInteger i=0;i<all.count;i++) {
        CALayer *layer=all[i];
        CGFloat outset=i<bodies.count ? -C18BodyInset : (layer==_shadowLayer ? C18ShadowMargin : C18EdgeMargin);
        CAAnimation *size=C18SliderMapAnimation(animation,C18SliderAnimationBounds,outset,0,source,&supported);
        if (!supported) return NO;
        CAAnimation *center=C18SliderMapAnimation(animation,
            inside ? C18SliderAnimationZeroCenter : C18SliderAnimationCenter,0,0,source,&supported);
        if (!supported) return NO;
        if (size) { [layers addObject:layer]; [animations addObject:size];
            [keys addObject:C18NativeClockKey(key,@"size")]; }
        if (center) { [layers addObject:layer]; [animations addObject:center];
            [keys addObject:C18NativeClockKey(key,@"center")]; }
        if (i<bodies.count) {
            CAAnimation *radius=C18SliderMapAnimation(animation,C18SliderAnimationRadius,0,C18BodyInset,source,&supported);
            if (!supported) return NO;
            if (radius) { [layers addObject:layer]; [animations addObject:radius];
                [keys addObject:C18NativeClockKey(key,@"radius")]; }
        }
    }
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    if (![self prepareNativeClockBounds:self.bounds radius:self.glassCornerRadius]) {
        [CATransaction commit]; return NO;
    }
    [self removeNativeClockAnimationForKey:key];
    if (!_nativeClockKeys) _nativeClockKeys=[NSMutableSet set];
    [_nativeClockKeys addObject:key];
    for (NSUInteger i=0;i<layers.count;i++) [layers[i] addAnimation:animations[i] forKey:keys[i]];
    [CATransaction commit];
    return YES;
}

- (void)removeNativeClockAnimationForKey:(NSString *)key {
    if (!key.length) return;
    NSMutableArray<CALayer *> *layers=[NSMutableArray arrayWithObjects:self.layer,
        _material.layer,_neutralTintLayer,_warmTintLayer,_shadeLayer,_glowLayer,_shadowLayer,nil];
    if (_gaussianLayer) [layers addObject:_gaussianLayer];
    for (CALayer *layer in layers)
        for (NSString *part in @[@"root",@"rootCenter",@"size",@"center",@"radius"])
            [layer removeAnimationForKey:C18NativeClockKey(key,part)];
    [_nativeClockKeys removeObject:key];
}

- (void)removeAllNativeClockAnimations {
    for (NSString *key in _nativeClockKeys.allObjects) [self removeNativeClockAnimationForKey:key];
}
