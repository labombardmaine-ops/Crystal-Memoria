"""Hero Test: the hero built literally from the UE 5.9 model card (Hero_UE59_Package).

Comparison only, never exported to the game. The card's 5 cm voxels and 27-voxel height
give a chunkier hero than the working one (3 cm voxels).

Card sizes (W x D x H): head 12x12x11, torso 10x6x9, arms 3x3x7, legs 4x4x8,
back scabbard 3x4x12 at 45 degrees. Colours are the card's sRGB hex codes. Details the
card leaves open (hair shape, eyebrows, ears, the trim colour) follow the turnaround and
3/4 renders. The renders show a lavender trim where the card's hex list says light pink
#FF66B2, so the trim uses the renders' lavender and the card's pink is kept as TUNIC_TRIM_CARD.

Game axes: x forward, y right, z up. A cell index y covers [y, y+1), so the body is centred on y = 0.
Part names match the working hero, so its Idle/Run/Sword slash/Shield block clips play on it.
Weighting is rigid (the card says 100% rigid per voxel), so there are no soft joints.

  python3 Tools/model_workshop/hero_test.py [out_dir]
"""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from import_models import Builder  # noqa: E402

HEX = {
    'SKIN': '#F5C6A5', 'SKIN_BLUSH': '#E8A384', 'MOUTH': '#D99B78',
    'HAIR': '#6E3F24', 'HAIR_DARK': '#4F2B17',
    'EYE_IRIS': '#6E479B', 'EYE_PUPIL': '#1E1A24', 'EYE_SHINE': '#FFFFFF',
    'TUNIC': '#E6398A', 'TUNIC_SHADE': '#B8256B', 'TUNIC_TRIM': '#A77BD6', 'TUNIC_TRIM_CARD': '#FF66B2',
    'LEATHER': '#6B3E26', 'TROUSERS': '#4A2574', 'BOOTS': '#7A4824', 'BOOT_SOLE': '#5C3418',
    'GOLD': '#D4A037', 'SILVER': '#A8B2BD',
}


def rgb(h):
    h = h.lstrip('#')
    return [int(h[i:i + 2], 16) for i in (0, 2, 4)]


class Vox(dict):
    """(x, y, z) -> colour name, in absolute voxel cells."""

    def box(self, xr, yr, zr, c):
        for x in range(xr[0], xr[1] + 1):
            for y in range(yr[0], yr[1] + 1):
                for z in range(zr[0], zr[1] + 1):
                    self[(x, y, z)] = c

    def clear(self, x, y, z):
        self.pop((x, y, z), None)


def head():
    v = Vox()
    # Face block and chin (the chin row z16 sits in the collar's neck hole).
    v.box((-3, 4), (-5, 4), (17, 23), 'SKIN')
    v.box((0, 3), (-2, 1), (16, 16), 'SKIN')
    # Hair: back, stepped crown, sides.
    v.box((-6, -2), (-6, 5), (17, 23), 'HAIR')
    v.box((-6, 4), (-6, 5), (24, 25), 'HAIR')
    v.box((-5, 3), (-5, 4), (26, 26), 'HAIR')
    v.box((-6, -5), (-6, 5), (24, 25), 'HAIR_DARK')       # darker back of the crown
    v.box((-2, 1), (-1, 0), (26, 26), 'HAIR_DARK')        # part line on the crown
    for y in (-6, 5):                                     # sideburns, with an ear
        v.box((-1, 3), (y, y), (19, 23), 'HAIR')
        v.box((0, 1), (y, y), (20, 21), 'SKIN')
    # Overhanging bangs (x = 5) with a centre-left part, and fringe tips.
    v.box((5, 5), (-5, 4), (23, 24), 'HAIR')
    v.clear(5, -1, 23)
    v.clear(5, -2, 23)
    v.box((4, 4), (-5, 4), (23, 23), 'HAIR')
    for y in (-5, -4, 3, 4):
        v[(5, y, 22)] = 'HAIR'
    v[(5, -5, 21)] = 'HAIR'
    v[(5, 4, 21)] = 'HAIR'
    v[(5, -1, 24)] = 'HAIR_DARK'
    # Eyebrows, eyes (2x3: iris, pupil on the inner column, white catchlight), blush, mouth.
    for outer, inner in ((-4, -3), (3, 2)):
        v[(4, outer, 22)] = 'HAIR_DARK'
        v[(4, inner, 22)] = 'HAIR_DARK'
        v.box((4, 4), (min(outer, inner), max(outer, inner)), (19, 21), 'EYE_IRIS')
        v.box((4, 4), (inner, inner), (19, 20), 'EYE_PUPIL')
        v[(4, outer, 21)] = 'EYE_SHINE'
        v[(4, outer + (-1 if outer < 0 else 1), 18)] = 'SKIN_BLUSH'
    v.box((4, 4), (-1, 0), (17, 17), 'MOUTH')
    return v


def torso():
    v = Vox()
    v.box((-3, 2), (-4, 3), (10, 15), 'TUNIC')              # chest and belly
    v.box((-3, 2), (-5, 4), (8, 9), 'TUNIC')                # flared skirt
    v.box((-3, 2), (-5, 4), (15, 16), 'TUNIC')              # shoulders
    v.box((-3, 2), (-5, 4), (8, 8), 'TUNIC_TRIM')           # hem
    v.box((-3, -3), (-4, 3), (9, 15), 'TUNIC_SHADE')        # back panel a shade darker
    v.box((-3, 2), (-5, 4), (16, 16), 'TUNIC_TRIM')         # collar ring
    v.box((0, 3), (-2, 1), (16, 16), 'EMPTY')               # neck hole for the chin
    v.box((2, 2), (-1, 0), (14, 15), 'TUNIC_TRIM')          # lavender V at the collar
    v.box((2, 2), (-1, 0), (9, 9), 'TUNIC_TRIM')            # front split of the skirt
    v.box((-3, 2), (-4, 3), (11, 11), 'LEATHER')            # belt
    v.box((3, 3), (-1, 0), (11, 11), 'SILVER')              # buckle
    for step in range(6):                                   # diagonal chest strap, front and back
        z, y = 16 - step, 3 - step
        v[(3, y, z)] = 'LEATHER'
        v[(-4, y, z)] = 'LEATHER'
    v[(3, 0, 13)] = 'SILVER'
    for k in [k for k, c in v.items() if c == 'EMPTY']:
        del v[k]
    return v


def arm(side):
    """side -1 = left (y -8..-6), +1 = right (y 5..7). Upper arm z14-16, forearm z10-13."""
    y0 = 5 if side > 0 else -8
    yr = (y0, y0 + 2)
    up, fo = Vox(), Vox()
    up.box((-1, 1), yr, (16, 16), 'TUNIC')                  # short sleeve
    up.box((-1, 1), yr, (15, 15), 'TUNIC_TRIM')             # sleeve cuff
    up.box((-1, 1), yr, (14, 14), 'SKIN')                   # bare upper arm
    fo.box((-1, 1), yr, (12, 13), 'LEATHER')                # bracer
    fo.box((-1, 1), yr, (10, 11), 'SKIN')                   # 3x3 hand (with the bracer's last row: 3x3x3)
    fo[(2, y0 + 1, 12)] = 'LEATHER'                          # bracer flare at the wrist
    inner = y0 if side > 0 else y0 + 2
    fo.clear(1, inner, 11)                                  # C-grip socket, open toward the body
    fo.clear(0, inner, 11)
    return up, fo


def leg(side):
    """side -1 = left (y -4..-1), +1 = right (y 0..3). Thigh z4-7, shin z0-3."""
    y0 = 0 if side > 0 else -4
    yr = (y0, y0 + 3)
    th, sh = Vox(), Vox()
    th.box((-2, 1), yr, (4, 7), 'TROUSERS')
    sh.box((-2, 1), yr, (1, 3), 'BOOTS')
    sh.box((-2, 1), yr, (3, 3), 'LEATHER')                  # turned-down boot cuff
    sh.box((-2, 2), yr, (0, 0), 'BOOT_SOLE')
    sh.box((2, 2), yr, (1, 1), 'BOOTS')                     # 1-voxel forward toe
    return th, sh


def scabbard(avoid):
    """3 wide, 12 long, 45 degrees across the back: hilt above the left shoulder, tip at the right hip."""
    v = Vox()
    top = np.array([-9.0, 22.5])                            # (y, z) of the pommel end
    d = np.array([1.0, -1.0]) / np.sqrt(2)                  # down and to the right
    n = np.array([1.0, 1.0]) / np.sqrt(2)
    for y in range(-11, 8):
        for z in range(4, 26):
            p = np.array([y + 0.5, z + 0.5]) - top
            s, w = p @ d, p @ n                              # along / across the blade
            if s < 0 or s > 17:
                continue
            if s < 1.2 and abs(w) < 1.0:
                c = 'GOLD'                                   # pommel
            elif s < 3.0 and abs(w) < 0.75:
                c = 'LEATHER'                                # grip
            elif s < 4.2 and abs(w) < 2.6:
                c = 'GOLD'                                   # crossguard
            elif s < 15.8 and abs(w) < 1.5:
                c = 'BOOTS'                                  # sheath
            elif abs(w) < 1.5:
                c = 'GOLD'                                   # chape
            else:
                continue
            for x in (-5, -4):
                if (x, y, z) not in avoid:
                    v[(x, y, z)] = c
    for (x, y, z), c in list(v.items()):                     # 4 deep at the hilt
        if c == 'GOLD' and x == -5 and (-6, y, z) not in avoid:
            v[(-6, y, z)] = 'GOLD'
    return v


def build():
    b = Builder('hero-test', 'Hero Test (model card)', 'hero', 'Hero_UE59_Package model card (comparison only)', 5.0)
    cidx = {k: b.color(k, rgb(h)) for k, h in HEX.items()}
    H, T = head(), torso()
    aul, afl = arm(-1)
    aur, afr = arm(1)
    tl, sl = leg(-1)
    tr, sr = leg(1)
    body = {}
    for p in (H, T, aul, afl, aur, afr, tl, sl, tr, sr):
        body.update(p)
    S = scabbard(body)

    # name, parent, voxels, absolute pivot (voxel units)
    parts = [
        ('Root', None, None, (0, 0, 0)),
        ('Torso', 'Root', T, (0, 0, 8)),
        ('Head', 'Torso', H, (0.5, 0, 16)),
        ('ArmL', 'Torso', aul, (0.5, -6.5, 16)),
        ('ForearmL', 'ArmL', afl, (0.5, -6.5, 13.5)),
        ('ArmR', 'Torso', aur, (0.5, 6.5, 16)),
        ('ForearmR', 'ArmR', afr, (0.5, 6.5, 13.5)),
        ('LegL', 'Root', tl, (0, -2, 8)),
        ('ShinL', 'LegL', sl, (0, -2, 4)),
        ('LegR', 'Root', tr, (0, 2, 8)),
        ('ShinR', 'LegR', sr, (0, 2, 4)),
        ('Scabbard', 'Torso', S, (-4.5, -1, 15)),
    ]
    piv = {}
    for name, parent, v, P in parts:
        P = np.array(P, dtype=float)
        if v is None:
            g, lo = np.zeros((1, 1, 1), np.uint8), np.zeros(3)
        else:
            k = np.array(list(v.keys()))
            lo, hi = k.min(0), k.max(0)
            g = np.zeros(hi - lo + 1, np.uint8)
            for (x, y, z), c in v.items():
                g[x - lo[0], y - lo[1], z - lo[2]] = cidx[c]
        b.part(name, parent, g, P - lo, P - (piv[parent] if parent else 0))
        piv[name] = P
    m = b.m
    m['animations'] = json.load(open(os.path.join(HERE, 'anims.json')))['hero']
    return m, len(body) + len(S)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'library')
    os.makedirs(out, exist_ok=True)
    m, n = build()
    path = os.path.join(out, 'hero-test.cmmodel.json')
    with open(path, 'w') as f:
        json.dump(m, f, separators=(',', ':'))
    print(f'hero-test {len(m["parts"])} parts, {n} voxels -> {path}')
