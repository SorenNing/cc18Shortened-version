#!/usr/bin/env python3
"""Exercise the actual raster geometry helpers; UIKit integration needs a device."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
code = r'''
#include "C18GlassMath.h"
#include <assert.h>
#include <stdio.h>
static int near(double x,double y){return fabs(x-y)<1e-8;}
int main(void){
 assert(near(C18GlassRoundedRectSDF(30,40,50,50,50).distance,0));
 assert(near(C18GlassRoundedRectSDF(0,50,30,50,30).distance,0));
 assert(near(C18GlassRoundedRectSDF(90,0,90,24,24).distance,0));
 assert(near(C18GlassRoundedRectSDF(50,0,50,50,12).distance,0));
 assert(near(C18GlassRoundedRectSDF(50,0,50,50,0).distance,0));
 assert(isinf(C18GlassRoundedRectSDF(0,0,0,10,1).distance));
 assert(C18GlassRasterScale(NAN,10,2,3,2048,1048576)==0);
 unsigned cases=0;
 for(int i=0;i<=128;i++){
  const double t=i/128.0;
  const double sizes[][2]={{60+330*t,60+800*t},{60+800*t,60+330*t},
     {60+120*t,60},{60,60+180*t},{60+1960*t,60+1960*t},{2,2+130*t}};
  for(unsigned j=0;j<sizeof(sizes)/sizeof(*sizes);j++){
   double w=sizes[j][0], h=sizes[j][1], r=fmin(w,h)/2;
   assert(near(C18GlassRoundedRectSDF(w/2,0,w/2,h/2,r).distance,0));
   assert(near(C18GlassRoundedRectSDF(0,h/2,w/2,h/2,r).distance,0));
   double d=C18GlassRoundedRectSDF(w/3,h/3,w/2,h/2,r).distance;
   assert(near(d,C18GlassRoundedRectSDF(h/3,w/3,h/2,w/2,r).distance));
   for(int p=2;p<=4;p++)for(int k=0;k<2;k++){
    double margin=k?17:2, preferred=k?2:p;
    double sc=C18GlassRasterScale(w,h,margin,preferred,2048,1048576);
    double ew=ceil((w+2*margin)*sc), eh=ceil((h+2*margin)*sc);
    assert(sc>0 && sc<=preferred && ew>0 && eh>0);
    assert(ew<=2048 && eh<=2048 && ew*eh<=1048576);
    cases++;
   }
  }
 }
 for(int theta=0;theta<360;theta++)for(int x=-10;x<=10;x++){
  double angle=theta*acos(-1.0)/180, nx=cos(angle), ny=sin(angle), d=x/10.;
  double a=C18GlassRimCoverage(d,nx,ny);
  assert(a>=0 && a<=1 && near(a+C18GlassRimCoverage(-d,nx,ny),1));
  cases++;
 }
 printf("GLASS_GEOMETRY_OK %u cases\n",cases);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    source = p / 'geometry.c'
    source.write_text(code)
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c99', '-Wall', '-Wextra', '-Werror',
                    '-I', str(root), str(source), '-lm', '-o', str(p/'geometry')], check=True)
    subprocess.run([str(p/'geometry')], check=True)
renderer = (root/'C18GlassView.m').read_text()
assert 'effectWithStyle:UIBlurEffectStyleLight' in renderer
assert 'SystemChromeMaterial' not in renderer
assert '[self c18Preview:spec]' in renderer and '_resizeShadow.shadowPath' in renderer
assert '[view c18Revoke]' in renderer
host = (root/'C18GlassHost.m').read_text()
assert '_expandedModule' in host and 'ControlCenterModuleBackground' in host
assert 'anchor.layer.mask==b.blank' in host
assert 'MSHookMessageEx(materialClass' not in host
print('GLASS_INTEGRATION_SOURCE_OK (not UIKit runtime verification)')

# Lock the three ported raster effects separately from the configurable tint.
import hashlib
assert hashlib.sha256(renderer[renderer.index('static double C18GlowProfile'):renderer.index('static dispatch_queue_t C18RasterQueue')].encode()).hexdigest()=='b3aac6b60c418a848421ab823b4987ad3d6918cdf671106eb432c6d8443a7bf6'
assert 'colorWithRed:0.38 green:0.43 blue:0.52 alpha:0.10' in renderer
assert 'tint.backgroundColor=[UIColor colorWithWhite:0.40 alpha:' not in host
for name,call in [('Slider','C18GlassVisitSlider(view,scope,seen)'),('Connectivity','C18GlassVisitConnectivity(view,scope,seen)'),('Panels','C18GlassVisitPanels(shell,shellRoot,seen)')]:
    assert '#include "C18Glass'+name+'.inc"' in host and call in host
assert 'finishingCollapse=YES' in host
print('SIX_FIX_INTEGRATION_AND_ORIGINAL_RASTERS_OK')

panels=(root/'C18GlassPanels.inc').read_text()
assert 'C18PanelRetainWhileAttached' in panels and 'C18PanelRetainWhileAttached(b,shellRoot)' in host
assert 'card.superview==host' in panels and 'C18PanelLast' not in panels
connectivity=(root/'C18GlassConnectivity.inc').read_text()
assert 'previewForDismissingMenuWithConfiguration:' in connectivity
assert 'C18GlassBind(surface,scope,YES,NO,radius,seen)' in connectivity
assert 'C18GlassVisitUptime(wrapper,content,seen)' in host
assert 'binding.anchor.layer.presentationLayer' in host and 'followTransitionBounds:' in renderer
print('TRANSITION_SCOPES_AND_TINT_OK')

# Targeted 1.0.4 paths: use the regular round-button plate after state updates
# and one stable media anchor rather than visiting its wrappers and artwork.
assert 'updateForStateChangeAnimated:' in connectivity and 'C18GlassRoundState' in connectivity
assert 'C18GlassBindRound(button,scope,[NSMutableSet set]);' in connectivity
assert 'if (C18MediaAlign(b)) { C18GlassApplyVisibility(b); return; }' in host
assert host.index('if (C18MediaAlign(b))') < host.index('// Match the real affine geometry')
assert 'if ([content isDescendantOfView:shellRoot]) C18GlassBindMedia(content,seen);' in host
assert 'C18GlassBindRound(node,view,seen);' in connectivity
assert host.index('C18GlassIs(b.module,"C18ConnectivityView")') < host.index('CAAnimation *animation=[a.layer')
follow=renderer.split('- (void)followTransitionBounds:',1)[1].split('- (void)endTransitionGeometry',1)[0]
assert follow.index('!C18MakeSpec(') < follow.index('[super setBounds:bounds]')
assert '[self c18Install:cached spec:spec key:key]' in follow and '_installedRaster' in follow
print('ROUND_STATE_AND_MEDIA_HANDOFF_OK (source guards)')

slider = (root/'C18GlassSlider.inc').read_text()
assert 'C18GlassInstallSliders' in host and 'C18GlassInstallSliders' in slider
assert 'C18SliderSyncGeometry' in slider and 'C18SliderStopObserving' in host
assert '_handleFluidSliderInteractionUpdate:' in slider and 'layoutElasticContentViews' in slider
assert 'primarySlider' in slider and 'b.sliderTrack' in host
assert 'C18GlassRefreshRound(view)' in host and 'C18MediaClosing==content && C18MediaLink' in host
assert 'spec.continuous=NO;' in renderer
print('SLIDER_AND_FOUR_FIX_GUARDS_OK')

assert 'colorWithWhite:0.40 alpha:0.35' in renderer and '_neutralTintLayer' in renderer
assert 'kCACornerCurveCircular' in renderer and '_material.layer.cornerCurve=continuous' not in renderer
assert 'C18LookupCachedRaster' in renderer and 'C18CacheEntries = 32' in renderer
assert 'C18GlassSuppressSurface' in host and 'p.clipsToBounds=NO' in host
print('ALL_MODULES_EDGE_FLASH_AND_TINT_OK')

assert '1.30 * pow(ny2, 0.8)' in renderer
