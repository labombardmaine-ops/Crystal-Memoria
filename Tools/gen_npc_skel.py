"""Builds the rounded, skinned villagers of Tidewell as glTF binaries for import into Unreal.

One mesh per look: the six named roles (Elder, Guard, Shopkeeper, Smith, Fisher, Innkeeper) and
twelve everyday villagers (their look comes from the variant number, exactly as in CMNPC.cpp).
Bones match the villagers' part rig (Torso, Head, ArmL, ArmR, LegL, LegR) at a voxel size of
7.5 cm; the fishing boy is drawn at 6 cm, so the game scales his body by 0.8.

Usage: python Tools/gen_npc_skel.py <out dir>
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_hero_skel import capsule, ellipsoid, write_glb  # noqa: E402

V = 3.0
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'Source', 'CrystalMemoria', 'Voxel', 'CMVoxelTypes.cpp')
PAL = {m[0]: (int(m[1]), int(m[2]), int(m[3]))
       for m in re.findall(r'S\((\w+), (\d+), (\d+), (\d+)\)', open(SRC, encoding='utf-8-sig').read())}

BONES = [
    ('Root', None, (0, 0, 0)),
    ('Torso', 'Root', (0, 0, 45)),
    ('Head', 'Torso', (0, 0, 97.5)),
    ('ArmL', 'Torso', (0, -48.75, 97.5)),
    ('ArmR', 'Torso', (0, 48.75, 97.5)),
    ('LegL', 'Root', (0, -15, 45)),
    ('LegR', 'Root', (0, 15, 45)),
]
BI = {b[0]: i for i, b in enumerate(BONES)}
BPOS = {b[0]: np.array(b[2], float) for b in BONES}
JOINTS = [
    ('Torso', 'LegL', BPOS['LegL'] + (0, 0, 2), 12), ('Torso', 'LegR', BPOS['LegR'] + (0, 0, 2), 12),
    ('Torso', 'ArmL', BPOS['ArmL'] + (0, 6, -4), 12), ('Torso', 'ArmR', BPOS['ArmR'] + (0, -6, -4), 12),
    ('Torso', 'Head', BPOS['Head'] + (0, 0, 2), 8),
]


def look_for(role, variant):
    """Mirror of LookFor() in CMNPC.cpp."""
    L = dict(Skin='Skin', Hair='HairBrown', Shirt='ClothGreen', Pants='ClothBrown', Apron=None, Beard=None,
             Robe=False, Helmet=False, Bun=False, Short=False, Straw=False)
    if role == 'Elder':
        L.update(Hair='HairWhite', Beard='HairWhite', Shirt='ClothPurple', Pants='ClothPurple', Robe=True)
    elif role == 'Guard':
        L.update(Shirt='ClothBlue', Pants='LeatherDark', Helmet=True)
    elif role == 'Shopkeeper':
        L.update(Skin='SkinTan', Hair='HairBlack', Shirt='ClothYellow', Apron='ApronGreen')
    elif role == 'Smith':
        L.update(Hair='HairAuburn', Beard='HairAuburn', Shirt='ClothBrown', Apron='Apron', Short=True)
    elif role == 'Fisher':
        L.update(Hair='HairAuburn', Shirt='ClothBlue', Pants='ClothBrown', Short=True, Straw=True)
    elif role == 'Innkeeper':
        L.update(Hair='HairBlonde', Bun=True, Shirt='ClothRed', Apron='Tunic')
    else:
        L.update(Skin=['Skin', 'SkinTan'][variant % 2],
                 Hair=['HairBrown', 'HairBlack', 'HairBlonde', 'HairAuburn'][(variant + 1) % 4],
                 Shirt=['ClothGreen', 'ClothBlue', 'ClothRed', 'ClothYellow'][variant % 4],
                 Pants=['ClothBrown', 'LeatherDark', 'ClothBlue'][variant % 3],
                 Bun=variant % 2 == 1)
    return L


def classify(p, L):
    x, y, z = p
    sy = -1 if y < 0 else 1
    ay = abs(y)
    side = 'L' if y < 0 else 'R'

    # Head.
    hc = (3, 0, 138)
    in_head = ellipsoid(p, hc, (37, 38, 40), 2.6) and z >= 99
    if L['Straw']:
        if 152 <= z <= 157 and ellipsoid(p, (3, 0, 154), (54, 54, 5), 2.2):
            return 'Sand1', 'Head'
        if ellipsoid(p, (0, 0, 162), (32, 32, 16), 2.4) and z >= 155:
            return ('ClothRed' if z <= 160 else 'Sand0'), 'Head'
    if L['Helmet'] and not in_head:
        if ellipsoid(p, hc, (41, 42, 44), 2.4) and z > 138:
            return ('SteelShade' if z < 143 else 'Steel'), 'Head'
        if capsule(p, (-24, 0, 184), (22, 0, 184), 5):
            return 'ClothRed', 'Head'
    if not in_head and not L['Helmet']:
        if ellipsoid(p, hc, (41, 42, 44), 2.4):
            hair = (z > 150 and x < 30) or (x < -6 and z > 112) or (ay > 30 and x < 14 and z > 124)
            if x >= 28 and 142 <= z <= 156:
                band = int((y + 60) // 6)
                hair = z > 150 or (band % 2 == 0 and z > 142 + (band % 3) * 2)
            if L['Straw'] and z > 150:
                hair = False
            if hair:
                return L['Hair'], 'Head'
        if L['Bun'] and ellipsoid(p, (-16, 0, 182), (14, 14, 13)):
            return L['Hair'], 'Head'
        if L['Beard'] and ellipsoid(p, (28, 0, 108), (14, 26, 16)) and z < 122:
            return L['Beard'], 'Head'
    if in_head:
        col = L['Skin']
        if L['Helmet'] and z > 141:
            col = 'Steel'
        elif not L['Helmet'] and ((z > 152) or (x < -8 and z > 114) or (ay > 32 and x < 14 and z > 126)):
            col = L['Hair']
        elif x > 24:
            ey = ay - 17
            if -5 <= ey <= 5 and 124 <= z <= 138:
                col = 'Eye'
                if z >= 134 and ey <= -1:
                    col = 'EyeWhite'
            elif ay <= 4 and 113 <= z <= 115:
                col = 'SkinShade'
            elif 22 <= ay <= 29 and 118 <= z <= 121:
                col = 'SkinShade' if L['Skin'] == 'SkinTan' else 'Blush'
            if L['Beard'] and z < 121 and ay < 24:
                col = L['Beard']
            if L['Beard'] and 116 <= z <= 119 and 4 <= ay <= 14:
                col = L['Beard']  # moustache
        return col, 'Head'
    if ellipsoid(p, (3, sy * 39, 132), (6, 5, 8)):
        return L['Skin'], 'Head'
    if capsule(p, (0, 0, 95), (0, 0, 104), 11):
        return L['Skin'], ('Head' if z > 98 else 'Torso')

    # Torso.
    if ellipsoid(p, (0, 0, 72), (24, 36, 31), 2.4) and 41 <= z <= 101:
        col = L['Shirt']
        if not L['Robe'] and 49 <= z <= 55:
            col = 'Leather'
        if L['Apron'] and x > 12 and ay < 17 and z < 92:
            col = L['Apron']
        if L['Apron'] and x > 12 and ay < 9 and z >= 92:
            col = L['Apron']
        if L['Helmet'] and z > 90:
            col = 'Steel'
        if L['Robe'] and x > 18 and ay <= 4:
            col = 'Gold'
        return col, 'Torso'
    if L['Robe'] and z < 45 and ellipsoid(p, (0, 0, 45), (24 + (45 - z) * 0.16, 36 + (45 - z) * 0.12, 46), 2.4):
        col = L['Shirt']
        if x > 18 and ay <= 4:
            col = 'Gold'
        return col, 'Torso'

    # Arms.
    sx = sy * 48.75
    if ellipsoid(p, (0, sy * 41, 94), (13, 12, 11)):
        return (L['Shirt'] if not L['Helmet'] else 'Steel'), 'Arm' + side
    if capsule(p, (0, sx, 95), (0, sx, 56), 9.5):
        sleeve_end = 84 if L['Short'] else 62
        return (L['Shirt'] if z > sleeve_end else L['Skin']), 'Arm' + side
    if ellipsoid(p, (1, sx, 50), (10, 9.5, 10)):
        return L['Skin'], 'Arm' + side

    # Legs.
    lx = sy * 15
    if capsule(p, (0, lx, 44), (0, lx, 12), 12.5):
        return (L['Pants'] if z > 16 else ('LeatherDark' if not L['Robe'] else L['Pants'])), 'Leg' + side
    if ellipsoid(p, (5, lx, 7), (16, 12, 7)) and z >= 0:
        return 'LeatherDark', 'Leg' + side
    return None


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


DIRS = [((1, 0, 0), [(1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1)]),
        ((-1, 0, 0), [(0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)]),
        ((0, 1, 0), [(0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0)]),
        ((0, -1, 0), [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)]),
        ((0, 0, 1), [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]),
        ((0, 0, -1), [(0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)])]


def build(L):
    pal = dict(PAL)
    pal['Blush'] = (236, 150, 140)
    lo = np.array([-60, -66, 0])
    hi = np.array([60, 66, 192])
    n = ((hi - lo) / V).astype(int) + 1
    grid = {}
    for i in range(n[0]):
        for j in range(n[1]):
            for k in range(n[2]):
                p = lo + (np.array([i, j, k]) + 0.5) * V
                r = classify(p, L)
                if r:
                    grid[(i, j, k)] = r
    pos, nrm, col, jnt, wgt, idx, uvs = [], [], [], [], [], [], []
    for (i, j, k), (cname, bone) in grid.items():
        for d, quad in DIRS:
            if (i + d[0], j + d[1], k + d[2]) in grid:
                continue
            base = len(pos)
            uvs += [(0, 0), (1, 0), (1, 1), (0, 1)]
            for q in quad:
                p = lo + (np.array([i, j, k]) + np.array(q)) * V
                pos.append(p)
                nrm.append(d)
                col.append(pal[cname])
                jw = weights(p, bone)
                jnt.append([a for a, _ in jw])
                wgt.append([b for _, b in jw])
            p0, p1, p3 = pos[base], pos[base + 1], pos[base + 3]
            if np.dot(np.cross(p1 - p0, p3 - p0), d) > 0:
                idx += [base, base + 2, base + 1, base, base + 3, base + 2]
            else:
                idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return (np.array(pos), np.array(nrm, float), np.array(col), np.array(jnt), np.array(wgt), np.array(idx),
            np.array(uvs, float))


def looks():
    for role in ['Elder', 'Guard', 'Shopkeeper', 'Smith', 'Fisher', 'Innkeeper']:
        yield f'SK_NPC_{role}', look_for(role, 0)
    for v in range(12):
        yield f'SK_NPC_Villager{v}', look_for('Villager', v)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else '.'
    only = sys.argv[2] if len(sys.argv) > 2 else None
    os.makedirs(out, exist_ok=True)
    for name, L in looks():
        if only and only not in name:
            continue
        write_glb(os.path.join(out, name + '.glb'), *build(L), bones=BONES, name=name)
