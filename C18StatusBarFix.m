#import "C18Five.h"
#import "C18HookRuntime.h"
#import <CoreFoundation/CoreFoundation.h>
#import <QuartzCore/QuartzCore.h>
#import <dlfcn.h>
#import <math.h>
#import <stdint.h>

extern void MSHookMessageEx(Class,SEL,IMP,IMP *);

// ControlCenter18.dylib hooks -[CCUIStatusBar layoutSubviews] without checking
// the iOS major version and adds `_verticalSecondaryServiceDelta * (1 - p)` to
// `_compactTrailingStatusBar.center.y` (where `p` is the latest
// `clampedPresentationProgress` stored in its presentation-provider hooks,
// initialized to 1.0). On iOS 16 Dual-SIM devices, native CCUIStatusBar
// already positions `_compactTrailingStatusBar` to cancel the header's
// dismissed translation; adding that delta again drops the trailing status bar
// (Wi-Fi/signal/battery) down by ~23-25pt on pull-down and throughout the
// dismissal settle window. Scope this compensation strictly to iOS 16 when
// ControlCenter18.dylib is active so single-SIM and iOS 17+ stay untouched.

static BOOL gSBStatusBarBatchInstalled;
static BOOL gSBSlideUpBatchInstalled;
static BOOL gSBStatusBarLayoutInstalled;
static double gC18SBClampedProgress = 1.0;

static id (*oSBStatusBarBatch)(id,SEL,id,id);
static id (*oSBSlideUpBatch)(id,SEL,id,id);
static void (*oSBStatusBarLayout)(id,SEL);

static BOOL C18SBIsIOS16SpringBoard(void);
static BOOL C18SBControlCenter18Enabled(void);
static double C18SBCompactTrailingOffset(double delta,double clampedProgress);
static UIView *C18SBCompactTrailingView(id statusBar);
static void C18SBRecordProgress(id state);
static void C18SBUndoCompactTrailingShift(id statusBar,double clampedProgress,
                                          UIView *beforeCompact,BOOL hadBeforeCenter,
                                          CGPoint beforeCenter,CAAnimation *beforePosAnim);
static id C18SBStatusBarBatchHook(id self,SEL cmd,id state,id previous);
static id C18SBSlideUpBatchHook(id self,SEL cmd,id state,id previous);
static void C18SBStatusBarLayoutHook(id self,SEL cmd);

static BOOL C18SBIsIOS16SpringBoard(void) {
    NSOperatingSystemVersion version = NSProcessInfo.processInfo.operatingSystemVersion;
    if (version.majorVersion != 16) return NO;
    return [[NSBundle.mainBundle bundleIdentifier] isEqualToString:@"com.apple.springboard"];
}

static BOOL C18SBControlCenter18Enabled(void) {
    if (!objc_getClass("C18Shell")) return NO;
    void *sym = dlsym(RTLD_DEFAULT, "C18TweakEnabled");
    if (sym) return ((BOOL(*)(void))sym)();
    CFPreferencesAppSynchronize(CFSTR("com.evgeniy558.controlcenter18"));
    id value = CFBridgingRelease(CFPreferencesCopyAppValue(CFSTR("Enabled"), CFSTR("com.evgeniy558.controlcenter18")));
    return value == nil || ([value isKindOfClass:NSNumber.class] && [value boolValue]);
}

static double C18SBCompactTrailingOffset(double delta,double clampedProgress) {
    if (!(delta > 0.0) || !isfinite(delta)) return 0.0;
    double p = clampedProgress;
    if (p > 1.0) p = 1.0;
    p = fmax(p, 0.0);
    if (!isfinite(p)) p = 0.0;
    return delta * (1.0 - p);
}

static UIView *C18SBCompactTrailingView(id statusBar) {
    if (!statusBar) return nil;
    Ivar ivCompact = class_getInstanceVariable(object_getClass(statusBar), "_compactTrailingStatusBar");
    if (!ivCompact || !C18HookTypeMatches(ivar_getTypeEncoding(ivCompact), "@")) return nil;
    id compactObj = object_getIvar(statusBar, ivCompact);
    return [compactObj isKindOfClass:UIView.class] ? (UIView *)compactObj : nil;
}

static void C18SBRecordProgress(id state) {
    if (!state) return;
    SEL sel = sel_registerName("clampedPresentationProgress");
    if (!C18HookCanInstall(object_getClass(state), sel, "d", @[])) return;
    double value = ((double(*)(id,SEL))objc_msgSend)(state, sel);
    gC18SBClampedProgress = value;
}

static void C18SBUndoCompactTrailingShift(id statusBar,double clampedProgress,
                                          UIView *beforeCompact,BOOL hadBeforeCenter,
                                          CGPoint beforeCenter,CAAnimation *beforePosAnim) {
    if (!statusBar) return;
    Class cls = object_getClass(statusBar);
    Ivar ivDelta = class_getInstanceVariable(cls, "_verticalSecondaryServiceDelta");
    if (!ivDelta || !C18HookTypeMatches(ivar_getTypeEncoding(ivDelta), "d")) return;
    double delta = *(const double *)((const uint8_t *)(__bridge const void *)statusBar + ivar_getOffset(ivDelta));
    double shift = C18SBCompactTrailingOffset(delta, clampedProgress);
    if (!(shift > 0.0)) return;
    UIView *compact = C18SBCompactTrailingView(statusBar);
    if (!compact) return;
    CGPoint afterCenter = compact.center;
    if (!isfinite(afterCenter.x) || !isfinite(afterCenter.y)) return;
    CGPoint targetCenter = CGPointMake(afterCenter.x, afterCenter.y - shift);
    CALayer *layer = compact.layer;
    CAAnimation *afterPosAnim = [layer animationForKey:@"position"];
    BOOL sameView = hadBeforeCenter && beforeCompact == compact;
    BOOL unchanged = sameView &&
        fabs(targetCenter.x - beforeCenter.x) < 1e-3 &&
        fabs(targetCenter.y - beforeCenter.y) < 1e-3;

    // ControlCenter18.dylib's 0x8a4c mutates compact.center inside UIKit's
    // animation batch, which would otherwise attach a bogus position animation
    // to targetCenter + shift. Undo both the model offset and that spurious
    // position animation cleanly, then commit any real move natively.
    [UIView performWithoutAnimation:^{
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        if (sameView) {
            compact.center = unchanged ? targetCenter : beforeCenter;
            if (afterPosAnim != beforePosAnim) {
                [layer removeAnimationForKey:@"position"];
                if (unchanged && beforePosAnim) [layer addAnimation:beforePosAnim forKey:@"position"];
            }
        } else {
            compact.center = targetCenter;
            if (afterPosAnim) [layer removeAnimationForKey:@"position"];
        }
        [CATransaction commit];
    }];
    if (sameView && !unchanged) {
        compact.center = targetCenter;
    }
}

static id C18SBStatusBarBatchHook(id self,SEL cmd,id state,id previous) {
    if (NSThread.isMainThread) C18SBRecordProgress(state);
    return oSBStatusBarBatch ? oSBStatusBarBatch(self, cmd, state, previous) : nil;
}

static id C18SBSlideUpBatchHook(id self,SEL cmd,id state,id previous) {
    if (NSThread.isMainThread) C18SBRecordProgress(state);
    return oSBSlideUpBatch ? oSBSlideUpBatch(self, cmd, state, previous) : nil;
}

static void C18SBStatusBarLayoutHook(id self,SEL cmd) {
    UIView *beforeCompact = nil;
    BOOL hadBeforeCenter = NO;
    CGPoint beforeCenter = CGPointZero;
    CAAnimation *beforePosAnim = nil;
    if (NSThread.isMainThread) {
        beforeCompact = C18SBCompactTrailingView(self);
        if (beforeCompact) {
            CGPoint c = beforeCompact.center;
            if (isfinite(c.x) && isfinite(c.y)) {
                hadBeforeCenter = YES;
                beforeCenter = c;
            }
            beforePosAnim = [beforeCompact.layer animationForKey:@"position"];
        }
    }
    if (oSBStatusBarLayout) oSBStatusBarLayout(self, cmd);
    if (!NSThread.isMainThread) return;
    C18SBUndoCompactTrailingShift(self, gC18SBClampedProgress,
                                  beforeCompact, hadBeforeCenter, beforeCenter, beforePosAnim);
}

void C18StatusBarFixInstall(void) {
    if (!NSThread.isMainThread) return;
    if (gSBStatusBarLayoutInstalled) return;
    if (!C18SBIsIOS16SpringBoard() || !C18SBControlCenter18Enabled()) return;

    SEL batchSel = sel_registerName("animationBatchForTransitionState:previousTransitionState:");
    Class sbProvider = objc_getClass("CCUIOverlayStatusBarPresentationProvider");
    if (!gSBStatusBarBatchInstalled &&
        C18HookCanInstall(sbProvider, batchSel, "@", @[@"@", @"@"])) {
        gSBStatusBarBatchInstalled = YES;
        MSHookMessageEx(sbProvider, batchSel, (IMP)C18SBStatusBarBatchHook, (IMP *)&oSBStatusBarBatch);
    }

    Class suProvider = objc_getClass("CCUIOverlaySlideUpPresentationProvider");
    if (!gSBSlideUpBatchInstalled &&
        C18HookCanInstall(suProvider, batchSel, "@", @[@"@", @"@"])) {
        gSBSlideUpBatchInstalled = YES;
        MSHookMessageEx(suProvider, batchSel, (IMP)C18SBSlideUpBatchHook, (IMP *)&oSBSlideUpBatch);
    }

    if (!gSBStatusBarBatchInstalled && !gSBSlideUpBatchInstalled) return;

    Class statusBarClass = objc_getClass("CCUIStatusBar");
    if (!gSBStatusBarLayoutInstalled &&
        C18HookCanInstall(statusBarClass, @selector(layoutSubviews), "v", @[])) {
        gSBStatusBarLayoutInstalled = YES;
        MSHookMessageEx(statusBarClass, @selector(layoutSubviews), (IMP)C18SBStatusBarLayoutHook, (IMP *)&oSBStatusBarLayout);
    }
}
