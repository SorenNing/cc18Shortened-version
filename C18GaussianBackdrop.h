#pragma once
#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/message.h>

// Private compositor path: configuration success is not proof of rendering.
// Always keep the existing UIKit Light material if this is unavailable.
static inline CALayer *C18CreateGaussianBackdrop(void) {
    @try {
        Class layerClass=NSClassFromString(@"CABackdropLayer");
        Class filterClass=NSClassFromString(@"CAFilter");
        SEL factory=NSSelectorFromString(@"filterWithType:");
        if (!layerClass || ![layerClass isSubclassOfClass:CALayer.class] ||
            !filterClass || ![filterClass respondsToSelector:factory]) return nil;
        id filter=((id(*)(id,SEL,id))objc_msgSend)(filterClass,factory,@"gaussianBlur");
        if (!filter) return nil;
        [filter setValue:@12.0 forKey:@"inputRadius"];
        [filter setValue:@YES forKey:@"inputNormalizeEdges"];
        CALayer *layer=[[layerClass alloc] init];
        if (!layer || ![layer respondsToSelector:NSSelectorFromString(@"setScale:")] ||
            ![layer respondsToSelector:NSSelectorFromString(@"setWindowServerAware:")]) return nil;
        [layer setValue:@0.50 forKey:@"scale"];
        [layer setValue:@YES forKey:@"windowServerAware"];
        layer.filters=@[filter];
        if (layer.filters.count!=1 || layer.filters.firstObject!=filter) return nil;
        layer.opaque=NO;
        layer.backgroundColor=nil;
        layer.masksToBounds=YES;
        layer.cornerCurve=kCACornerCurveCircular;
        layer.hidden=YES;
        layer.actions=@{@"bounds":NSNull.null,@"position":NSNull.null,
            @"cornerRadius":NSNull.null,@"hidden":NSNull.null};
        // Do not share a groupName or attach filters to the host/content tree.
        return layer;
    } @catch (__unused NSException *exception) {
        return nil;
    }
}

static inline void C18LayoutGaussianBackdrop(CALayer *layer,CGRect body,CGFloat radius) {
    if (!layer) return;
    // Called inside the same disabled-actions transaction as the Light plate.
    layer.frame=body;
    layer.cornerRadius=MAX(radius,0);
    layer.hidden=NO;
}
