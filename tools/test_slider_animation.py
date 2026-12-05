#!/usr/bin/env python3
"""Execute production animation mapping on macOS; Alpine --syntax-only does not run it."""
from pathlib import Path
import argparse,platform,subprocess,tempfile
ROOT=Path(__file__).resolve().parents[1]
CODE=r'''
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include "C18SliderAnimation.h"
#include <assert.h>
#include <stdio.h>
static unsigned checks;
#define CHECK(x) do {checks++;if(!(x)){fprintf(stderr,"animation assertion line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static id rect(CGRect r){return [NSValue valueWithBytes:&r objCType:@encode(CGRect)];}
static CGFloat component(id v,NSString *key,unsigned i){CGFloat a[4]={0};assert(C18SliderAnimationRead(v,key,a));return a[i];}
static int near(CGFloat a,CGFloat b){return fabs(a-b)<1e-8;}
int main(void){@autoreleasepool{
 CALayer *n=[CALayer layer];n.bounds=CGRectMake(7,-11,120,260);n.cornerRadius=24;
 CABasicAnimation *a=[CABasicAnimation animationWithKeyPath:@"bounds"];
 a.fromValue=rect(CGRectMake(3,-4,60,140));a.toValue=rect(n.bounds);
 a.duration=.83;a.beginTime=123;a.speed=.75;a.timeOffset=.12;a.fillMode=kCAFillModeBoth;a.repeatCount=2;
 a.timingFunction=[CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
 BOOL ok=NO;CABasicAnimation *root=(id)C18SliderMapAnimation(a,C18SliderAnimationRoot,0,0,n,&ok);
 CHECK(ok && root!=a && [root.keyPath isEqual:@"bounds"] && root.beginTime==a.beginTime && root.duration==a.duration);
 CHECK(root.speed==a.speed && root.timeOffset==a.timeOffset && root.repeatCount==2 && root.timingFunction==a.timingFunction);
 CHECK(!root.delegate && [root.fromValue isEqual:a.fromValue]);
 CABasicAnimation *size=(id)C18SliderMapAnimation(a,C18SliderAnimationBounds,2,0,n,&ok);
 CHECK(ok && size.additive && [size.keyPath isEqual:@"bounds"]);
 CHECK(near(component(size.fromValue,@"bounds",0),0) && near(component(size.fromValue,@"bounds",2),-60));
 CHECK(near(component(size.fromValue,@"bounds",3),-120) && near(component(size.toValue,@"bounds",2),0));
 CABasicAnimation *center=(id)C18SliderMapAnimation(a,C18SliderAnimationCenter,0,0,n,&ok);
 CHECK(ok && center.additive && [center.keyPath isEqual:@"position"]);
 CGPoint p;[center.fromValue getValue:&p size:sizeof p];CHECK(near(p.x,-34)&&near(p.y,-53));
 CABasicAnimation *zero=(id)C18SliderMapAnimation(a,C18SliderAnimationZeroCenter,0,0,n,&ok);
 [zero.fromValue getValue:&p size:sizeof p];CHECK(ok&&near(p.x,-30)&&near(p.y,-60));
 CASpringAnimation *spring=[CASpringAnimation animationWithKeyPath:@"bounds.size.width"];
 spring.fromValue=@60;spring.toValue=@120;spring.mass=1.3;spring.stiffness=211;spring.damping=18;spring.initialVelocity=.2;spring.duration=.8;
 CASpringAnimation *sc=(id)C18SliderMapAnimation(spring,C18SliderAnimationCenter,0,0,n,&ok);
 CHECK(ok&&[sc isKindOfClass:CASpringAnimation.class]&&[sc.keyPath isEqual:@"position.x"]);
 CHECK(sc.mass==spring.mass&&sc.stiffness==211&&sc.damping==18&&sc.initialVelocity==.2);
 CHECK(sc.additive&&near([sc.fromValue doubleValue],-30)&&near([sc.toValue doubleValue],0));
 // Separate width and origin animations remain ADDITIVE components of center.
 CABasicAnimation *origin=[CABasicAnimation animationWithKeyPath:@"bounds.origin.x"];origin.fromValue=@3;origin.toValue=@7;
 CABasicAnimation *oc=(id)C18SliderMapAnimation(origin,C18SliderAnimationCenter,0,0,n,&ok);
 CHECK(ok&&oc.additive&&near([oc.fromValue doubleValue],-4));
 CHECK(!C18SliderMapAnimation(origin,C18SliderAnimationBounds,0,0,n,&ok)&&ok);
 CHECK(!C18SliderMapAnimation(origin,C18SliderAnimationZeroCenter,0,0,n,&ok)&&ok);
 spring.additive=YES;spring.fromValue=@(-60);spring.toValue=@0;
 sc=(id)C18SliderMapAnimation(spring,C18SliderAnimationCenter,0,0,n,&ok);
 CHECK(ok&&near([sc.fromValue doubleValue],-30));
 CABasicAnimation *by=[CABasicAnimation animationWithKeyPath:@"bounds.size.height"];by.fromValue=@140;by.byValue=@120;
 CABasicAnimation *bc=(id)C18SliderMapAnimation(by,C18SliderAnimationBounds,17,0,n,&ok);
 CHECK(ok&&near([bc.fromValue doubleValue],-120)&&near([bc.toValue doubleValue],0)&&!bc.byValue);
 CABasicAnimation *pos=[CABasicAnimation animationWithKeyPath:@"position.x"];pos.fromValue=@(-9);pos.toValue=@0;pos.additive=YES;
 CAAnimationGroup *g=[CAAnimationGroup animation];g.animations=@[a,pos];g.duration=2;g.beginTime=42;g.speed=.6;g.timeOffset=.1;
 CAAnimationGroup *gg=(id)C18SliderMapAnimation(g,C18SliderAnimationBounds,2,0,n,&ok);
 CHECK(ok&&gg.animations.count==1&&gg.duration==2&&gg.beginTime==42&&gg.speed==g.speed&&gg.timeOffset==g.timeOffset);
 CHECK(((CABasicAnimation *)g.animations[0]).additive==NO&&a.byValue==nil&&[a.fromValue isEqual:rect(CGRectMake(3,-4,60,140))]);
 CAKeyframeAnimation *k=[CAKeyframeAnimation animationWithKeyPath:@"bounds.size.width"];k.values=@[@60,@90,@120];k.keyTimes=@[@0,@.3,@1];k.duration=.5;
 CAKeyframeAnimation *kc=(id)C18SliderMapAnimation(k,C18SliderAnimationCenter,0,0,n,&ok);
 CHECK((ok&&kc.additive&&[kc.values isEqual:@[@(-30),@(-15),@0]]&&[kc.keyTimes isEqual:k.keyTimes]));
 k.calculationMode=kCAAnimationPaced;CHECK(!C18SliderMapAnimation(k,C18SliderAnimationCenter,0,0,n,&ok)&&!ok);
 k.calculationMode=kCAAnimationLinear;k.values=@[@60,@(NAN)];CHECK(!C18SliderMapAnimation(k,C18SliderAnimationCenter,0,0,n,&ok)&&!ok);
 CABasicAnimation *r=[CABasicAnimation animationWithKeyPath:@"cornerRadius"];r.fromValue=@12;r.toValue=@24;
 CABasicAnimation *rc=(id)C18SliderMapAnimation(r,C18SliderAnimationRadius,0,2.0/3,n,&ok);
 CHECK(ok&&rc.additive&&near([rc.fromValue doubleValue],-12));
 r.fromValue=@0;CHECK(!C18SliderMapAnimation(r,C18SliderAnimationRadius,0,2.0/3,n,&ok)&&!ok);
 printf("SLIDER_NATIVE_ANIMATION_MAP_OK %u assertions (Foundation/QuartzCore, not device)\n",checks);
}return 0;}
'''
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--syntax-only',action='store_true');a=p.parse_args()
 if not a.syntax_only and platform.system()!='Darwin':p.error('runtime needs macOS; use --syntax-only')
 with tempfile.TemporaryDirectory(prefix='slider_animation_') as tmp:
  src=Path(tmp)/'map.m';src.write_text(CODE);common=['-fobjc-arc','-fblocks','-Wall','-Wextra','-Werror','-I',str(ROOT)]
  if a.syntax_only:
   for arch in ('arm64','arm64e'):subprocess.run(['clang','-fsyntax-only',*common,'-isysroot','/opt/theos/sdks/iPhoneOS16.5.sdk','-target',arch+'-apple-ios15.0',str(src)],check=True)
   print('SLIDER_NATIVE_ANIMATION_MAP_DUAL_SYNTAX_OK (not execution)')
  else:
   exe=Path(tmp)/'test';subprocess.run(['xcrun','--sdk','macosx','clang',*common,'-O2','-framework','Foundation','-framework','QuartzCore',str(src),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
if __name__=='__main__':main()
