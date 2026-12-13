#import <UIKit/UIKit.h>
#import "C18Five.h"
#import "C18MusicPreference.h"
extern void MSHookMessageEx(Class,SEL,IMP,IMP *);

static void (*c18MusicOriginalVisibility)(id,SEL);

static Ivar C18MusicIvar(id object,const char *name,const char *type) {
    Ivar ivar=class_getInstanceVariable(object_getClass(object),name);
    return ivar && C18HookTypeMatches(ivar_getTypeEncoding(ivar),type) ? ivar : NULL;
}
static id C18MusicObjectIvar(id object,const char *name) {
    Ivar ivar=C18MusicIvar(object,name,"@");
    return ivar ? object_getIvar(object,ivar) : nil;
}
static BOOL C18MusicLaunchAllowedLayout(id media) {
    Ivar ivar=C18MusicIvar(media,"_layout","q");
    if (!ivar) return NO;
    int64_t layout=0;
    memcpy(&layout,(const char *)(__bridge const void *)media+ivar_getOffset(ivar),sizeof(layout));
    // The upstream action is a no-op in layout states 0, 3 and 4.
    return layout>=0 && layout<=9 && layout!=0 && layout!=3 && layout!=4;
}
static id C18MusicPlayerPart(id player,const char *name) {
    SEL selector=sel_registerName(name);
    id part=C18MusicGetObject(player,selector);
    return part ?: C18MusicGetObject(C18MusicGetObject(player,sel_registerName("controlsView")),selector);
}
static BOOL C18MusicNoLocalPID(id waveform) {
    SEL selector=sel_registerName("nowPlayingPID");
    Method method=class_getInstanceMethod(object_getClass(waveform),selector);
    if (C18HookSignatureMatches(method,"i",@[])) return ((int(*)(id,SEL))objc_msgSend)(waveform,selector)==0;
    if (C18HookSignatureMatches(method,"q",@[])) return ((int64_t(*)(id,SEL))objc_msgSend)(waveform,selector)==0;
    id pid=C18MusicGetObject(waveform,selector);
    return [pid isKindOfClass:NSNumber.class] && [pid longLongValue]==0;
}
static BOOL C18MusicCanRedirect(id media,UIControl *sender) {
    if (!NSThread.isMainThread || !C18FiveIsPresented() || !sender.window ||
        !sender.enabled || !sender.userInteractionEnabled || !C18MusicLaunchAllowedLayout(media)) return NO;
    // Re-check identity, even if the system has rebuilt its artwork view.
    if (sender!=C18MusicPlayerPart(C18MusicObjectIvar(media,"_np"),"artworkView")) return NO;
    id shell=C18FiveLiveShell();
    SEL editing=sel_registerName("isEditing");
    if (!C18HookCanInstall(object_getClass(shell),editing,"B",@[]) || C18FiveBool(shell,editing)) return NO;
    id lock=C18MusicGetObject(objc_getClass("SBLockScreenManager"),sel_registerName("sharedInstance"));
    SEL locked=sel_registerName("isUILocked");
    if (!C18HookCanInstall(object_getClass(lock),locked,"B",@[]) || ((BOOL(*)(id,SEL))objc_msgSend)(lock,locked)) return NO;
    id controller=C18MusicGetObject(objc_getClass("SBMediaController"),sel_registerName("sharedInstance"));
    SEL application=sel_registerName("nowPlayingApplication");
    if (!C18HookCanInstall(object_getClass(controller),application,"@",@[]) || C18MusicGetObject(controller,application)) return NO;
    // Match the controller that receives the original launch. Its waveform
    // PID detects sessions (including paused ones) without relying on isPlaying.
    id vc=C18MusicObjectIvar(media,"_vc");
    id waveform=C18MusicGetObject(vc,sel_registerName("waveformController"));
    return C18MusicNoLocalPID(waveform);
}
static BOOL C18MusicOpenSelectedApp(NSString *identifier) {
    if (!C18MusicIsInstalledUserApp(C18MusicApplication(identifier))) return NO;
    id workspace=C18MusicWorkspace();
    SEL open=sel_registerName("openApplicationWithBundleID:");
    id center=C18MusicGetObject(objc_getClass("SBControlCenterController"),sel_registerName("sharedInstance"));
    SEL dismiss=sel_registerName("dismissAnimated:");
    if (!C18HookCanInstall(object_getClass(workspace),open,"B",@[@"@"]) ||
        !C18HookCanInstall(object_getClass(center),dismiss,"v",@[@"B"])) return NO;
    if (!((BOOL(*)(id,SEL,NSString *))objc_msgSend)(workspace,open,identifier)) return NO;
    ((void(*)(id,SEL,BOOL))objc_msgSend)(center,dismiss,YES);
    return YES;
}
static void C18MusicArtworkTapped(id media,SEL cmd,UIControl *sender) {
    (void)cmd;
    SEL original=sel_registerName("_launchNowPlayingApp");
    if (NSThread.isMainThread && C18FiveIsPresented()) {
        NSString *selected=C18MusicSelectedIdentifier();
        if (![selected isEqualToString:C18MusicSystemID] && C18MusicCanRedirect(media,sender) && C18MusicOpenSelectedApp(selected)) return;
    }
    if (C18HookCanInstall(object_getClass(media),original,"v",@[]))
        ((void(*)(id,SEL))objc_msgSend)(media,original);
}
static void C18MusicUpdateVisibility(id media,SEL cmd) {
    c18MusicOriginalVisibility(media,cmd);
    if (!NSThread.isMainThread) return;
    id player=C18MusicObjectIvar(media,"_np");
    UIControl *artwork=C18MusicPlayerPart(player,"artworkView");
    id header=C18MusicPlayerPart(player,"headerView");
    if (![artwork isKindOfClass:UIControl.class] || ![artwork isDescendantOfView:media] ||
        artwork==C18MusicGetObject(header,sel_registerName("labelView"))) return;
    SEL replacement=sel_registerName("c18NingIdleArtworkTapped:");
    SEL original=sel_registerName("_launchNowPlayingApp");
    NSArray *actions=[artwork actionsForTarget:media forControlEvent:UIControlEventTouchUpInside];
    if (![actions containsObject:NSStringFromSelector(original)]) return;
    [artwork removeTarget:media action:original forControlEvents:UIControlEventTouchUpInside];
    if (![actions containsObject:NSStringFromSelector(replacement)])
        [artwork addTarget:media action:replacement forControlEvents:UIControlEventTouchUpInside];
}
void C18MusicLaunchInstall(void) {
    static BOOL installed;
    if (installed || !NSThread.isMainThread) return;
    NSInteger major=NSProcessInfo.processInfo.operatingSystemVersion.majorVersion;
    if ((major!=16 && major!=17) || ![NSBundle.mainBundle.bundleIdentifier isEqualToString:@"com.apple.springboard"]) return;
    Class cls=objc_getClass("C18NowPlayingView");
    SEL visibility=sel_registerName("c18_updateVisibility");
    if (!C18HookCanInstall(cls,visibility,"v",@[]) ||
        !C18HookCanInstall(cls,sel_registerName("_launchNowPlayingApp"),"v",@[])) return;
    if (!class_addMethod(cls,sel_registerName("c18NingIdleArtworkTapped:"),(IMP)C18MusicArtworkTapped,"v@:@")) return;
    installed=YES;
    MSHookMessageEx(cls,visibility,(IMP)C18MusicUpdateVisibility,(IMP *)&c18MusicOriginalVisibility);
}
