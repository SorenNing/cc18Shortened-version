#!/usr/bin/env python3
"""Verify universal strip-capsule corner radius math and source/ABI guards (not device)."""
from pathlib import Path
import math

ROOT = Path(__file__).resolve().parents[1]
inc = (ROOT / 'C18GlassPillRadius.inc').read_text()
host = (ROOT / 'C18GlassHost.m').read_text()

# Python mirror of C18PillIsStripRatio / C18PillRadiusForStrip
def is_strip_ratio(radius, w, h):
    if not (math.isfinite(radius) and math.isfinite(w) and math.isfinite(h)) or radius <= 0:
        return False
    short_s, long_s = min(w, h), max(w, h)
    if short_s < 2 or short_s > 110 or long_s < short_s * 1.25:
        return False
    ratio = radius / short_s
    return 0.28 < ratio < 0.44

def pill_radius(orig, w, h, confirmed):
    if not math.isfinite(orig) or orig <= 0:
        return orig
    if w >= 2 and h >= 2:
        short_s = min(w, h)
        if confirmed or is_strip_ratio(orig, w, h):
            return short_s * 0.5
        return orig
    return orig * (0.5 / 0.35) if confirmed else orig

# Test across multiple iPhone cell sizes (64..80pt)
cases = 0
for cell in (64.0, 68.0, 72.0, 76.0, 80.0):
    gap = 14.0
    r_strip = cell * 0.35
    r_circle = cell * 0.50
    two = 2 * cell + gap
    r_2x2 = two * 0.20
    # 1x1 circle stays unchanged
    assert abs(pill_radius(r_circle, cell, cell, False) - r_circle) < 1e-9; cases += 1
    # All 1xN / Nx1 strips upgrade to exact shortSide / 2
    for w, h in ((two, cell), (3*cell+2*gap, cell), (4*cell+3*gap, cell), (cell, two), (cell, 3*cell+2*gap)):
        got = pill_radius(r_strip, w, h, True)
        assert abs(got - cell * 0.5) < 1e-9; cases += 1
        got2 = pill_radius(r_strip, w, h, False)
        assert abs(got2 - cell * 0.5) < 1e-9; cases += 1
        # Idempotent when already pill radius
        assert abs(pill_radius(got, w, h, False) - got) < 1e-9; cases += 1
    # Zero-bounds pre-layout strip scales 0.35 -> 0.50 cleanly
    assert abs(pill_radius(r_strip, 0.0, 0.0, True) - cell * 0.5) < 1e-9; cases += 1
    # >=2x2 blocks (2x2, 4x2, expanded) stay untouched
    for w, h, r in ((two, two, r_2x2), (4*cell+3*gap, two, r_2x2), (150.0, 360.0, 52.5)):
        assert abs(pill_radius(r, w, h, False) - r) < 1e-9; cases += 1

# Source/ABI/once-install guards
assert '#include "C18GlassPillRadius.inc"' in host
assert 'C18GlassInstallPillRadius();' in host
assert 'C18PillPrepareTile(view);' in host
assert 'C18PillApplyFocusRadius(view);' in host
assert 'C18PillSyncCompactSliders(view);' in host
assert 'static BOOL installed[4];' in inc
for sel in ('_cornerRadius', 'compactRadius', '_updateBackgroundRadius', 'setContinuousSliderCornerRadius:'):
    assert f'"{sel}"' in inc
assert inc.count('C18HookCanInstall(') >= 10
assert 'if (c18PillSliderRadiusOriginal)' in inc
assert 'C18PillViewIsExpanded' in inc
print(f'PILL_STRIP_RADIUS_OK cases={cases} (math + source/ABI/once-install guards; not device)')
