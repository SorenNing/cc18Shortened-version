"""Exercise the instruction block in both signed baselines without running iOS code."""
import hashlib, struct
from package import ROOT, BASELINES, archive, deb_members
from enable_default import _regions, patch_default_on, validate_state
from prepare_core import sections


def follow(core, start, value):
    # Enter just after the preference lookup. Model only the pinned block:
    # nil jumps directly, non-nil conditionally invokes boolValue and releases.
    pc=start-20; w0=int(value is not None); stored=None; released=False
    for _ in range(14):
        if pc==start+40:
            return stored,released
        ins=struct.unpack_from('<I',core,pc)[0]; following=pc+4
        if ins==0xb4000120:
            if not w0: following=pc+4*((ins>>5)&0x7ffff)
        elif ins in (0x360000c0,0x360000e0):
            if not (w0&1): following=pc+4*((ins>>5)&0x3fff)
        elif ins in (0x14000004,0x14000005):
            following=pc+4*(ins&0x3ffffff)
        elif ins in (0x52800000,0x52800020): w0=(ins>>5)&1
        elif ins in (0x3923c2bf,0x3923c2a0): stored=0 if ins==0x3923c2bf else w0&255
        elif ins>>26==0b100101:
            if pc==start-4: w0=int(value in ('off','on'))
            elif pc==start+8: w0=int(value=='on')
            elif pc==start+36: released=True
            else: raise AssertionError(hex(pc-start))
        else:
            assert pc in (start-16,start-12,start-8,start+4,start+32), hex(ins)
        pc=following
    raise AssertionError('did not reach original cache epilogue')


def check():
    for arch,prefix,digest in BASELINES:
        raw=(ROOT/f'Vendor/baseline-{arch}.deb').read_bytes()
        assert hashlib.sha256(raw).hexdigest()==digest
        m=deb_members(raw); payload=archive(next(v for n,v in m.items() if n.startswith('data.tar')))
        core=payload[prefix+'Library/MobileSubstrate/DynamicLibraries/ControlCenter18.dylib'][1]
        patched=patch_default_on(core); assert len(core)==len(patched)
        before=sections(core); after=sections(patched)
        assert before.keys()==after.keys()
        assert {k for k in before if before[k]!=after[k]}=={(s,'__TEXT','__text') for s in (0,0x80000002)}
        restored=bytearray(patched)
        for site in _regions(core):
            for candidate in (None,'on','off','invalid'):
                assert follow(core,site,candidate)==(int(candidate=='on'),candidate is not None)
                assert follow(patched,site,candidate)==(int(candidate in (None,'on')),candidate is not None)
            restored[site:site+4]=core[site:site+4]
            restored[site+16:site+28]=core[site+16:site+28]
            bad=bytearray(core); bad[site]^=1
            try: patch_default_on(bytes(bad))
            except AssertionError: pass
            else: raise AssertionError('unexpected instruction accepted')
        assert restored==core
        validate_state(patched,True)
    assert 'if (!value) return @YES;' in (ROOT/'Settings/C18EnableControl.m').read_text()
    assert 'setProperty:@YES forKey:@"default"' in (ROOT/'Settings/C18SettingsBridge.m').read_text()
    assert 'value == nil ||' in (ROOT/'C18StatusBarFix.m').read_text()
    print('ENABLE_DEFAULT_OK: both packages, both slices; missing/on/off/invalid; only reviewed instruction ranges changed')


if __name__=='__main__':check()
