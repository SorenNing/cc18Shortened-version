"""Default-on patch for the two reviewed CC18 core baselines (no preference writes)."""
import struct
from macho_layout import slices

# Starts at objc_opt_respondsToSelector branch after CFPreferencesCopyAppValue.
SITES = {0: 0x2BE80, 0x80000002: 0x2ECE4}


def _regions(image):
    for subtype, start, size in slices(image):
        site=SITES[subtype]
        assert site+48<size
        pos=start+32
        found=False
        for _ in range(struct.unpack_from('<I',image,start+16)[0]):
            cmd,n=struct.unpack_from('<II',image,pos)
            if cmd==0x19:
                for i in range(struct.unpack_from('<I',image,pos+64)[0]):
                    s=pos+72+i*80
                    if image[s:s+32]==b'__text'.ljust(16,b'\0')+b'__TEXT'.ljust(16,b'\0'):
                        addr,length,fo=struct.unpack_from('<QQI',image,s+32)
                        assert addr==fo and fo<=site-20 and site+48<=fo+length
                        found=True
            pos+=n
        assert found
        yield start+site


def validate_state(image, enabled):
    for site in _regions(image):
        words=struct.unpack_from('<13I', image,site-20)
        # Confirm original nil jump, saved value path, release and cache store.
        assert words[0]==0xb4000120 and words[1]==0xaa0003f3
        assert words[6]==0xaa1303e0 and words[7]>>26==0b100101
        assert words[8]==0x14000004 and words[12]==0x3923c2a0
        branch,nil1,nil2,nil3=words[5],*words[9:12]
        if enabled:
            assert (branch,nil1,nil2,nil3)==(0x360000e0,0x52800020,0x3923c2a0,0x14000004)
        else:
            assert (branch,nil1,nil2,nil3)==(0x360000c0,0x3923c2bf,0x14000005,0x52800000)


def patch_default_on(image):
    validate_state(image,False)
    result=bytearray(image)
    for site in _regions(image):
        # Saved value: the original boolValue path is byte-for-byte unchanged.
        # An unsupported object has BOOL false in w0 from the responder check;
        # let it enter the original store/release path without the redundant mov.
        struct.pack_into('<I',result,site,0x360000e0)
        # Missing object: store 1 and skip the value release, as before.
        struct.pack_into('<3I',result,site+16,0x52800020,0x3923c2a0,0x14000004)
    result=bytes(result)
    validate_state(result,True)
    return result
