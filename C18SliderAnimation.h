#ifndef C18_SLIDER_ANIMATION_H
#define C18_SLIDER_ANIMATION_H
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <string.h>

typedef NS_ENUM(NSUInteger,C18SliderAnimationTarget) {
    C18SliderAnimationRoot,C18SliderAnimationBounds,C18SliderAnimationCenter,
    C18SliderAnimationZeroCenter,C18SliderAnimationRadius
};
static inline BOOL C18SliderAnimationHasGeometry(CAAnimation *a) {
    if ([a isKindOfClass:CAAnimationGroup.class]) {
        for (CAAnimation *child in ((CAAnimationGroup *)a).animations)
            if (C18SliderAnimationHasGeometry(child)) return YES;
        return NO;
    }
    if (![a isKindOfClass:CAPropertyAnimation.class]) return NO;
    NSString *key=((CAPropertyAnimation *)a).keyPath;
    for (NSString *p in @[@"bounds",@"position",@"transform",@"anchorPoint",@"cornerRadius",@"sublayerTransform"])
        if ([key isEqual:p] || [key hasPrefix:[p stringByAppendingString:@"."]]) return YES;
    return NO;
}
static inline BOOL C18SliderAnimationContainsPath(CAAnimation *a,NSString *prefix) {
    if ([a isKindOfClass:CAAnimationGroup.class]) {
        for (CAAnimation *child in ((CAAnimationGroup *)a).animations)
            if (C18SliderAnimationContainsPath(child,prefix)) return YES;
        return NO;
    }
    if (![a isKindOfClass:CAPropertyAnimation.class]) return NO;
    NSString *key=((CAPropertyAnimation *)a).keyPath;
    return [key isEqual:prefix] || [key hasPrefix:[prefix stringByAppendingString:@"."]];
}
// Decode by the named native property, not by Cocoa's platform-specific NSValue
// struct spelling. No private key/value getter is accepted here.
static inline NSUInteger C18SliderAnimationDimensions(NSString *key) {
    if ([key isEqual:@"bounds"]) return 4;
    if ([key isEqual:@"bounds.size"] || [key isEqual:@"bounds.origin"]) return 2;
    if ([key isEqual:@"bounds.size.width"] || [key isEqual:@"bounds.size.height"] ||
        [key isEqual:@"bounds.origin.x"] || [key isEqual:@"bounds.origin.y"] ||
        [key isEqual:@"cornerRadius"]) return 1;
    return 0;
}
static inline BOOL C18SliderAnimationRead(id value,NSString *key,CGFloat out[4]) {
    NSUInteger n=C18SliderAnimationDimensions(key);
    if (!value || !n) return NO;
    if (n==1) {
        if (![value isKindOfClass:NSNumber.class]) return NO;
        out[0]=[value doubleValue];
    } else {
        if (![value isKindOfClass:NSValue.class]) return NO;
        NSUInteger size=0; NSGetSizeAndAlignment([value objCType],&size,NULL);
        if (size!=n*sizeof(CGFloat)) return NO;
        [value getValue:out size:size];
    }
    for (NSUInteger i=0;i<n;i++) if (!isfinite(out[i])) return NO;
    return YES;
}
static inline id C18SliderAnimationValue(CGFloat v[4],NSUInteger count,NSString *key) {
    if (count==1) return @(v[0]);
    if (count==4) { CGRect r=CGRectMake(v[0],v[1],v[2],v[3]); return [NSValue valueWithBytes:&r objCType:@encode(CGRect)]; }
    if ([key hasPrefix:@"bounds.size"]) { CGSize s=CGSizeMake(v[0],v[1]); return [NSValue valueWithBytes:&s objCType:@encode(CGSize)]; }
    CGPoint p=CGPointMake(v[0],v[1]); return [NSValue valueWithBytes:&p objCType:@encode(CGPoint)];
}
// These are linear delta maps. Internal position animations are additive to
// their FINAL model center; separate origin/size animations therefore compose
// instead of competing as two nonadditive animations on the same position.
static inline NSString *C18SliderAnimationMapVector(NSString *key,C18SliderAnimationTarget target,
                                            const CGFloat in[4],CGFloat out[4],NSUInteger *count) {
    memset(out,0,4*sizeof(CGFloat));
    if (target==C18SliderAnimationRadius) {
        if (![key isEqual:@"cornerRadius"]) return nil;
        out[0]=in[0]; *count=1; return @"cornerRadius";
    }
    if (![key isEqual:@"bounds"] && ![key hasPrefix:@"bounds."]) return nil;
    if (target==C18SliderAnimationBounds) {
        if ([key isEqual:@"bounds"]) { out[2]=in[2];out[3]=in[3];*count=4;return @"bounds"; }
        if ([key isEqual:@"bounds.size"]) { out[0]=in[0];out[1]=in[1];*count=2;return @"bounds.size"; }
        if ([key hasPrefix:@"bounds.size."]) { out[0]=in[0];*count=1;return key; }
        return nil;
    }
    BOOL origin=target!=C18SliderAnimationZeroCenter;
    if ([key isEqual:@"bounds"]) { out[0]=(origin?in[0]:0)+in[2]*.5;out[1]=(origin?in[1]:0)+in[3]*.5;*count=2;return @"position"; }
    if ([key isEqual:@"bounds.size"]) { out[0]=in[0]*.5;out[1]=in[1]*.5;*count=2;return @"position"; }
    if ([key isEqual:@"bounds.origin"]) { if (!origin) return nil;out[0]=in[0];out[1]=in[1];*count=2;return @"position"; }
    if ([key isEqual:@"bounds.size.width"] || [key isEqual:@"bounds.size.height"]) {
        out[0]=in[0]*.5;*count=1;return [key hasSuffix:@"width"] ? @"position.x" : @"position.y";
    }
    if ([key isEqual:@"bounds.origin.x"] || [key isEqual:@"bounds.origin.y"]) {
        if (!origin) return nil; out[0]=in[0];*count=1;return [key hasSuffix:@".x"] ? @"position.x" : @"position.y";
    }
    return nil;
}
static inline BOOL C18SliderAnimationEndpoints(CABasicAnimation *a,CALayer *native,NSString *key,
                                        CGFloat from[4],CGFloat to[4]) {
    NSUInteger n=C18SliderAnimationDimensions(key); CGFloat by[4]={0};
    BOOL f=C18SliderAnimationRead(a.fromValue,key,from),t=C18SliderAnimationRead(a.toValue,key,to);
    BOOL b=C18SliderAnimationRead(a.byValue,key,by);
    if (a.fromValue && !f) return NO;
    if (a.toValue && !t) return NO;
    if (a.byValue && !b) return NO;
    if (!f && t && b) { for(NSUInteger i=0;i<n;i++)from[i]=to[i]-by[i]; f=YES; }
    if (!f) {
        if (a.additive) return NO; // no guessed additive identity/from semantics
        f=C18SliderAnimationRead([(native.presentationLayer ?: native) valueForKeyPath:key],key,from);
    }
    if (!t && f && b) { for(NSUInteger i=0;i<n;i++)to[i]=from[i]+by[i]; t=YES; }
    if (!t && !a.additive) t=C18SliderAnimationRead([native valueForKeyPath:key],key,to);
    return f && t;
}
static inline CAAnimation *C18SliderMapAnimationDepth(CAAnimation *a,C18SliderAnimationTarget target,
       CGFloat outset,CGFloat radiusInset,CALayer *native,BOOL *supported,NSUInteger depth,NSUInteger *budget) {
    if (!a || !*supported) return nil;
    if (depth>8 || !*budget) { *supported=NO; return nil; }
    --*budget;
    if ([a isKindOfClass:CAAnimationGroup.class]) {
        CAAnimationGroup *copy=[a copy]; copy.delegate=nil;
        NSMutableArray<CAAnimation *> *children=[NSMutableArray array];
        for (CAAnimation *child in ((CAAnimationGroup *)a).animations) {
            CAAnimation *mapped=C18SliderMapAnimationDepth(child,target,outset,radiusInset,native,supported,depth+1,budget);
            if (!*supported) return nil;
            if (mapped) [children addObject:mapped];
        }
        if (!children.count) return nil;
        copy.animations=children;return copy;
    }
    if (!C18SliderAnimationHasGeometry(a)) return nil;
    if (![a isKindOfClass:CAPropertyAnimation.class]) { *supported=NO;return nil; }
    CAPropertyAnimation *property=(CAPropertyAnimation *)a; NSString *key=property.keyPath;
    if (target==C18SliderAnimationRoot) { CAAnimation *copy=[a copy];copy.delegate=nil;return copy; }
    // A child's bounds/center are unaffected by a root position/transform.
    if (![key isEqual:@"cornerRadius"] && ![key isEqual:@"bounds"] && ![key hasPrefix:@"bounds."]) return nil;
    if (!C18SliderAnimationDimensions(key)) { *supported=NO;return nil; }
    CGFloat zero[4]={0},probe[4]={0};NSUInteger count=0;
    NSString *mappedKey=C18SliderAnimationMapVector(key,target,zero,probe,&count);
    if (!mappedKey) return nil;
    if (property.valueFunction) { *supported=NO;return nil; }
    CGFloat base[4]={0};
    if (!property.additive && !C18SliderAnimationRead([native valueForKeyPath:key],key,base)) { *supported=NO;return nil; }
    NSMutableArray *values=[NSMutableArray array];
    CABasicAnimation *basic=[a isKindOfClass:CABasicAnimation.class] ? (CABasicAnimation *)a : nil;
    CAKeyframeAnimation *frames=[a isKindOfClass:CAKeyframeAnimation.class] ? (CAKeyframeAnimation *)a : nil;
    if (basic) {
        CGFloat f[4]={0},t[4]={0};
        if (!C18SliderAnimationEndpoints(basic,native,key,f,t)) { *supported=NO;return nil; }
        [values addObject:C18SliderAnimationValue(f,C18SliderAnimationDimensions(key),key)];
        [values addObject:C18SliderAnimationValue(t,C18SliderAnimationDimensions(key),key)];
    } else if (frames) {
        if (frames.path || !frames.values.count || frames.values.count>512 ||
            [frames.calculationMode isEqual:kCAAnimationPaced] ||
            [frames.calculationMode isEqual:kCAAnimationCubicPaced]) { *supported=NO;return nil; }
        [values addObjectsFromArray:frames.values];
    } else { *supported=NO;return nil; }
    NSMutableArray *mapped=[NSMutableArray array];
    CGFloat radiusMin=CGFLOAT_MAX,radiusMax=-CGFLOAT_MAX;
    for (id v in values) {
        CGFloat input[4]={0},output[4]={0};
        if (!C18SliderAnimationRead(v,key,input)) { *supported=NO;return nil; }
        if (target==C18SliderAnimationRadius) {
            CGFloat absolute=property.additive ? native.cornerRadius+input[0] : input[0];
            radiusMin=MIN(radiusMin,absolute);radiusMax=MAX(radiusMax,absolute);
            if (absolute<radiusInset || !isfinite(absolute)) { *supported=NO;return nil; }
        }
        if (!property.additive) for(NSUInteger i=0;i<C18SliderAnimationDimensions(key);i++)input[i]-=base[i];
        C18SliderAnimationMapVector(key,target,input,output,&count);
        for(NSUInteger i=0;i<count;i++)if(!isfinite(output[i])) { *supported=NO;return nil; }
        [mapped addObject:C18SliderAnimationValue(output,count,mappedKey)];
    }
    if (target==C18SliderAnimationRadius && ([a isKindOfClass:CASpringAnimation.class] || property.cumulative)) {
        // Do not extrapolate an undershooting radius through the renderer clamp.
        if (radiusMin-radiusInset < radiusMax-radiusMin || property.cumulative) { *supported=NO;return nil; }
    }
    CAPropertyAnimation *copy=[property copy];copy.delegate=nil;copy.keyPath=mappedKey;copy.additive=YES;
    if (basic) { CABasicAnimation *out=(CABasicAnimation *)copy;out.fromValue=mapped[0];out.toValue=mapped[1];out.byValue=nil; }
    else ((CAKeyframeAnimation *)copy).values=mapped;
    (void)outset; // constant inset lives in final MODEL geometry, not the delta
    return copy;
}
static inline CAAnimation *C18SliderMapAnimation(CAAnimation *source,C18SliderAnimationTarget target,
       CGFloat outset,CGFloat radiusInset,CALayer *native,BOOL *supported) {
    BOOL ok=isfinite(outset) && isfinite(radiusInset) && radiusInset>=0 && source && native;
    NSUInteger budget=256;
    CAAnimation *result=ok ? C18SliderMapAnimationDepth(source,target,outset,radiusInset,native,&ok,0,&budget) : nil;
    if (supported) *supported=ok;
    return ok ? result : nil;
}
#endif
