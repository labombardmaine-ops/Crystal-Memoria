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
    'HeroHairDark': (98, 58, 34), 'HeroEye': (120, 64, 170), 'HeroBoot': (126, 82, 46),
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


def classify(p):
    """Returns (colour, bone) for a voxel centre, or None when it is empty."""
    x, y, z = p
    side = 'L' if y < 0 else 'R'
    sy = -1 if y < 0 else 1
    ay = abs(y)

    # Head: a rounded box with hair, a big-eyed face and a silver circlet.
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
                if 200 <= z <= 203:
                    return ('Heart' if x > 20 and ay <= 3 else ('Steel' if x > 0 else 'SteelShade')), 'Head'
                dark = (x < -22 and z < 180) or (z > 220 and ay < 9)
                return ('HeroHairDark' if dark else 'HeroHair'), 'Head'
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
                if -5 <= ey <= 5 and 178 <= z <= 192:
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
        # Circlet band around the head.
        if 202 <= z <= 205 and not ellipsoid(p, hc, (27, 28, 31), 2.6):
            col = 'Steel' if x > 0 else 'SteelShade'
            if x > 20 and ay <= 3:
                col = 'Heart'
        return col, 'Head'
    if ellipsoid(p, (3, sy * 32, 184), (5, 4, 6)):
        return 'Skin', 'Head'  # ears
    if capsule(p, (0, 0, 150), (0, 0, 162), 9):
        return 'Skin', 'Head' if z > 156 else 'Torso'  # neck

    # Torso: a rounded tunic with a flared hem, a belt and a gold buckle.
    hem = z < 98
    if ellipsoid(p, (0, 0, 119), (19 if not hem else 22, 27 if not hem else 30, 36), 2.4) and 82 <= z <= 154:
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
    if capsule(p, (0, lx, 82), (0, lx, 46), 11):
        return ('HeroPants' if x > -6 else 'HeroPantsDark'), 'Leg' + side
    if capsule(p, (0, lx, 44), (0, lx, 12), 10):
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
    lo = np.array([-36, -54, 0])
    hi = np.array([42, 54, 226])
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
