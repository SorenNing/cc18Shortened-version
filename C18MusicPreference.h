#pragma once
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <objc/message.h>
#import "C18HookRuntime.h"

#define C18MusicPreferenceDomain CFSTR("com.ning.controlcenter18.music")
#define C18MusicPreferenceKey CFSTR("IdleMusicBundleID")
#define C18MusicSystemID @"com.apple.Music"

static inline BOOL C18MusicValidIdentifier(id value) {
    if (![value isKindOfClass:NSString.class]) return NO;
    NSString *identifier=value;
    if (!identifier.length || identifier.length>255 || ![identifier containsString:@"."]) return NO;
    NSCharacterSet *invalid=[[NSCharacterSet characterSetWithCharactersInString:@"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-"] invertedSet];
    return [identifier rangeOfCharacterFromSet:invalid].location==NSNotFound;
}
static inline NSString *C18MusicSelectedIdentifier(void) {
    CFPreferencesAppSynchronize(C18MusicPreferenceDomain);
    id value=CFBridgingRelease(CFPreferencesCopyAppValue(C18MusicPreferenceKey,C18MusicPreferenceDomain));
    return C18MusicValidIdentifier(value) ? value : C18MusicSystemID;
}
static inline id C18MusicGetObject(id object,SEL sel) {
    return object && C18HookCanInstall(object_getClass(object),sel,"@",@[])
        ? ((id(*)(id,SEL))objc_msgSend)(object,sel) : nil;
}
static inline id C18MusicWorkspace(void) {
    return C18MusicGetObject(objc_getClass("LSApplicationWorkspace"),sel_registerName("defaultWorkspace"));
}
static inline id C18MusicApplication(NSString *identifier) {
    Class cls=objc_getClass("LSApplicationProxy");
    SEL sel=sel_registerName("applicationProxyForIdentifier:");
    return C18MusicValidIdentifier(identifier) && C18HookCanInstall(object_getClass(cls),sel,"@",@[@"@"])
        ? ((id(*)(id,SEL,id))objc_msgSend)(cls,sel,identifier) : nil;
}
static inline BOOL C18MusicIsInstalledUserApp(id app) {
    SEL installed=sel_registerName("isInstalled"),placeholder=sel_registerName("isPlaceholder");
    Class cls=object_getClass(app);
    if (!app || !C18HookCanInstall(cls,installed,"B",@[]) || !C18HookCanInstall(cls,placeholder,"B",@[])) return NO;
    return ((BOOL(*)(id,SEL))objc_msgSend)(app,installed) && !((BOOL(*)(id,SEL))objc_msgSend)(app,placeholder) &&
        [C18MusicGetObject(app,sel_registerName("applicationType")) isEqual:@"User"];
}
