#!/usr/bin/env python3
"""Verify iOS 16 Dual-SIM status-bar trailing-offset compensation (source, math & runtime harness)."""
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / "C18StatusBarFix.m").read_text(encoding="utf-8")
tweak = (ROOT / "Tweak.m").read_text(encoding="utf-8")
workflow = (ROOT / ".github/workflows/build.yml").read_text(encoding="utf-8")

# 1. Source scope, ABI, once-install & C99 forward-declaration guards
for token in (
    "version.majorVersion != 16",
    '@"com.apple.springboard"',
    'objc_getClass("C18Shell")',
    '"C18TweakEnabled"',
    '"_verticalSecondaryServiceDelta"',
    '"_compactTrailingStatusBar"',
    '"clampedPresentationProgress"',
    '"animationBatchForTransitionState:previousTransitionState:"',
    '"CCUIOverlayStatusBarPresentationProvider"',
    '"CCUIOverlaySlideUpPresentationProvider"',
    '"CCUIStatusBar"',
    "static BOOL gSBStatusBarBatchInstalled;",
    "static BOOL gSBSlideUpBatchInstalled;",
    "static BOOL gSBStatusBarLayoutInstalled;",
    "static double gC18SBClampedProgress = 1.0;",
    "C18HookCanInstall",
    "C18HookTypeMatches",
    "performWithoutAnimation:",
    'removeAnimationForKey:@"position"',
    "void C18StatusBarFixInstall(void)",
):
    assert token in src, f"Missing guard token in C18StatusBarFix.m: {token}"

assert "FOUNDATION_EXPORT void C18StatusBarFixInstall(void);" in tweak
assert "C18StatusBarFixInstall();" in tweak
assert "C18StatusBarFix.m" in workflow
assert "tools/test_status_bar_fix.py" in workflow

# Verify every static function has a prototype before its first use
static_defs = re.findall(r"(?m)^static\s+[^=;{}\n]+\b(C18SB\w+)\s*\(", src)
for fn in set(static_defs):
    proto = re.search(rf"(?m)^static\s+[^=;{{}}\n]+\b{fn}\s*\([^)]*\)\s*;", src)
    assert proto is not None, f"Missing C99 forward declaration for {fn}"

# 2. Extract and compile the REAL C18SBCompactTrailingOffset C function
m = re.search(
    r"(static double C18SBCompactTrailingOffset\(double delta,double clampedProgress\)\s*\{.*?\n\})",
    src,
    re.S,
)
assert m, "Could not extract C18SBCompactTrailingOffset from C18StatusBarFix.m"
offset_fn = m.group(1)

cc = shutil.which("clang") or shutil.which("cc")
assert cc, "C compiler required for status bar offset test"

harness = f"""
#include <assert.h>
#include <math.h>
#include <stdio.h>

{offset_fn}

/* Exact mirror of ControlCenter18.dylib @ 0x8ad4..0x8b28 */
static double cc18_shift(double delta, double g_p) {{
    if (!(delta > 0.0)) return 0.0;
    double d0 = (g_p > 1.0) ? 1.0 : g_p;
    double d10 = fmax(d0, 0.0); /* ARM64 fmaxnm(NaN, 0.0) == 0.0 */
    return delta * (1.0 - d10);
}}

int main(void) {{
    const double deltas[] = {{-10.0, 0.0, 14.333333333333334, 24.333333333333332, 25.0, NAN}};
    const double progs[] = {{-INFINITY, -0.5, 0.0, 0.001, 0.25, 0.5, 0.75, 0.999, 1.0, 1.5, INFINITY, NAN}};
    int cases = 0;
    for (size_t i = 0; i < sizeof(deltas)/sizeof(*deltas); i++) {{
        for (size_t j = 0; j < sizeof(progs)/sizeof(*progs); j++) {{
            double d = deltas[i];
            double p = progs[j];
            double added = cc18_shift(d, p);
            double undone = C18SBCompactTrailingOffset(d, p);
            assert(fabs(added - undone) < 1e-12);
            double base_y = 22.0;
            double after_cc18 = base_y + added;
            double after_fix = after_cc18 - undone;
            assert(fabs(after_fix - base_y) < 1e-12);
            cases++;
        }}
    }}
    /* Specific regression cases: Dual-SIM 24.3333pt on dismiss (p=0) and expanded (p=1) */
    assert(fabs(C18SBCompactTrailingOffset(24.333333333333332, 0.0) - 24.333333333333332) < 1e-12);
    assert(C18SBCompactTrailingOffset(24.333333333333332, 1.0) == 0.0);
    assert(C18SBCompactTrailingOffset(0.0, 0.0) == 0.0);
    printf("STATUS_BAR_OFFSET_MATH_OK cases=%d\\n", cases);
    return 0;
}}
"""

with tempfile.TemporaryDirectory(prefix="c18-sb-test-") as tmp:
    c_path = Path(tmp) / "test_offset.c"
    bin_path = Path(tmp) / "test_offset"
    c_path.write_text(harness, encoding="utf-8")
    subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(c_path), "-lm", "-o", str(bin_path)], check=True)
    out = subprocess.check_output([str(bin_path)], text=True).strip()
    assert "STATUS_BAR_OFFSET_MATH_OK" in out, out
    print(out)

    # 3. On macOS, also run a real QuartzCore/ObjC harness exercising animation cleanup
    if platform.system() == "Darwin":
        objc_harness = f"""
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#import <math.h>
#import <assert.h>

@interface MockView : NSObject
@property(nonatomic) CGPoint center;
@property(nonatomic, strong) CALayer *layer;
@property(nonatomic) BOOL inAnimBlock;
@end
@implementation MockView
- (instancetype)init {{ if ((self = [super init])) {{ _layer = [CALayer layer]; }} return self; }}
- (void)setCenter:(CGPoint)c {{
    BOOL moved = fabs(_center.x - c.x) > 1e-6 || fabs(_center.y - c.y) > 1e-6;
    _center = c;
    if (_inAnimBlock && moved && ![CATransaction disableActions]) {{
        CABasicAnimation *anim = [CABasicAnimation animationWithKeyPath:@"position"];
        anim.fromValue = [NSValue valueWithPoint:NSMakePoint(c.x, c.y)];
        [_layer addAnimation:anim forKey:@"position"];
    }}
}}
@end

@interface MockStatusBar : NSObject {{
    double _verticalSecondaryServiceDelta;
    MockView *_compactTrailingStatusBar;
}}
@property(nonatomic) double delta;
@property(nonatomic, strong) MockView *compact;
@end
@implementation MockStatusBar
- (void)setDelta:(double)d {{ _verticalSecondaryServiceDelta = d; }}
- (double)delta {{ return _verticalSecondaryServiceDelta; }}
- (void)setCompact:(MockView *)v {{ _compactTrailingStatusBar = v; }}
- (MockView *)compact {{ return _compactTrailingStatusBar; }}
@end

{offset_fn}

int main(void) {{
    @autoreleasepool {{
        MockStatusBar *sb = [MockStatusBar new];
        sb.delta = 24.333333333333332;
        MockView *compact = [MockView new];
        compact.center = CGPointMake(350.0, 22.0);
        sb.compact = compact;

        /* Simulate dismiss animation block (p=0.0): CC18 0x8a4c adds +24.3333 and triggers bogus animation */
        compact.inAnimBlock = YES;
        CGPoint beforeCenter = compact.center;
        CAAnimation *beforeAnim = [compact.layer animationForKey:@"position"];
        assert(beforeAnim == nil);

        /* CC18 0x8a4c shift */
        CGPoint shifted = compact.center;
        shifted.y += C18SBCompactTrailingOffset(sb.delta, 0.0);
        compact.center = shifted;
        assert(fabs(compact.center.y - 46.333333333333332) < 1e-9);
        assert([compact.layer animationForKey:@"position"] != nil);

        /* Compensation mirrors C18SBUndoCompactTrailingShift */
        double undo = C18SBCompactTrailingOffset(sb.delta, 0.0);
        CGPoint target = CGPointMake(compact.center.x, compact.center.y - undo);
        BOOL unchanged = fabs(target.x - beforeCenter.x) < 1e-3 && fabs(target.y - beforeCenter.y) < 1e-3;
        assert(unchanged);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        compact.center = target;
        if ([compact.layer animationForKey:@"position"] != beforeAnim) {{
            [compact.layer removeAnimationForKey:@"position"];
        }}
        [CATransaction commit];

        assert(fabs(compact.center.y - 22.0) < 1e-9);
        assert([compact.layer animationForKey:@"position"] == nil);

        /* Simulate real move (22 -> 28) inside animation block + CC18 shift (+24.3333) */
        beforeCenter = compact.center;
        beforeAnim = [compact.layer animationForKey:@"position"];
        compact.center = CGPointMake(350.0, 28.0 + undo);
        target = CGPointMake(compact.center.x, compact.center.y - undo);
        unchanged = fabs(target.x - beforeCenter.x) < 1e-3 && fabs(target.y - beforeCenter.y) < 1e-3;
        assert(!unchanged);
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        compact.center = beforeCenter;
        if ([compact.layer animationForKey:@"position"] != beforeAnim) {{
            [compact.layer removeAnimationForKey:@"position"];
        }}
        [CATransaction commit];
        compact.center = target;
        assert(fabs(compact.center.y - 28.0) < 1e-9);
        assert([compact.layer animationForKey:@"position"] != nil);
        printf("STATUS_BAR_MACOS_ANIMATION_HARNESS_OK\\n");
    }}
    return 0;
}}
"""
        m_path = Path(tmp) / "test_anim.m"
        m_bin = Path(tmp) / "test_anim"
        m_path.write_text(objc_harness, encoding="utf-8")
        subprocess.run(
            ["clang", "-fobjc-arc", "-Wall", "-Wextra", "-Werror",
             "-framework", "Foundation", "-framework", "QuartzCore",
             str(m_path), "-o", str(m_bin)],
            check=True,
        )
        mout = subprocess.check_output([str(m_bin)], text=True).strip()
        assert "STATUS_BAR_MACOS_ANIMATION_HARNESS_OK" in mout, mout
        print(mout)

print("STATUS_BAR_FIX_GUARDS_OK")
