#!/usr/bin/env python3
"""Static wiring/scope checks; actual media session routing needs a device."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def text(name):
    return (ROOT / name).read_text()


def main():
    launch = text('C18MusicLaunch.m')
    bridge = text('Settings/C18SettingsBridge.m')
    prefs = text('C18MusicPreference.h')
    workflow = text('.github/workflows/build.yml')
    bind = launch.split('static void C18MusicUpdateVisibility(', 1)[1].split('void C18MusicLaunchInstall(', 1)[0]
    assert bind.index('c18MusicOriginalVisibility(media,cmd)') < bind.index('actionsForTarget:media')
    assert 'artwork==C18MusicGetObject(header,sel_registerName("labelView"))' in bind
    assert bind.count('removeTarget:media') == bind.count('addTarget:media') == 1
    assert bind.count('forControlEvents:UIControlEventTouchUpInside') == 2
    assert launch.count('MSHookMessageEx(cls,visibility') == 1 and 'installed=YES;' in launch
    assert 'MSHookMessageEx(cls,sel_registerName("_launchNowPlayingApp")' not in launch
    assert 'C18MusicLaunchInstall();' in text('Tweak.m') and 'C18MusicLaunch.m)' in workflow
    assert 'tools/test_music_launch.py' in workflow and 'workflow_dispatch:' in workflow and '\n  push:' not in workflow
    guards = launch.split('static BOOL C18MusicCanRedirect(', 1)[1].split('static BOOL C18MusicOpenSelectedApp(', 1)[0]
    for guard in ('C18FiveIsPresented()', 'sender.window', 'sender!=C18MusicPlayerPart', 'isEditing', 'isUILocked', 'nowPlayingApplication', 'C18MusicNoLocalPID(waveform)'):
        assert guard in guards, guard
    pid = launch.split('static BOOL C18MusicNoLocalPID(', 1)[1].split('static BOOL C18MusicCanRedirect(', 1)[0]
    assert 'nowPlayingPID' in pid and '[pid longLongValue]==0' in pid
    assert 'sel_registerName("isPlaying")' not in launch
    tap = launch.split('static void C18MusicArtworkTapped(', 1)[1].split('static void C18MusicUpdateVisibility(', 1)[0]
    assert '![selected isEqualToString:C18MusicSystemID] && C18MusicCanRedirect(media,sender) && C18MusicOpenSelectedApp(selected)' in tap
    assert 'objc_msgSend)(media,original)' in tap
    opened = launch.split('static BOOL C18MusicOpenSelectedApp(', 1)[1].split('static void C18MusicArtworkTapped(', 1)[0]
    assert 'C18MusicIsInstalledUserApp(C18MusicApplication(identifier))' in opened
    assert opened.index('objc_msgSend)(workspace,open,identifier)) return NO') < opened.index('objc_msgSend)(center,dismiss,YES)')
    assert 'CFSTR("IdleMusicBundleID")' in prefs and 'CFSTR("com.ning.controlcenter18.music")' in prefs
    assert 'CFPreferencesCopyAppValue(C18MusicPreferenceKey,C18MusicPreferenceDomain)' in prefs
    assert 'CFPreferencesSetAppValue(C18MusicPreferenceKey,system ? NULL' in bridge
    assert bridge.count('preferenceSpecifierNamed:@"空闲时打开的音乐 App"') == 1
    for native in ('PSListItemsController', 'detail:picker cell:2', 'setValues:values titles:titles', 'spec==state.music', 'C18NativeLiveSpecifier(host,path)==state.music'):
        assert native in bridge, native
    print('MUSIC_ARTWORK_SCOPE_OK: static wiring; not an iOS runtime test')


if __name__ == '__main__':
    main()
