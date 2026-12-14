"""Builds the skinned hero from the Model Workshop's Hero Test 3 voxels (Tools/hero/HeroTest3.cmmodel.json).

Hero Test 3 is one solid 3 cm voxel model, 83 voxels tall. This script:
  - removes the scabbard painted onto its back (the game draws its own, sized to the sword),
  - splits the voxels into body parts (torso, head, upper arms, forearms, hands, thighs, shins,
    feet) and skins every vertex to the matching bone, with soft blends across the neck,
    shoulders, elbows, wrists, hips, knees and ankles so the joints bend smoothly,
  - adds two spring bones: the hair and the tunic hem,
  - writes SK_Hero (look 0, the tunic) or SK_Hero_Leather (look 1, a leather vest over it).

Bone pivots are measured from the model and must match the part rig in CMHero.cpp
(BuildBody: the part offsets are these positions divided by BodyVoxelSize, 6 cm).

Usage: python Tools/gen_hero3_skel.py <out.glb> [look]
"""
import base64
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_hero_skel import write_glb  # noqa: E402  (same glTF writer as the earlier hero)

V = 3.0
SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'hero', 'HeroTest3.cmmodel.json')

# Bones: name, parent, joint position in BodyRoot space (cm; X forward, Y right, Z up).
BONES = [
    ('Root', None, (0, 0, 0)),
    ('Torso', 'Root', (-1, 2, 78)),
    ('Head', 'Torso', (-2, 1.5, 162)),
    ('ArmL', 'Torso', (-4, -40, 147)),
    ('ForearmL', 'ArmL', (-3, -47, 118)),
    ('HandL', 'ForearmL', (4, -53, 96)),
    ('ArmR', 'Torso', (-4, 43, 147)),
    ('ForearmR', 'ArmR', (-2, 50, 118)),
    ('HandR', 'ForearmR', (5, 56, 96)),
    ('LegL', 'Root', (-1, -18.5, 76)),
    ('ShinL', 'LegL', (-2, -25.5, 45)),
    ('FootL', 'ShinL', (-4, -30, 15)),
    ('LegR', 'Root', (-2, 22.5, 76)),
    ('ShinR', 'LegR', (-1, 28.5, 45)),
    ('FootR', 'ShinR', (-3, 33, 15)),
    # Spring bones: the hair and the tunic hem sway and settle after each move.
    ('Hair', 'Head', (-2, 1.5, 200)),
    ('Hem', 'Torso', (-1, 2, 92)),
]
BI = {b[0]: i for i, b in enumerate(BONES)}
BPOS = {b[0]: np.array(b[2], float) for b in BONES}

# Soft joints: the two bones that meet, where, and how far the blend reaches (cm).
JOINTS = [
    ('Torso', 'Head', BPOS['Head'] + (0, 0, 1), 10),
    ('Torso', 'ArmL', BPOS['ArmL'] + (0, 3, 0), 13), ('Torso', 'ArmR', BPOS['ArmR'] + (0, -3, 0), 13),
    ('ArmL', 'ForearmL', BPOS['ForearmL'], 10), ('ArmR', 'ForearmR', BPOS['ForearmR'], 10),
    ('ForearmL', 'HandL', BPOS['HandL'], 6), ('ForearmR', 'HandR', BPOS['HandR'], 6),
    ('Torso', 'LegL', BPOS['LegL'] + (0, 0, 2), 13), ('Torso', 'LegR', BPOS['LegR'] + (0, 0, 2), 13),
    ('LegL', 'ShinL', BPOS['ShinL'], 10), ('LegR', 'ShinR', BPOS['ShinR'], 10),
    ('ShinL', 'FootL', BPOS['FootL'], 7), ('ShinR', 'FootR', BPOS['FootR'], 7),
]

BROWN = {1, 2, 3, 4, 5, 6, 7, 8, 17, 19, 22, 23, 33, 34, 38, 45}
PINK = {9, 15, 16, 18, 24, 25}
HAIR = {1, 2, 3, 4, 5, 6, 8, 19, 33}


def load(path=SRC):
    m = json.load(open(path))
    p = m['parts'][0]
    sx, sy, sz = p['size']
    b = base64.b64decode(p['voxels'])
    out = np.zeros(sx * sy * sz, np.uint8)
    k = 0
    for i in range(0, len(b) - 1, 2):
        out[k:k + b[i]] = b[i + 1]
        k += b[i]
    g = out.reshape(sz, sy, sx).transpose(2, 1, 0).copy()  # g[x, y, z]
    return m, g, np.array(m['palette'], float), np.array(p['pivot'], float)


def first_x(g, y, z):
    xs = np.nonzero(g[:, y, z])[0]
    return xs[0] if len(xs) else None


def strip_scabbard(g):
    """Remove the scabbard modelled onto the back; repaint the tunic under it."""
    cols = set()
    for y in range(8, 41):
        for z in range(29, 54):
            hit = False
            for x in range(0, 5):
                if g[x, y, z] in BROWN:
                    g[x, y, z] = 0
                    hit = True
            if hit:
                cols.add((y, z))
    for (y, z) in cols:
        x0 = first_x(g, y, z)
        if x0 is None or g[x0, y, z] in PINK:
            continue
        best = None
        for r in range(1, 12):
            for dy in range(-r, r + 1):
                for dz in ((-r, r) if abs(dy) != r else range(-r, r + 1)):
                    yy, zz = y + dy, z + dz
                    if (yy, zz) in cols or not (0 <= yy < g.shape[1] and 0 <= zz < g.shape[2]):
                        continue
                    x2 = first_x(g, yy, zz)
                    if x2 is not None and g[x2, yy, zz] in PINK:
                        best = g[x2, yy, zz]
                        break
                if best is not None:
                    break
            if best is not None:
                break
        if best is not None:
            for x in range(x0, min(x0 + 2, g.shape[0])):
                if g[x, y, z] and g[x, y, z] not in PINK:
                    g[x, y, z] = best
    return g


def part_of(x, y, z):
    """Body part for a voxel (grid coordinates)."""
    if z >= 55:
        return 'Head'
    if z <= 25:
        side = 'L' if y < 24 else 'R'
        if z >= 15:
            return 'Leg' + side
        if z >= 5:
            return 'Shin' + side
        return 'Foot' + side
    if z <= 52 and (y <= 11 or y >= 37):
        side = 'L' if y <= 11 else 'R'
        if z >= 40:
            return 'Arm' + side
        if z >= 32:
            return 'Forearm' + side
        return 'Hand' + side
    return 'Torso'


def leather_colour(rgb, z):
    """Look 1: a boiled-leather vest over the tunic body (sleeves and skirt stay pink)."""
    lum = rgb @ np.array([0.3, 0.55, 0.15]) / 255.0
    t = np.clip((lum - 0.12) / 0.45, 0, 1)
    dark, light = np.array((70, 40, 20.0)), np.array((168, 110, 62.0))
    return dark + (light - dark) * t


def build(look=0):
    m, g, pal, pivot = load()
    g = strip_scabbard(g)
    sx, sy, sz = g.shape
    lo = np.array([-pivot[0] * V, -pivot[1] * V, -pivot[2] * V])
    filled = g > 0
    print(f'{filled.sum()} voxels')

    def colour(x, y, z, c):
        rgb = pal[c]
        if look == 1 and c in PINK and 31 <= z <= 52 and 12 <= y <= 36:
            return leather_colour(rgb, z)
        return rgb

    dirs = [((1, 0, 0), [(1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1)]),
            ((-1, 0, 0), [(0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0)]),
            ((0, 1, 0), [(0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0)]),
            ((0, -1, 0), [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)]),
            ((0, 0, 1), [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]),
            ((0, 0, -1), [(0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)])]
    pos, nrm, col, jnt, wgt, idx, uvs = [], [], [], [], [], [], []
    for i, j, k in np.argwhere(filled):
        c = int(g[i, j, k])
        bone = part_of(i, j, k)
        rgb = colour(i, j, k, c)
        for d, quad in dirs:
            ni, nj, nk = i + d[0], j + d[1], k + d[2]
            if 0 <= ni < sx and 0 <= nj < sy and 0 <= nk < sz and filled[ni, nj, nk]:
                continue
            base = len(pos)
            uvs += [(0, 0), (1, 0), (1, 1), (0, 1)]
            for q in quad:
                p = lo + (np.array([i, j, k]) + np.array(q)) * V
                pos.append(p)
                nrm.append(d)
                col.append(rgb)
                jw = weights(p, bone, c, k)
                jnt.append([a for a, _ in jw])
                wgt.append([b for _, b in jw])
            p0, p1, p3 = pos[base], pos[base + 1], pos[base + 3]
            if np.dot(np.cross(p1 - p0, p3 - p0), d) > 0:
                idx += [base, base + 2, base + 1, base, base + 3, base + 2]
            else:
                idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return (np.array(pos), np.array(nrm, float), np.round(np.array(col)).astype(int), np.array(jnt), np.array(wgt),
            np.array(idx), np.array(uvs, float))


def weights(p, bone, c, gz):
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
    # Springs: the hair over the crown and down the back, the tunic skirt.
    if bone == 'Head' and c in HAIR and gz >= 62:
        s = 0.65 * min(1.0, (gz - 62) / 14.0)
        w = {k: v * (1 - s) for k, v in w.items()}
        w['Hair'] = w.get('Hair', 0) + s
    if bone == 'Torso' and c in PINK and gz <= 31:
        s = 0.75 * min(1.0, (31.5 - gz) / 5.0)
        w = {k: v * (1 - s) for k, v in w.items()}
        w['Hem'] = w.get('Hem', 0) + s
    items = sorted(w.items(), key=lambda kv: -kv[1])[:4]
    tot = sum(max(v, 0) for _, v in items)
    out = [(BI[k], max(v, 0) / tot) for k, v in items]
    while len(out) < 4:
        out.append((0, 0.0))
    return out


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'SK_Hero.glb'
    look = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    write_glb(out, *build(look), bones=BONES, name='SK_Hero' if look == 0 else 'SK_Hero_Leather')
