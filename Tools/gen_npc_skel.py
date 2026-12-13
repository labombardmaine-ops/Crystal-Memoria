"""Builds the rounded, skinned villagers of Tidewell as glTF binaries for import into Unreal.

One mesh per look: the six named roles (Elder, Guard, Shopkeeper, Smith, Fisher, Innkeeper) and
twelve everyday villagers (their look comes from the variant number, exactly as in CMNPC.cpp).
Bones match the villagers' part rig (Torso, Head, ArmL, ArmR, LegL, LegR) at a voxel size of
7.5 cm; the fishing boy is drawn at 6 cm, so the game scales his body by 0.8.

Usage: python Tools/gen_npc_skel.py <out dir>
"""
import math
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
    # Spring bones: hair clumps, ponytails and scarf tails; shirt hems, aprons and robes.
    ('Hair', 'Head', (0, 0, 150)),
    ('Hem', 'Torso', (0, 0, 50)),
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
             Robe=False, Helmet=False, Bun=False, Short=False, Straw=False, Style='locks', Scarf=None, Pouch=False)
    if role == 'Elder':
        L.update(Hair='HairWhite', Beard='HairWhite', Shirt='ClothPurple', Pants='ClothPurple', Robe=True, Style='swept')
    elif role == 'Guard':
        L.update(Shirt='ClothBlue', Pants='LeatherDark', Helmet=True)
    elif role == 'Shopkeeper':
        L.update(Skin='SkinTan', Hair='HairBlack', Shirt='ClothYellow', Apron='ApronGreen', Style='pony', Pouch=True)
    elif role == 'Smith':
        L.update(Hair='HairAuburn', Beard='HairAuburn', Shirt='ClothBrown', Apron='Apron', Short=True, Style='spiky')
    elif role == 'Fisher':
        L.update(Hair='HairAuburn', Shirt='ClothBlue', Pants='ClothBrown', Short=True, Straw=True, Style='spiky', Scarf='ClothRed')
    elif role == 'Fisher2':
        # v0.7: the fishing boy's sister, out on the long pier with him.
        L.update(Skin='SkinTan', Hair='HairBlack', Shirt='ClothYellow', Pants='ClothBlue', Short=True, Straw=True, Style='pony', Scarf='ClothGreen')
    elif role == 'Innkeeper':
        L.update(Hair='HairBlonde', Bun=True, Shirt='ClothRed', Apron='Tunic', Style='locks')
    else:
        L.update(Skin=['Skin', 'SkinTan'][variant % 2],
                 Hair=['HairBrown', 'HairBlack', 'HairBlonde', 'HairAuburn'][(variant + 1) % 4],
                 Shirt=['ClothGreen', 'ClothBlue', 'ClothRed', 'ClothYellow'][variant % 4],
                 Pants=['ClothBrown', 'LeatherDark', 'ClothBlue'][variant % 3],
                 Bun=variant % 4 == 1,
                 Style=['spiky', 'locks', 'pony', 'swept', 'locks', 'spiky'][variant % 6] if variant % 4 != 1 else 'locks',
                 Scarf=['ClothRed', 'ClothBlue', 'ClothYellow'][variant % 3] if variant % 3 == 1 else None,
                 Pouch=variant % 2 == 0)
        if L['Style'] == 'pony' and L['Bun']:
            L['Style'] = 'locks'
    return L


def spike(p, a, b, r0, r1):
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


# Hair clumps per style (head centre (3,0,138), hair shell about 42 cm).
SIDE_TUFTS = mirror([((4, 36, 140), (10, 50, 126), 7, 2), ((-12, 36, 150), (-16, 51, 144), 7, 2),
                     ((-30, 20, 128), (-42, 30, 112), 7, 2)])
STYLE_SPIKES = {
    'spiky': mirror([((0, 0, 172), (-6, 0, 196), 10, 2), ((-8, 16, 170), (-14, 27, 192), 9, 2),
                     ((12, 10, 172), (18, 17, 192), 8, 2), ((-28, 0, 162), (-50, 0, 172), 9, 2),
                     ((-26, 20, 156), (-48, 30, 162), 8, 2), ((-32, 0, 136), (-52, 0, 128), 8, 2)]),
    'locks': mirror([((-6, 0, 176), (-2, 6, 190), 6, 1.5), ((-30, 10, 150), (-46, 14, 136), 8, 2.5)]),
    'pony': mirror([((-6, 0, 176), (2, 8, 188), 5, 1.5)]),
    'swept': [((26, -30, 168), (40, 22, 166), 8, 3), ((-6, 20, 176), (-18, 34, 182), 8, 2),
              ((-30, -12, 150), (-48, -18, 140), 8, 2)],
}
FRINGE = {
    'spiky': [((32, y, 164), (46, y + dy, 150), 6, 1.5) for y, dy in ((-22, -4), (-8, -1), (6, 2), (20, 4))],
    'locks': [((32, y, 164), (45, y + dy, 151), 6, 2) for y, dy in ((-24, -3), (-12, -1), (0, 0), (12, 1), (24, 3))],
    'pony': [((32, y, 164), (44, y + dy, 153), 6, 2) for y, dy in ((-20, -5), (-6, -2), (8, 2), (22, 5))],
    'swept': [((30, -26, 166), (44, 14, 154), 7, 3)],
}
PONY = ((-38, 0, 162), (-56, 0, 112), 11, 5)


def details(p, L):
    """Protruding hair, face and clothing bits, checked before the base shapes."""
    x, y, z = p
    sy = -1 if y < 0 else 1
    ay = abs(y)
    side = 'L' if y < 0 else 'R'
    hair = L['Hair']
    if not L['Helmet']:
        spikes = list(SIDE_TUFTS) + ([] if L['Straw'] else STYLE_SPIKES.get(L['Style'], []))
        for a, b, r0, r1 in spikes:
            if L['Straw'] and max(a[2], b[2]) > 150:
                continue
            t = spike(p, a, b, r0, r1)
            if t is not None:
                return (hair + '~' if t < 0.3 and a[0] < -10 else hair), {'Head': 1 - t, 'Hair': t}
        if not L['Straw']:
            for a, b, r0, r1 in FRINGE.get(L['Style'], []):
                t = spike(p, a, b, r0, r1)
                if t is not None:
                    return (hair if t < 0.75 else hair + '~'), {'Head': 1 - 0.6 * t, 'Hair': 0.6 * t}
        if L['Style'] == 'pony' and not L['Bun']:
            t = spike(p, *PONY)
            if t is not None:
                if 0.12 < t < 0.2:
                    return L['Shirt'], {'Head': 0.8, 'Hair': 0.2}  # hair tie
                return (hair if (int(z) // 6) % 2 else hair + '~'), {'Head': 1 - t, 'Hair': t}
    if L['Beard']:
        t = spike(p, (36, 0, 106), (42, 0, 86), 10, 2.5)
        if t is not None:
            return (L['Beard'] if t < 0.6 else L['Beard'] + '~'), 'Head'
    # Nose and ears that stand out.
    if ellipsoid(p, (43, 0, 127), (4.5, 4, 4.5)):
        return L['Skin'] + '~', 'Head'
    if ellipsoid(p, (3, sy * 42, 131), (6, 7, 9)):
        return (L['Skin'] + '~' if ay > 45 else L['Skin']), 'Head'
    # Scarf: a thick wrap round the neck with a tail hanging at the front.
    if L['Scarf']:
        rn = math.hypot(x * 1.05, y)
        if 94 <= z <= 104 and 10 <= rn <= 21:
            return (L['Scarf'] if (int(z) // 3) % 3 else L['Scarf'] + '~'), 'Torso'
        t = spike(p, (16, -14, 98), (30, -20, 70), 6, 5)
        if t is not None:
            return (L['Scarf'] if t < 0.85 else 'Gold'), {'Torso': 1 - t, 'Hem': t}
    # Collar.
    rn = math.hypot(x, y * 0.9)
    if 96 <= z <= 102 and 11 <= rn <= 16 and not L['Helmet'] and not (x > 12 and ay < 5):
        return L['Shirt'] + '~', 'Torso'
    # Guard armour: pauldrons with a rim and a breastplate standing off the tunic.
    if L['Helmet']:
        if ellipsoid(p, (0, sy * 44, 98), (17, 15, 10)) and z > 93:
            return ('SteelShade' if z < 96 or abs(ay - 44) > 11 else 'Steel'), 'Arm' + side
        if ellipsoid(p, (5, 0, 80), (25, 34, 16), 2.4) and x > 14 and z > 66:
            return ('SteelShade' if z < 68 or (x > 26 and ay < 2) else 'Steel'), 'Torso'
    # Belt standing proud, buckle, and a pouch on the hip.
    if not L['Robe']:
        if 49 <= z <= 55 and ellipsoid(p, (0, 0, 72), (26.5, 38.5, 33), 2.4):
            return ('Gold' if x > 22 and ay <= 5 else 'Leather'), 'Torso'
        if L['Pouch'] and -8 <= x <= 8 and -40 <= y <= -30 and 38 <= z <= 52:
            return ('Leather' if z < 50 else 'LeatherDark'), {'Torso': 0.4, 'Hem': 0.6}
    # Apron standing off the front, with a bow tied at the back.
    if L['Apron']:
        if 12 < x <= 27 and ay < 17 and 22 <= z < 92 and ellipsoid(p, (2, 0, 64), (27, 40, 45), 2.4):
            if x > 24 or z < 49:
                w = min(1.0, max(0.0, (49 - z) / 25))
                return (L['Apron'] if z > 24 else L['Apron'] + '~'), {'Torso': 1 - w, 'Hem': w}
        if ellipsoid(p, (-27, 0, 52), (5, 11, 5)) or (spike(p, (-26, 4, 50), (-30, 9, 38), 2.5, 2) is not None):
            return L['Apron'] + '~', {'Torso': 0.6, 'Hem': 0.4}
    # Shirt hem that flares out below the belt.
    if not L['Robe'] and 38 <= z < 49:
        d = 48 - z
        if ellipsoid(p, (0, 0, 48), (24 + d * 0.5, 36 + d * 0.45, 40), 2.4):
            ang = math.atan2(y, x)
            col = L['Shirt'] + '~' if (int((ang + math.pi) / (2 * math.pi) * 24) % 3 == 0 or x < -14) else L['Shirt']
            if L['Apron'] and x > 12 and ay < 17:
                col = L['Apron']
            w = min(1.0, d / 10)
            return col, {'Torso': 1 - w, 'Hem': w}
    # Sleeve cuffs and boot cuffs.
    sx = sy * 48.75
    rs = math.hypot(x, y - sx)
    cuff = 84 if L['Short'] else 62
    if cuff <= z <= cuff + 4 and rs <= 12 and not L['Helmet']:
        return L['Shirt'] + '~', 'Arm' + side
    lx = sy * 15
    rl = math.hypot(x, y - lx)
    if 15 <= z <= 20 and rl <= 14.5 and not L['Robe']:
        return 'Leather', 'Leg' + side
    if 0 <= z < 3 and ellipsoid(p, (5, lx, 3), (18, 13.5, 4)):
        return 'LeatherDark~', 'Leg' + side
    return None


def classify(p, L):
    x, y, z = p
    sy = -1 if y < 0 else 1
    ay = abs(y)
    side = 'L' if y < 0 else 'R'
    r = details(p, L)
    if r:
        return r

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
        if col == L['Shirt'] and x < -16:
            col = L['Shirt'] + '~'
        return col, 'Torso'
    if L['Robe'] and z < 45 and ellipsoid(p, (0, 0, 45), (24 + (45 - z) * 0.16, 36 + (45 - z) * 0.12, 46), 2.4):
        col = L['Shirt']
        if x > 18 and ay <= 4:
            col = 'Gold'
        elif z < 6:
            col = 'Gold'
        w = min(1.0, (45 - z) / 30)
        return col, {'Torso': 1 - w, 'Hem': w}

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


DIRS = [((1, 0, 0), [(1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1)]),
        ((-1, 0, 0), [(0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)]),
        ((0, 1, 0), [(0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0)]),
        ((0, -1, 0), [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)]),
        ((0, 0, 1), [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]),
        ((0, 0, -1), [(0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)])]


def build(L):
    pal = dict(PAL)
    pal['Blush'] = (236, 150, 140)
    lo = np.array([-62, -66, 0])
    hi = np.array([62, 66, 200])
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
                col.append(pal[cname] if not cname.endswith('~') else tuple(int(c * 0.76) for c in pal[cname[:-1]]))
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
    for role in ['Elder', 'Guard', 'Shopkeeper', 'Smith', 'Fisher', 'Fisher2', 'Innkeeper']:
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
