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
    'Skin': (240, 196, 156), 'SkinShade': (214, 162, 124), 'Blush': (236, 150, 140),
    'Leather': (128, 84, 50), 'LeatherDark': (92, 58, 34), 'Steel': (196, 204, 214),
    'SteelShade': (140, 148, 162), 'Eye': (30, 34, 48), 'EyeWhite': (250, 250, 250),
    'HeroPink': (222, 66, 138), 'HeroPinkShade': (176, 46, 108), 'HeroTrim': (182, 146, 222),
    'HeroPants': (96, 64, 150), 'HeroPantsDark': (70, 46, 116), 'HeroHair': (140, 84, 48),
    'HeroHairDark': (98, 58, 34), 'HeroHairLight': (172, 108, 62), 'Mantle': (150, 52, 120), 'MantleShade': (118, 38, 96), 'HeroEye': (120, 64, 170), 'HeroBoot': (126, 82, 46),
    'HeroBootLight': (160, 108, 64), 'Gold': (250, 200, 60), 'Heart': (236, 60, 80),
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

# Soft joints: the two bones that meet, where, and how far the blend reaches (cm).
JOINTS = [
    ('LegL', 'ShinL', BPOS['ShinL'], 9), ('LegR', 'ShinR', BPOS['ShinR'], 9),
    ('ArmL', 'ForearmL', BPOS['ForearmL'], 8), ('ArmR', 'ForearmR', BPOS['ForearmR'], 8),
    ('Torso', 'LegL', BPOS['LegL'] + (0, 0, 2), 10), ('Torso', 'LegR', BPOS['LegR'] + (0, 0, 2), 10),
    ('Torso', 'ArmL', BPOS['ArmL'] + (0, 5, -3), 10), ('Torso', 'ArmR', BPOS['ArmR'] + (0, -5, -3), 10),
    ('Torso', 'Head', BPOS['Head'] + (0, 0, 2), 7),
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


# Hair clumps that stand out from the head: crown spikes, back and nape flicks, side tufts over
# the ears, a fringe of separate locks and a cowlick on top.
# Layered hair clumps that stand out from the head, after the reference: a stepped back with two
# rows of locks, fuller sides, side locks reaching the jaw and chunky bangs sweeping across.
HAIR_SPIKES = mirror(
    [((-24, y, 214), (-38, y * 1.15, 196), 8, 3) for y in (0, 12)] +
    [((-28, y, 196), (-38, y * 1.2, 176), 8, 3) for y in (6, 18)] +
    [((-26, y, 180), (-33, y * 1.1, 164), 7, 3) for y in (0, 12)] +
    [((-8, 26, 214), (-8, 38, 200), 8, 3), ((4, 30, 208), (6, 40, 192), 7, 3),
     ((14, 30, 196), (17, 34, 166), 6, 3), ((-4, 33, 196), (-6, 38, 172), 6, 3),
     ((-4, 14, 226), (-12, 22, 218), 9, 4)])
FRINGE = [((24, y, 214), (37, y + 9, 196), 6, 2.5) for y in (-24, -14, -4, 6)] + [((26, 14, 212), (36, 26, 200), 5, 2)]


def details(p):
    """Protruding hair and clothing, checked before the base shapes. (colour, bone or weights)."""
    x, y, z = p
    sy = -1 if y < 0 else 1
    ay = abs(y)
    side = 'L' if y < 0 else 'R'
    for a, b, r0, r1 in HAIR_SPIKES:
        t = spike(p, a, b, r0, r1)
        if t is not None:
            col = 'HeroHairDark' if (t > 0.75 or (a[0] < -10 and z < 186)) else ('HeroHairLight' if z > 216 else 'HeroHair')
            return col, {'Head': 1 - t, 'Hair': t}
    for a, b, r0, r1 in FRINGE:
        t = spike(p, a, b, r0, r1)
        if t is not None:
            return ('HeroHairLight' if t < 0.25 else 'HeroHair' if t < 0.75 else 'HeroHairDark'), {'Head': 1 - 0.7 * t, 'Hair': 0.7 * t}
    # Face: a little nose and ears that stand out.
    if ellipsoid(p, (34, 0, 180), (3.5, 3, 3.5)):
        return 'SkinShade', 'Head'
    if ellipsoid(p, (2, sy * 34, 183), (5, 6, 7)):
        return ('SkinShade' if ay > 37 else 'Skin'), 'Head'
    # Purple mantle round the neck and shoulders, with gold studs at the collarbones.
    rn = math.hypot(x * 1.15, y)
    if 136 <= z <= 158 and rn >= 9 and ellipsoid(p, (0, 0, 144), (23, 34, 14), 2.2) and not (x > 12 and ay < 6 and z > 146):
        if 145 <= z <= 149 and x > 14 and abs(ay - 13) < 3:
            return 'Gold', 'Torso'
        return ('MantleShade' if z < 145 or x < -10 else 'Mantle'), 'Torso'
    # Bandolier strap from the left shoulder to the right hip, raised off the chest.
    if capsule(p, (20, -22, 150), (21, 21, 101), 3.3) and x > 14:
        return ('Steel' if abs(z - 126) < 3 and abs(y) < 4 and x > 20 else 'Leather'), 'Torso'
    # Belt standing proud of the tunic, a gold buckle and a pouch on the right hip.
    if 99 <= z <= 106 and ellipsoid(p, (0, 0, 119), (21.5, 29.5, 38), 2.4):
        if x > 18 and ay <= 6:
            return ('SteelShade' if ay <= 2 and 101 <= z <= 104 else 'Steel'), 'Torso'
        return 'Leather', 'Torso'
    if 8 <= x <= 24 and -27 <= y <= -14 and 88 <= z <= 101:
        if x > 21 and abs(y + 20) < 2 and 95 <= z <= 97:
            return 'Gold', 'Torso'
        return ('Leather' if z < 99 else 'LeatherDark'), {'Torso': 0.5, 'Hem': 0.5}
    # Tunic skirt: flares out below the belt in tabs, with folds and a trim line at the hem.
    if 80 <= z < 99:
        d = 98 - z
        if ellipsoid(p, (0, 0, 98), (21 + d * 0.45, 29 + d * 0.45, 40), 2.4):
            ang = math.atan2(y, x)
            tab = int((ang + math.pi) / (2 * math.pi) * 14) % 2
            if z < 84 and tab == 1:
                return None
            col = 'HeroPinkShade' if (int((ang + math.pi) / (2 * math.pi) * 28) % 3 == 0 or x < -12) else 'HeroPink'
            if z < 86 + (0 if tab == 0 else 2) or (x > 15 and ay < 5):
                col = 'HeroTrim'
            w = min(1.0, d / 14)
            return col, {'Torso': 1 - w, 'Hem': w}
    # Sleeve cuffs and bracer cuffs that flare out.
    sx = sy * 36
    rs = math.hypot(x, y - sx)
    if 127 <= z <= 133 and rs <= 10.5:
        return 'HeroTrim', 'Arm' + side
    if 106 <= z <= 110 and rs <= 9.8:
        return 'LeatherDark', 'Forearm' + side
    # Boot cuffs folded over, and thick soles.
    lx = sy * 12.6
    rl = math.hypot(x, y - lx)
    if 26 <= z <= 34 and rl <= 14:
        return ('HeroBootLight' if z > 27 else 'HeroBoot'), 'Shin' + side
    if 0 <= z < 3 and ellipsoid(p, (6, lx, 3), (19, 12, 4)):
        return 'LeatherDark', 'Shin' + side
    return None


def classify(p):
    """Returns (colour, bone) for a voxel centre, or None when it is empty."""
    x, y, z = p
    side = 'L' if y < 0 else 'R'
    sy = -1 if y < 0 else 1
    ay = abs(y)
    if 80 <= z < 84:
        # Gaps between the skirt tabs stay open unless something else is there.
        pass
    r = details(p)
    if r:
        return r

    # Head: a rounded box with layered hair and a big-eyed face.
    hc = (3, 0, 190)
    in_head = ellipsoid(p, hc, (30, 31, 31), 2.6)
    # Fuller hair: a shell a little larger than the head over the crown, back and sides, with
    # fringe tufts over the brow, locks in front of the ears and a little tuft on top.
    if not in_head:
        if ellipsoid(p, hc, (33, 34, 35), 2.4):
            hair = (z > 199 and x < 24) or (x < -4 and z > 165) or (ay > 23 and x < 12 and z > 171)
            if x >= 22 and 193 <= z <= 205:
                band = int((y + 60) // 5)
                hair = z > 199 or (band % 2 == 0 and z > 193 + (band % 3) * 2)
            if hair:
                dark = (x < -22 and z < 180) or (z > 221 and abs(y - 7) < 2.5 and x > -16)  # parting
                return ('HeroHairDark' if dark else 'HeroHairLight' if z > 219 else 'HeroHair'), 'Head'
        if capsule(p, (15, sy * 29, 197), (17, sy * 31, 165), 4.5):
            return 'HeroHair', 'Head'
        if capsule(p, (2, 0, 222), (-7, 3, 233), 3):
            return 'HeroHair', 'Head'
    if in_head:
        # Is this voxel on the outside? Colour is chosen from where it sits on the head.
        front = x > 18
        if z > 205 or (x < -6 and z > 164) or (ay > 25 and x < 16 and z > 172):
            col = 'HeroHairDark' if (x < -20 and z < 178) or (z > 216 and abs(y) < 8) else 'HeroHair'
        elif front and z > 198:
            # Fringe: hair over the brow, with a few gaps so it reads as strands.
            col = 'HeroHair' if not (z < 201 and int((y + 40) // 6) % 3 == 1) else 'Skin'
        else:
            col = 'Skin'
            if front:
                ey = ay - 13
                if -6 <= ey <= 6 and 191 <= z <= 193:
                    col = 'Eye'  # dark upper lid
                elif -5 <= ey <= 5 and 178 <= z <= 190:
                    col = 'HeroEye'
                    if z >= 188 and ey <= -1:
                        col = 'EyeWhite'  # highlight, upper inner corner
                    elif z <= 181 and abs(ey) <= 2:
                        col = 'Eye'
                elif 7 <= ay <= 19 and 194 <= z <= 196:
                    col = 'HeroHairDark'  # brows
                elif ay <= 3 and 171 <= z <= 173:
                    col = 'SkinShade'  # mouth
                elif 17 <= ay <= 23 and 174 <= z <= 177:
                    col = 'Blush'
        return col, 'Head'
    if ellipsoid(p, (3, sy * 32, 184), (5, 4, 6)):
        return 'Skin', 'Head'  # ears
    if capsule(p, (0, 0, 150), (0, 0, 162), 9):
        return 'Skin', 'Head' if z > 156 else 'Torso'  # neck

    # Torso: a rounded tunic with a flared hem, a belt and a gold buckle.
    hem = z < 98
    if ellipsoid(p, (0, 0, 119), (19 if not hem else 21, 27 if not hem else 29, 36), 2.4) and 86 <= z <= 154:
        col = 'HeroPink' if x > -12 else 'HeroPinkShade'
        if z < 87:
            col = 'HeroPinkShade'
        if 100 <= z <= 105:
            col = 'Leather'
            if x > 15 and ay <= 4:
                col = 'Gold'
        if z > 146 and x > 6 and ay < 13:
            col = 'HeroTrim'
        return col, 'Torso'
    # Shoulders: round pads that blend into the arms.
    if ellipsoid(p, (0, sy * 31, 148), (11, 10, 10)):
        return 'HeroPink', 'Arm' + side

    # Arms: a rose sleeve with a lavender cuff, bare elbow, leather bracer, round hand.
    sx = sy * 36
    if capsule(p, (0, sx, 150), (0, sx, 119), 8.5):
        col = 'HeroPink' if z > 133 else ('HeroTrim' if z > 128 else 'Skin')
        return col, 'Arm' + side
    if capsule(p, (0, sx, 115), (0, sx, 92), 8):
        col = 'Skin'
        if 95 <= z <= 109:
            col = 'Leather' if z < 107 else 'LeatherDark'
            if x > 6 and 100 <= z <= 102:
                col = 'Gold'
        return col, 'Forearm' + side
    if ellipsoid(p, (1, sx, 85), (9, 8.5, 9)):
        return 'Skin', 'Forearm' + side

    # Legs: purple trousers, brown boots with a light cuff and a rounded toe.
    lx = sy * 12.6
    if capsule(p, (0, lx, 80), (0, lx, 48), 12.5):
        return ('HeroPants' if x > -6 else 'HeroPantsDark'), 'Leg' + side
    if capsule(p, (0, lx, 44), (0, lx, 12), 10.5 if z > 31 else 12):
        if z > 30:
            col = 'HeroPants' if x > -6 else 'HeroPantsDark'
        elif z > 26:
            col = 'HeroBootLight'
        else:
            col = 'HeroBoot'
        return col, 'Shin' + side
    if ellipsoid(p, (6, lx, 8), (17, 10.5, 8)) and z >= 0:
        col = 'LeatherDark' if z < 3 else ('HeroBootLight' if x > 16 else 'HeroBoot')
        return col, 'Shin' + side
    return None


def build():
    lo = np.array([-45, -58, 0])
    hi = np.array([46, 58, 248])
    n = ((hi - lo) / V).astype(int) + 1
    grid = {}
    for i in range(n[0]):
        for j in range(n[1]):
            for k in range(n[2]):
                p = lo + (np.array([i, j, k]) + 0.5) * V
                r = classify(p)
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
    for a, b, J, R in JOINTS:
        if bone not in (a, b):
            continue
        other = b if bone == a else a
        d = np.linalg.norm(p - J)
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
    out = sys.argv[1] if len(sys.argv) > 1 else 'SK_Hero.glb'
    write_glb(out, *build())
