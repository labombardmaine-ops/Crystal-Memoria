"""Builds the rounded, skinned voxel hero as a glTF binary (.glb) for import into Unreal.

The model is made of small voxels (3 cm) carved from rounded shapes, so it reads round while
keeping the voxel look. Every vertex is skinned to the hero's bones, with soft blending across
the knees, elbows, hips, shoulders and neck so joints bend smoothly instead of hinging.

Bones are named after the hero's current body parts (Torso, Head, ArmL, ForearmL, LegL, ShinL,
...) and sit at the same pivots, with no rotation in the reference pose. That way the game can
copy each part's animated transform straight onto the matching bone.

Usage: python Tools/gen_hero_skel.py <out.glb>
Coordinates are authored in Unreal space (cm, X forward, Y right, Z up) and converted to glTF.
"""
import json
import math
import struct
import sys

import numpy as np

V = 3.0  # voxel size in cm

C = {
    # v0.8 hero redesign: sampled from the turnaround sheet and the 3/4 concept.
    'Skin': (241, 206, 166), 'SkinShade': (226, 178, 140), 'SkinDeep': (204, 150, 112),
    'Blush': (238, 168, 142), 'Mouth': (214, 132, 100),
    'EyeWhite': (238, 238, 234), 'Iris': (112, 64, 160), 'IrisLight': (150, 104, 196), 'Pupil': (24, 18, 30),
    'Lash': (52, 26, 18), 'Brow': (78, 36, 22),
    'Hair': (137, 76, 49), 'HairLight': (164, 98, 56), 'HairDark': (109, 59, 39), 'HairDeep': (78, 38, 22),
    'Pink': (224, 64, 135), 'PinkLight': (238, 104, 166), 'PinkShade': (186, 44, 104), 'PinkDeep': (146, 30, 76),
    'Trim': (180, 122, 196), 'Under': (96, 44, 132), 'UnderDark': (64, 26, 92),
    'Pants': (80, 38, 116), 'PantsDark': (56, 24, 84), 'PantsLight': (104, 54, 146),
    'Belt': (92, 50, 27), 'BeltDark': (66, 34, 18), 'Strap': (113, 65, 34), 'StrapDark': (84, 46, 24),
    'Silver': (184, 188, 194), 'SilverDark': (122, 126, 134),
    'BootCuff': (172, 116, 65), 'Boot': (130, 76, 38), 'BootDark': (100, 58, 28), 'Sole': (74, 44, 26),
    'Bracer': (134, 78, 42), 'BracerDark': (94, 54, 28), 'BracerLight': (166, 104, 60),
    'Gold': (214, 160, 55),
    # Leather Armor (look 1): a boiled-leather vest, laced up the front, with shoulder guards.
    'Vest': (120, 72, 40), 'VestDark': (86, 50, 26), 'VestLight': (150, 96, 56),
}

# Bones: name, parent, joint position in the BodyRoot space (cm). Same pivots as the part rig
# (BodyVoxelSize 6: hips at 14 voxels, shoulders 11.5 above the torso pivot, and so on).
BONES = [
    ('Root', None, (0, 0, 0)),
    ('Torso', 'Root', (0, 0, 84)),
    ('Head', 'Torso', (0, 0, 156)),
    ('ArmL', 'Torso', (0, -36, 153)),
    ('ForearmL', 'ArmL', (0, -36, 117)),
    ('ArmR', 'Torso', (0, 36, 153)),
    ('ForearmR', 'ArmR', (0, 36, 117)),
    ('LegL', 'Root', (0, -12.6, 84)),
    ('ShinL', 'LegL', (0, -12.6, 42)),
    ('LegR', 'Root', (0, 12.6, 84)),
    ('ShinR', 'LegR', (0, 12.6, 42)),
    # Spring bones: the hair tufts and the tunic hem sway and settle after each move.
    ('Hair', 'Head', (0, 0, 196)),
    ('Hem', 'Torso', (0, 0, 100)),
]
BI = {b[0]: i for i, b in enumerate(BONES)}
BPOS = {b[0]: np.array(b[2], float) for b in BONES}

# Soft joints: the two bones that meet, where, how far the blend reaches (cm), and how distance
# is measured: 'z' by height alone (the limbs sit out from their pivots, so a ring blends across
# the whole limb), 'p' from the point.
JOINTS = [
    ('LegL', 'ShinL', BPOS['ShinL'], 8, 'z'), ('LegR', 'ShinR', BPOS['ShinR'], 8, 'z'),
    ('ArmL', 'ForearmL', BPOS['ForearmL'] + (0, 0, 1), 7, 'z'), ('ArmR', 'ForearmR', BPOS['ForearmR'] + (0, 0, 1), 7, 'z'),
    ('Torso', 'LegL', BPOS['LegL'] + (0, 0, 4), 9, 'z'), ('Torso', 'LegR', BPOS['LegR'] + (0, 0, 4), 9, 'z'),
    ('Torso', 'ArmL', np.array((0, -34, 158.0)), 12, 'p'), ('Torso', 'ArmR', np.array((0, 34, 158.0)), 12, 'p'),
    ('Torso', 'Head', np.array((0, 0, 164.0)), 9, 'p'),
]


def capsule(p, a, b, r):
    a, b = np.array(a, float), np.array(b, float)
    ab = b - a
    t = np.clip(np.dot(p - a, ab) / np.dot(ab, ab), 0, 1)
    return np.linalg.norm(p - (a + t * ab)) <= r


def ellipsoid(p, c, rad, e=2.0):
    d = np.abs((p - np.array(c, float)) / np.array(rad, float))
    return (d ** e).sum() <= 1.0


def spike(p, a, b, r0, r1):
    """A tapered capsule from a (radius r0) to b (radius r1). Returns t along it (0..1) or None."""
    a, b = np.array(a, float), np.array(b, float)
    ab = b - a
    t = float(np.clip(np.dot(p - a, ab) / np.dot(ab, ab), 0, 1))
    return t if np.linalg.norm(p - (a + t * ab)) <= r0 + (r1 - r0) * t else None


def mirror(pts):
    out = []
    for a, b, r0, r1 in pts:
        out.append((a, b, r0, r1))
        if a[1] != 0 or b[1] != 0:
            out.append(((a[0], -a[1], a[2]), (b[0], -b[1], b[2]), r0, r1))
    return out


def rbox(p, c, h, e=4.0):
    """Inside a rounded box (superellipsoid) centred at c with half sizes h."""
    d = np.abs((p - np.array(c, float)) / np.array(h, float))
    return (d ** e).sum() <= 1.0


# --- Hair -------------------------------------------------------------------------------------
# The fringe: where its strands end (z, cm) across the forehead, from the hero's left (-Y) to
# his right (+Y), one value per 3 cm column. The part sits a little right of centre (+Y); the
# locks sweep away from it, so the tips step down towards the temples with a few longer strands.
FRINGE_Z = {-36: 182, -33: 188, -30: 196, -27: 203, -24: 210, -21: 206, -18: 211, -15: 214, -12: 209,
            -9: 213, -6: 218, -3: 214, 0: 210, 3: 214, 6: 219, 9: 215, 12: 211, 15: 216, 18: 213,
            21: 207, 24: 210, 27: 204, 30: 196, 33: 186, 36: 180}
PART_Y = 9.0


def fringe_bottom(y):
    k = int(round(y / 3.0)) * 3
    return FRINGE_Z.get(max(-36, min(36, k)), 176)


def vhash(a, b, c, seed=0):
    h = (int(a) * 73856093) ^ (int(b) * 19349663) ^ (int(c) * 83492791) ^ (seed * 2654435761)
    h &= 0xffffffff
    h ^= h >> 13
    h = (h * 1274126177) & 0xffffffff
    return (h & 0xffff) / 65535.0


def hair_colour(p, face):
    """Hair in chunky locks: on the front the locks sweep away from the part in diagonal bands
    (light, mid, dark); elsewhere a mottled mid brown, darker at the nape and under the locks,
    lighter on the crown."""
    x, y, z = p
    if face == 'front':
        if abs(y - PART_Y) < 1.6 and z > 228:
            return 'HairDeep'
        dy = abs(y - PART_Y)
        f = (dy - (248 - z) * 0.5) / 14.0
        t = f - math.floor(f)
        if z < fringe_bottom(y) + 3:
            return 'HairDark'
        return 'HairLight' if t < 0.26 else 'Hair' if t < 0.8 else 'HairDark'
    # Locks fan out round the head from the crown and curl down; each is light along its top
    # edge, mid in the middle and dark where it tucks under the next.
    ang = math.atan2(y, x)
    f = (ang * 38.0 / 15.0) + (250 - z) * 0.03
    t = f - math.floor(f)
    if z < 184 and x < -14:
        return 'HairDeep' if t > 0.7 else 'HairDark'
    if z > 238:
        return 'HairLight' if t < 0.35 else 'Hair'
    return 'HairLight' if t < 0.16 else 'Hair' if t < 0.78 else 'HairDark'


def side_hair(x, z):
    """Hair on the sides of the head: behind the ear down to the nape line, above a line that
    sweeps down from the temple towards the ear, and a sideburn in front of the ear."""
    if x < -9:
        return z > 176
    if 5 < x < 13 and z > 172:
        return True
    if x <= 24:
        return z > 205 - max(0.0, 24 - x) * 1.0
    return False


HEAD_C = np.array([1.0, 0.0, 203.0])


def head(p):
    """Head and hair. Returns (colour, weights) or None."""
    x, y, z = p
    ay = abs(y)
    if z < 158 or z > 252:
        return None
    # Skull: a rounded box, the face a flat plane at the front, the jaw narrowing to the chin.
    jaw = max(0.0, 186 - z)
    hy = 33 - jaw * 0.95
    hx = 30 - jaw * 0.35
    skull = z >= 167 and rbox(p, (HEAD_C[0] - jaw * 0.3, 0, 204), (hx, hy, 37), 4.5)
    # A full jaw and chin under the face, so the lower face reads from the high game camera.
    skull = skull or (z >= 167 and rbox(p, (11, 0, 178), (18, 24, 11.5), 3.0))
    # Hair: a rounded shell over the skull, fuller at the back and the crown, with the fringe
    # overhanging the brow.
    shell = rbox(p, (-1, 0, 209), (42, 39.5, 40), 3.6) and z >= 168
    # Two lobes on top with a little dip between them (front and back views).
    if z > 244 and abs(y - 2) < 4:
        shell = False
    if shell and not skull:
        # Where the hair grows: everywhere above the brow, down the back to the nape, over the
        # sides to just below the ear tops, with sideburns in front of the ears.
        nape = 174 + min(10.0, (ay / 33.0) ** 2 * 9)       # rounded bottom edge at the back
        side_ok = ay > 26 and side_hair(x, z)
        back_ok = x < -6 and z > nape
        top_ok = z > 211
        front_ok = x > 18 and z > fringe_bottom(y) and z > 172 and (ay <= 26 or x > 24)
        if x > 31 and z < fringe_bottom(y) + 4:
            front_ok = False
        # The fringe overhangs the face a little: thicker at the top, thin at the tips.
        if x > 40 - max(0.0, (226 - z) * 0.3):
            front_ok = False
        if top_ok or back_ok or side_ok or front_ok:
            face = 'front' if (x > 22 or (x > 2 and z > 222)) else 'other'
            col = hair_colour(p, face)
            # The lower locks (fringe tips, nape, sideburns) sway with the hair spring.
            w = 0.0
            if face == 'front' and z < 205:
                w = min(0.6, (205 - z) / 20)
            elif x < -10 and z < 190:
                w = min(0.5, (190 - z) / 24)
            return col, ({'Head': 1 - w, 'Hair': w} if w > 0 else 'Head')
        return None
    if skull:
        col = 'Skin'
        # Under the hair the skull is hair-coloured (it shows through gaps in the locks).
        if z > 211 or (x < -6 and z > 178) or (ay > 26 and side_hair(x, z)):
            return hair_colour(p, 'other'), 'Head'
        if x > 18 and z > fringe_bottom(y) and (ay <= 26 or x > 24):
            return hair_colour(p, 'front'), 'Head'
        if x > 22:
            # Face (on the front plane).
            eye = eye_colour(y, z)
            if eye:
                return eye, 'Head'
            if 8 <= ay <= 25:
                bz = 201 + (ay - 8) * 0.2   # brows angle down towards the nose
                if bz <= z <= bz + 5:
                    return 'Brow', 'Head'
            if ay <= 6 and 176 <= z <= 178.9:
                return 'Mouth', 'Head'
            if 17 <= ay <= 26 and 180 <= z <= 183.9:
                return 'Blush', 'Head'
            if ay > 27 or z < 172:
                col = 'SkinShade'
        elif x < 0 and z < 180:
            col = 'SkinShade'
        return col, 'Head'
    # Ears stand out at the sides, behind the sideburns.
    if rbox(p, (-3, math.copysign(36.5, y) if y else 36.5, 196), (5, 5, 11), 3) and ay > 30:
        return ('SkinShade' if ay < 37 or z < 189 else 'Skin'), 'Head'
    # Neck.
    if capsule(p, (0, 0, 156), (0, 0, 170), 9.5):
        return ('SkinShade' if x < 4 else 'Skin'), ('Head' if z > 162 else 'Torso')
    return None


def eye_colour(y, z):
    """Big eyes, 5 x 5 voxels (3 cm): a dark lash line on top, a dark pupil with a white glint,
    the purple iris in the lower half, lighter at the bottom; white down the outer side."""
    ay = abs(y)
    if not (9 <= ay < 24 and 184 <= z < 199):
        return None
    u = int((ay - 9) // 3)         # 0 inner .. 4 outer
    v = int((z - 184) // 3)        # 0 bottom .. 4 top
    if v == 4:
        return 'Lash'
    if u == 4:
        return 'EyeWhite'
    if v == 3:
        return 'EyeWhite' if u == 1 else 'Pupil'
    if v == 2:
        return 'Pupil' if u >= 1 else 'Iris'
    if v == 1:
        return 'Iris'
    return 'IrisLight' if 1 <= u <= 3 else 'Iris'


# --- Body -------------------------------------------------------------------------------------
def leg_y(z, side):
    """The legs stand a little apart and splay out towards the boots."""
    return side * (21.0 + max(0.0, 84 - z) * 0.14)


def body(p, look):
    x, y, z = p
    ay = abs(y)
    sy = -1 if y < 0 else 1
    side = 'L' if y < 0 else 'R'

    # Bandolier: from the right shoulder (+Y) across the chest to the left hip, and round the
    # back the same way; a silver buckle on the chest.
    for xs in (1, -1):
        a = (xs * 25.5, 22, 162)
        b = (xs * 28.5, -25, 107)
        if capsule(p, a, b, 3.2) and xs * x > 21:
            if xs > 0 and abs(y + 1) < 3.2 and abs(z - 133) < 3.2 and x > 26:
                return ('SilverDark' if abs(y + 1) < 1 and abs(z - 133) < 1 else 'Silver'), 'Torso'
            return ('StrapDark' if (z % 6) < 1 else 'Strap'), 'Torso'

    if look == 1:
        # Leather Armor: a second strap crosses the first, from the left shoulder to the right hip.
        for xs in (1, -1):
            if capsule(p, (xs * 25.5, -22, 162), (xs * 28.5, 25, 107), 3.2) and xs * x > 21:
                return ('StrapDark' if (z % 6) < 1 else 'Strap'), 'Torso'

    # Belt with a square silver buckle (a frame round a hole).
    if 100 <= z < 111.5 and rbox(p, (0, 0, 106), (28, 33.5, 30), 3):
        if x > 22 and ay <= 8.5:
            hole = ay <= 4 and 103 <= z < 108.5
            return ('Belt' if hole else 'Silver'), 'Torso'
        return ('BeltDark' if z < 102 or z >= 110 else 'Belt'), 'Torso'

    # Tunic body.
    # (the upper chest slopes back under the chin so the neck and jaw stay clear from above)
    if 110 <= z < 167 and rbox(p, (0, 0, 136), (25, 31.5, 31), 3.2) and not (z > 152 and x > 25 - (z - 152) * 1.4 and ay < 20 - max(0.0, 160 - z) * 0.5):
        col = 'Pink'
        if x < -14:
            col = 'PinkShade'
        if ay > 26:
            col = 'PinkShade' if x < 10 else 'PinkDeep' if 24 > x > 12 else col
        # Purple front-panel seams running from the shoulders to the belt.
        if x > 12 and 25 <= ay <= 28 and z < 162:
            col = 'Under'
        # Lighter pink panels high on the chest.
        if x > 18 and 7 <= ay <= 24 and 136 <= z <= 160:
            col = 'PinkLight'
        # V neck showing the purple shirt, with a dark collar round the neck.
        if x > 16 and ay < (z - 141) * 0.55 and z > 141:
            col = 'Under' if ay < (z - 141) * 0.55 - 2 else 'UnderDark'
        rn = math.hypot(x * 1.1, y)
        if z > 161 and rn < 13.5:
            return None            # the neck shows through an open collar
        if z > 158 and rn < 16.5:
            col = 'Under'
        if look == 1:
            # Leather Armor: a vest over the tunic, open at the front, laced at the sides.
            vest = 110 <= z <= 160 and not (x > 16 and ay < (z - 141) * 0.55 + 2)
            if vest:
                col = 'VestDark' if (z < 113 or z > 157 or (ay > 27 and int(z) % 6 < 2)) else ('VestLight' if x > 18 and z > 140 else 'Vest')
                if x > 18 and ay < 1.6 and z < 141:
                    col = 'VestDark'      # the laced seam down the front
                if x > 18 and 1.6 <= ay < 4.6 and z < 140 and int(z) % 6 < 2:
                    col = 'Belt'          # laces
                if x > 18 and 15 <= ay < 18 and int(z) % 9 < 3:
                    col = 'Silver'
        return col, 'Torso'

    # Skirt: flares out below the belt, a purple slit at the front with lavender edges, a
    # lavender hem; the lower part sways with the hem spring.
    if 75 <= z < 100:
        d = 100 - z
        if rbox(p, (0, 0, 100), (27.5 + d * 0.24, 33.5 + d * 0.22, 60), 3):
            col = 'Pink' if x > -14 else 'PinkShade'
            ang = math.degrees(math.atan2(y, x))
            if int((ang + 180) // 24) % 3 == 0 and z < 96:
                col = 'PinkShade' if col == 'Pink' else 'PinkDeep'
            if x > 18 and ay < 3:
                col = 'UnderDark'
            elif x > 18 and ay < 5.5:
                col = 'Trim'
            if z < 79.5:
                col = 'Trim'
            w = min(1.0, d / 22)
            return col, {'Torso': 1 - w, 'Hem': w}

    sx = sy * 40.5
    if look == 1 and z >= 150 and rbox(p, (0, sx, 158), (15, 13.5, 9.5), 2.6):
        # Leather Armor: stitched shoulder guards over the sleeves, studded along the edge.
        col = 'Vest' if z > 153 else 'VestDark'
        if z > 162:
            col = 'VestLight'
        if 153 <= z < 156 and int((x + y + 90) // 4.5) % 3 == 0:
            col = 'Silver'
        return col, 'Arm' + side
    # Sleeves: short, puffed, pink with a lavender cuff.
    if rbox(p, (0, sx, 153), (12, 10.5, 14), 2.6) and z >= 138:
        col = 'Trim' if z < 142 else ('PinkShade' if x < -6 else 'Pink')
        return col, 'Arm' + side
    # Upper arm.
    if capsule(p, (0, sx, 140), (0, sx, 121), 7.6):
        return ('SkinShade' if x < -3 else 'Skin'), 'Arm' + side
    # Bracer: chunky leather cuff, a dark band at the top and a strap round the middle.
    if 101 <= z < 121 and rbox(p, (1, sx, 111), (10.5, 9.5, 11), 3):
        col = 'BracerDark' if z >= 117.5 or 107 <= z < 109.5 else ('BracerLight' if x > 6 and z > 112 else 'Bracer')
        return col, 'Forearm' + side
    # Hand: a closed fist with a grip hole on the inside.
    if rbox(p, (2, sx, 91), (8.2, 7.2, 10.5), 3) and z >= 80:
        if sy * (y - sx) < -2.5 and -3 < x < 6 and 84 < z < 97:
            return None
        return ('SkinShade' if x < -2 or z < 83 else 'Skin'), 'Forearm' + side

    # Trousers: full and puffy, with a fold above the knee.
    ly = leg_y(z, sy)
    if 46 <= z < 92:
        r = 15.0 + (1.5 if z > 70 else 0.0) + (1.0 if 52 < z < 62 else 0.0)
        if rbox(p, (0, ly, z), (r + 2, r, 1), 2.2):
            col = 'Pants' if x > -5 else 'PantsDark'
            if 60 <= z < 63:
                col = 'PantsDark'
            if x > 8 and z > 70:
                col = 'PantsLight'
            return col, 'Leg' + side if z > 45 else 'Shin' + side
    # Boots: a folded-over cuff, the shaft and a chunky foot with a dark sole.
    by = leg_y(min(z, 40), sy)
    if 37 <= z < 51 and rbox(p, (0, by, 44), (18, 18, 7.5), 3):
        return ('BootDark' if z < 39 else 'BootCuff'), 'Shin' + side
    if 10 <= z < 37 and rbox(p, (0, by, 24), (15, 15.5, 14), 3):
        return ('BootDark' if x < -6 else 'Boot'), 'Shin' + side
    if 0 <= z < 13 and rbox(p, (6, by, 7), (21.5, 19, 7), 3):
        col = 'Sole' if z < 2.5 else ('BootDark' if x < -8 else 'Boot')
        if 6 <= z < 9 and x > 14:
            col = 'BootDark'
        return col, 'Shin' + side
    return None


def classify(p, look=0):
    """Returns (colour, bone or weights) for a voxel centre, or None when it is empty."""
    r = head(p)
    if r:
        return r
    return body(p, look)


def build(look=0):
    lo = np.array([-48, -60, 0])
    hi = np.array([48, 60, 254])
    n = ((hi - lo) / V).astype(int) + 1
    grid = {}
    for i in range(n[0]):
        for j in range(n[1]):
            for k in range(n[2]):
                p = lo + (np.array([i, j, k]) + 0.5) * V
                r = classify(p, look)
                if r:
                    grid[(i, j, k)] = r
    print(f'{len(grid)} voxels')

    dirs = [((1, 0, 0), [(1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1)]),
            ((-1, 0, 0), [(0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)]),
            ((0, 1, 0), [(0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0)]),
            ((0, -1, 0), [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)]),
            ((0, 0, 1), [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]),
            ((0, 0, -1), [(0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)])]
    pos, nrm, col, jnt, wgt, idx, uvs = [], [], [], [], [], [], []
    for (i, j, k), (cname, bone) in grid.items():
        for d, quad in dirs:
            if (i + d[0], j + d[1], k + d[2]) in grid:
                continue
            base = len(pos)
            uvs += [(0, 0), (1, 0), (1, 1), (0, 1)]
            for q in quad:
                p = lo + (np.array([i, j, k]) + np.array(q)) * V
                pos.append(p)
                nrm.append(d)
                col.append(C[cname])
                jw = weights(p, bone)
                jnt.append([a for a, _ in jw])
                wgt.append([b for _, b in jw])
            # Same winding rule as CMVoxelMesher: Unreal's front face for (A,B,C) is (B-C)x(A-C).
            p0, p1, p3 = pos[base], pos[base + 1], pos[base + 3]
            if np.dot(np.cross(p1 - p0, p3 - p0), d) > 0:
                idx += [base, base + 2, base + 1, base, base + 3, base + 2]
            else:
                idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return (np.array(pos), np.array(nrm, float), np.array(col), np.array(jnt), np.array(wgt), np.array(idx),
            np.array(uvs, float))


def weights(p, bone):
    if isinstance(bone, dict):
        tot = sum(bone.values())
        items = sorted(((k, v / tot) for k, v in bone.items()), key=lambda kv: -kv[1])[:4]
        out = [(BI[k], v) for k, v in items]
        while len(out) < 4:
            out.append((0, 0.0))
        return out
    w = {bone: 1.0}
    for a, b, J, R, mode in JOINTS:
        if bone not in (a, b):
            continue
        other = b if bone == a else a
        d = abs(p[2] - J[2]) if mode == 'z' else np.linalg.norm(p - J)
        if d < R:
            s = 0.5 * (1 - d / R) ** 1.5
            w[other] = w.get(other, 0) + s
            w[bone] -= s
    items = sorted(w.items(), key=lambda kv: -kv[1])[:4]
    tot = sum(max(v, 0) for _, v in items)
    out = [(BI[k], max(v, 0) / tot) for k, v in items]
    while len(out) < 4:
        out.append((0, 0.0))
    return out


def ue_to_gltf(v):
    # Unreal (X fwd, Y right, Z up, cm) -> glTF (Y up, m). Unreal's glTF import maps glTF
    # (x, y, z) to Unreal (x, z, y), so swapping Y and Z lands every vertex where it was authored.
    v = np.asarray(v, float)
    return np.stack([v[..., 0], v[..., 2], v[..., 1]], axis=-1) / 100.0


def write_glb(path, pos, nrm, col, jnt, wgt, idx, uvs, bones=None, name='SK_Hero'):
    bones = bones or BONES
    P = ue_to_gltf(pos).astype(np.float32)
    N = (ue_to_gltf(nrm) * 100.0).astype(np.float32)
    # The winding is already Unreal's; the importer's axis swap and the glTF handedness cancel out.
    I = idx.astype(np.uint32)
    # glTF vertex colours are linear; the palette is sRGB.
    lin = np.where(col / 255.0 <= 0.04045, col / 255.0 / 12.92, ((col / 255.0 + 0.055) / 1.055) ** 2.4)
    COL = np.concatenate([np.round(lin * 255), np.full((len(col), 1), 255)], axis=1).astype(np.uint8)
    J = jnt.astype(np.uint8)
    W = wgt.astype(np.float32)

    nodes = []
    bpos = dict((b[0], b[2]) for b in bones)
    for bname, parent, p in bones:
        local = np.array(p, float) - (np.array(bpos[parent]) if parent else 0)
        nodes.append({'name': bname, 'translation': [float(x) for x in ue_to_gltf(local)]})
    for i, (bname, parent, _) in enumerate(bones):
        kids = [k for k, b in enumerate(bones) if b[1] == bname]
        if kids:
            nodes[i]['children'] = kids
    ibm = []
    for _, _, p in bones:
        g = ue_to_gltf(p)
        m = np.eye(4)
        m[:3, 3] = -g
        ibm.append(m.T.reshape(-1))  # column-major
    IBM = np.array(ibm, np.float32)

    blobs, views, accs = [], [], []

    def add(arr, comp, typ, target=None, minmax=False, normalized=False):
        off = sum(len(b) for b in blobs)
        data = arr.tobytes()
        pad = (-len(data)) % 4
        blobs.append(data + b'\0' * pad)
        v = {'buffer': 0, 'byteOffset': off, 'byteLength': len(data)}
        if target:
            v['target'] = target
        views.append(v)
        a = {'bufferView': len(views) - 1, 'componentType': comp, 'count': int(arr.shape[0]), 'type': typ}
        if normalized:
            a['normalized'] = True
        if minmax:
            a['min'] = [float(x) for x in arr.min(axis=0)]
            a['max'] = [float(x) for x in arr.max(axis=0)]
        accs.append(a)
        return len(accs) - 1

    aP = add(P, 5126, 'VEC3', 34962, True)
    aN = add(N, 5126, 'VEC3', 34962)
    aC = add(COL, 5121, 'VEC4', 34962, normalized=True)
    aJ = add(J, 5121, 'VEC4', 34962)
    aW = add(W, 5126, 'VEC4', 34962)
    aT = add(uvs.astype(np.float32), 5126, 'VEC2', 34962)
    aI = add(I, 5125, 'SCALAR', 34963)
    aB = add(IBM, 5126, 'MAT4')

    mesh_node = len(nodes)
    nodes.append({'name': 'HeroBody', 'mesh': 0, 'skin': 0})
    gltf = {
        'asset': {'version': '2.0', 'generator': 'Crystal Memoria gen_hero_skel.py'},
        'scene': 0,
        'scenes': [{'nodes': [0, mesh_node]}],
        'nodes': nodes,
        'meshes': [{'name': name, 'primitives': [{
            'attributes': {'POSITION': aP, 'NORMAL': aN, 'COLOR_0': aC, 'JOINTS_0': aJ, 'WEIGHTS_0': aW, 'TEXCOORD_0': aT},
            'indices': aI, 'material': 0}]}],
        'materials': [{'name': 'M_HeroVoxel', 'pbrMetallicRoughness': {'metallicFactor': 0.0, 'roughnessFactor': 0.9}}],
        'skins': [{'name': name + 'Skeleton', 'joints': list(range(len(bones))), 'skeleton': 0, 'inverseBindMatrices': aB}],
        'accessors': accs,
        'bufferViews': views,
        'buffers': [{'byteLength': sum(len(b) for b in blobs)}],
    }
    js = json.dumps(gltf, separators=(',', ':')).encode()
    js += b' ' * ((-len(js)) % 4)
    bin_ = b''.join(blobs)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_)))
        f.write(struct.pack('<II', len(js), 0x4E4F534A) + js)
        f.write(struct.pack('<II', len(bin_), 0x004E4942) + bin_)
    print(f'wrote {path}: {len(P)} vertices, {len(I) // 3} triangles, {len(bones)} bones')


if __name__ == '__main__':
    # gen_hero_skel.py [out.glb] [look]: look 0 is the tunic, 1 the Leather Armor variant.
    out = sys.argv[1] if len(sys.argv) > 1 else 'SK_Hero.glb'
    look = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    write_glb(out, *build(look), name='SK_Hero' if look == 0 else 'SK_Hero_Leather')
