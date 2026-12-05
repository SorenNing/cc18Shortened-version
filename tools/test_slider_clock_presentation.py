#!/usr/bin/env python3
"""Real macOS CA presentation-clock test; UIKit discovery/async raster are NOT simulated.
Uses production C18GlassNativeClock.inc and extracted production tint/retarget
layout methods. Actual NSWindow-hosted CALayers, controlled parent media time,
and a discrete one-sample-late negative control. A missing compositor is a FAIL.
"""
import argparse,platform,re,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def extract(text,signature):
 start=text.index(signature);b=text.index('{',start);depth=0
 for t in re.finditer(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|[{}]',text[b:]):
  if t[0]=='{':depth+=1
  if t[0]=='}':
   depth-=1
   if not depth:return text[start:b+t.end()]
 raise ValueError(signature)
PREFIX=r'''
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <TargetConditionals.h>
#if TARGET_OS_OSX
#import <AppKit/AppKit.h>
#endif
#import "C18SliderAnimation.h"
#import "C18GlassMath.h"
#include <stdio.h>
#include <stdlib.h>
static unsigned checks;
#define CHECK(...) do { checks++;if(!(__VA_ARGS__)) {fprintf(stderr,"CLOCK_ASSERT %d: %s\n",__LINE__,#__VA_ARGS__);exit(1);} }while(0)
static const CGFloat C18BodyInset=2.0/3.0,C18EdgeMargin=2,C18ShadowMargin=17;
typedef struct {CGFloat width,height,radius,scale,shadowScale;size_t edgeWidth,edgeHeight,shadowWidth,shadowHeight;BOOL dark,continuous;} C18GlassSpec;
@interface TestPlate : NSObject
@property(nonatomic,strong) CALayer *layer;
@property(nonatomic) CGRect frame;
@property(nonatomic) BOOL hidden;
@end
@implementation TestPlate
- (instancetype)init {if((self=[super init])){_layer=[CALayer layer];_layer.actions=@{@"bounds":NSNull.null,@"position":NSNull.null,@"hidden":NSNull.null};}return self;}
- (CGRect)frame{return _layer.frame;}
- (void)setFrame:(CGRect)r{_layer.frame=r;}
- (BOOL)hidden{return _layer.hidden;}
- (void)setHidden:(BOOL)v{_layer.hidden=v;}
@end
static void C18LayoutGaussianBackdrop(CALayer *layer,CGRect body,CGFloat radius){layer.frame=body;layer.cornerRadius=MAX(radius,0);layer.hidden=NO;}
@interface C18GlassView : NSObject {
 TestPlate *_material;
 CALayer *_gaussianLayer,*_neutralTintLayer,*_warmTintLayer,*_shadeLayer,*_glowLayer,*_shadowLayer;
 CAShapeLayer *_resizeRim,*_resizeShadow;
 NSObject *_installedRaster;
 C18GlassSpec _desiredSpec,_installedSpec;
 NSMutableSet<NSString *> *_nativeClockKeys;
}
@property(nonatomic,strong) CALayer *layer;
@property(nonatomic,strong) NSObject *window;
@property(nonatomic) BOOL ready;
@property(nonatomic) CGFloat glassCornerRadius;
@property(nonatomic) CGRect bounds;
- (void)c18RetargetRaster:(C18GlassSpec)s;
- (void)c18LayoutTints:(CGRect)body radius:(CGFloat)radius;
- (void)followTransitionBounds:(CGRect)b radius:(CGFloat)r;
- (BOOL)prepareNativeClockBounds:(CGRect)b radius:(CGFloat)r;
- (BOOL)copyNativeClockAnimation:(CAAnimation *)a forKey:(NSString *)key fromLayer:(CALayer *)source inside:(BOOL)inside;
- (void)removeNativeClockAnimationForKey:(NSString *)key;
- (void)removeAllNativeClockAnimations;
- (NSArray<CALayer *> *)paintLayers;
@end
@implementation C18GlassView
- (instancetype)init {
 if((self=[super init])){
  _layer=[CALayer layer];_material=[TestPlate new];_window=[NSObject new];_ready=YES;_installedRaster=[NSObject new];
  _gaussianLayer=[CALayer layer];_neutralTintLayer=[CALayer layer];_warmTintLayer=[CALayer layer];
  _shadeLayer=[CALayer layer];_glowLayer=[CALayer layer];_shadowLayer=[CALayer layer];
  _resizeRim=[CAShapeLayer layer];_resizeShadow=[CAShapeLayer layer];
  for(CALayer *l in self.paintLayers){l.actions=@{@"bounds":NSNull.null,@"position":NSNull.null,@"cornerRadius":NSNull.null};[_layer addSublayer:l];}
 }return self;
}
- (NSArray<CALayer *> *)paintLayers{return @[_material.layer,_gaussianLayer,_neutralTintLayer,_warmTintLayer,_shadeLayer,_glowLayer,_shadowLayer];}
- (CGRect)bounds{return self.layer.bounds;}
- (void)setBounds:(CGRect)b{self.layer.bounds=b;}
- (void)followTransitionBounds:(CGRect)b radius:(CGFloat)r{
 self.layer.bounds=b;self.glassCornerRadius=r;
 _desiredSpec=(C18GlassSpec){b.size.width,b.size.height,r,2,2,300,600,360,660,NO,NO};
 _installedSpec=_desiredSpec;[self c18RetargetRaster:_desiredSpec];
}
'''
# Compositor is deliberately NOT replaced by fake presentation getters.
MAIN=r'''
@end
static void pump(double seconds) {
 NSDate *end=[NSDate dateWithTimeIntervalSinceNow:seconds];
 do { [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.004]]; } while([end timeIntervalSinceNow]>0);
}
static CGFloat error(CGRect a,CGRect b){return fmax(fmax(fabs(a.origin.x-b.origin.x),fabs(a.origin.y-b.origin.y)),fmax(fabs(a.size.width-b.size.width),fabs(a.size.height-b.size.height)));}
static id rect(CGRect r){return [NSValue valueWithBytes:&r objCType:@encode(CGRect)];}
int main(void){@autoreleasepool{
#if !TARGET_OS_OSX
 fprintf(stderr,"runtime requires macOS WindowServer\n");return 2;
#else
 [NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
 NSWindow *win=[[NSWindow alloc]initWithContentRect:NSMakeRect(20,20,800,800) styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
 win.releasedWhenClosed=NO;NSView *view=[[NSView alloc]initWithFrame:NSMakeRect(0,0,800,800)];
 CALayer *root=[CALayer layer];root.frame=CGRectMake(0,0,800,800);root.speed=0;root.timeOffset=0;
 view.layer=root;view.wantsLayer=YES;win.contentView=view;[win orderFront:nil];
 CALayer *native=[CALayer layer],*legacy=[CALayer layer];C18GlassView *glass=[C18GlassView new];
 for(unsigned scenario=0;scenario<2;scenario++) {
 CGRect from=scenario ? CGRectMake(7,-11,120,260) : CGRectMake(3,-4,60,140);
 CGRect to=scenario ? CGRectMake(3,-4,60,140) : CGRectMake(7,-11,120,260);
 CGFloat startY=scenario ? 350 : 300,endY=scenario ? 300 : 350;
 [CATransaction begin];[CATransaction setDisableActions:YES];root.timeOffset=0;
 [root addSublayer:native];[root addSublayer:glass.layer];[root addSublayer:legacy];
 native.bounds=to;native.position=CGPointMake(300,endY);native.cornerRadius=24;
 native.speed=.75;native.beginTime=.05;native.timeOffset=.02;
 glass.layer.speed=native.speed;glass.layer.beginTime=native.beginTime;glass.layer.timeOffset=native.timeOffset;
 glass.layer.anchorPoint=native.anchorPoint;glass.layer.position=native.position;
 CHECK([glass prepareNativeClockBounds:native.bounds radius:24]);
 legacy.bounds=from;legacy.position=CGPointMake(300,startY);
 CABasicAnimation *size=[CABasicAnimation animationWithKeyPath:@"bounds"];
 size.fromValue=rect(from);size.toValue=rect(native.bounds);size.duration=.9;
 size.timingFunction=[CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
 CASpringAnimation *pos=[CASpringAnimation animationWithKeyPath:@"position.y"];
 pos.fromValue=@(startY);pos.toValue=@(endY);pos.mass=1;pos.stiffness=170;pos.damping=22;pos.duration=.9;
 CAAnimationGroup *group=[CAAnimationGroup animation];group.animations=@[size,pos];group.duration=.9;group.beginTime=.1;
 group.fillMode=kCAFillModeBoth;group.removedOnCompletion=NO;
 [native addAnimation:group forKey:@"native.geometry"];
 CHECK([glass copyNativeClockAnimation:group forKey:@"native.geometry" fromLayer:native inside:NO]);
 [CATransaction commit];[CATransaction flush];pump(.08);
 unsigned samples=0,motion=0,negative=0;CGRect previous=legacy.bounds;CGPoint previousPosition=legacy.position;
 CGFloat maximum=0,lagMaximum=0;
 for(unsigned i=0;i<32;i++){
  [CATransaction begin];[CATransaction setDisableActions:YES];
  root.timeOffset=.15+i*.035;
  legacy.bounds=previous;legacy.position=previousPosition;
  [CATransaction commit];[CATransaction flush];pump(.035);
  CALayer *n=native.presentationLayer,*g=glass.layer.presentationLayer,*l=legacy.presentationLayer;
  CHECK(n&&g&&l);samples++;
  CGFloat e=error(n.bounds,g.bounds)+fabs(n.position.x-g.position.x)+fabs(n.position.y-g.position.y);
  maximum=fmax(maximum,e);CHECK(e<.12);
  if(error(n.bounds,native.bounds)>.5)motion++;
  CGFloat lag=error(n.bounds,l.bounds)+fabs(n.position.y-l.position.y);lagMaximum=fmax(lagMaximum,lag);if(lag>.5)negative++;
  for(NSUInteger k=0;k<glass.paintLayers.count;k++){
   CALayer *p=glass.paintLayers[k].presentationLayer;CHECK(p);
   CGFloat margin=k<4 ? -C18BodyInset : (k==6?C18ShadowMargin:C18EdgeMargin);
   CHECK(fabs(p.bounds.size.width-(n.bounds.size.width+2*margin))<.12);
   CHECK(fabs(p.bounds.size.height-(n.bounds.size.height+2*margin))<.12);
   CHECK(fabs(p.position.x-CGRectGetMidX(n.bounds))<.12);
   CHECK(fabs(p.position.y-CGRectGetMidY(n.bounds))<.12);
  }
  previous=n.bounds;previousPosition=n.position;
 }
 CHECK(samples>=24&&motion>=12&&negative>=8&&lagMaximum>1);
 [CATransaction begin];[CATransaction setDisableActions:YES];
 [native removeAnimationForKey:@"native.geometry"];[glass removeNativeClockAnimationForKey:@"native.geometry"];
 [CATransaction commit];[CATransaction flush];pump(.06);
 CHECK(glass.layer.animationKeys.count==0);for(CALayer *p in glass.paintLayers)CHECK(p.animationKeys.count==0);
 printf("SLIDER_REAL_CA_CLOCK_OK direction=%s samples=%u assertions=%u maximum_error_pt=%.6f legacy_lag_pt=%.6f motion=%u negative_witnesses=%u (macOS CA + production install/layout, not iOS UIKit/raster pixels)\n",scenario ? "collapse" : "expand",samples,checks,(double)maximum,(double)lagMaximum,motion,negative);
 }
 [win orderOut:nil];return 0;
#endif
}}
'''
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--syntax-only',action='store_true');a=p.parse_args()
 if not a.syntax_only and platform.system()!='Darwin':p.error('requires macOS WindowServer; no silent skip')
 source=(ROOT/'C18GlassView.m').read_text()
 methods='\n'.join(extract(source,s) for s in ('- (void)c18LayoutTints:(CGRect)body radius:(CGFloat)radius {','- (void)c18RetargetRaster:(C18GlassSpec)s {'))
 code=PREFIX+methods+'\n#include "C18GlassNativeClock.inc"\n'+MAIN
 # The iOS syntax branch still checks every macOS-only test expression by
 # replacing only AppKit setup, not any test/production method.
 if a.syntax_only:
  code=code.replace('#if !TARGET_OS_OSX\n fprintf(stderr,"runtime requires macOS WindowServer\\n");return 2;\n#else', '')
  start=code.index(' [NSApplication sharedApplication]');end=code.index(' CALayer *native=',start)
  code=code[:start]+' CALayer *root=[CALayer layer];root.speed=0;root.timeOffset=0;\n'+code[end:]
  code=code.replace(' [win orderOut:nil];return 0;\n#endif',' return 0;')
 with tempfile.TemporaryDirectory(prefix='slider_ca_clock_') as tmp:
  src=Path(tmp)/'clock.m';src.write_text(code)
  common=['-fobjc-arc','-fblocks','-Wall','-Wextra','-Werror','-I',str(ROOT)]
  if a.syntax_only:
   for arch in ('arm64','arm64e'):
    subprocess.run(['clang','-fsyntax-only',*common,'-isysroot','/opt/theos/sdks/iPhoneOS16.5.sdk','-target',arch+'-apple-ios15.0',str(src)],check=True)
   print('SLIDER_REAL_CA_CLOCK_DUAL_SYNTAX_OK (no runtime execution)')
  else:
   exe=Path(tmp)/'clock'
   subprocess.run(['xcrun','--sdk','macosx','clang',*common,'-O2','-framework','Foundation','-framework','QuartzCore','-framework','AppKit',str(src),'-o',str(exe)],check=True)
   subprocess.run([str(exe)],check=True,timeout=90)
if __name__=='__main__':main()
