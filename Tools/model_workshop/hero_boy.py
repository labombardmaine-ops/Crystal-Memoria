"""Hero Boy: Matt's Tripo parts model ("Hero Boy Parts Model.glb"), voxelized at the working hero's
3 cm scale and height (83 voxels), with its pieces grouped into the hero's bones so the hero's clips play.

The parts file has no texture, so colours come from Hero Test 3 (the textured Tripo export of the same
model, already voxelized at the same scale and position).
Comparison model only; nothing here goes to the game.

  python3 Tools/model_workshop/hero_boy.py <parts.glb> <hero-test-3.cmmodel.json> [out_dir]
"""
import base64
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from import_models import Builder  # noqa: E402
from import_glb_voxels import fill  # noqa: E402
from import_mesh_voxels import load  # noqa: E402

HEIGHT = 83
HEAD = {1, 2, 4, 30, 32, 36, 42}                 # hair, face, eyes and brows
SWORD = {7, 14, 24}                              # scabbard on the back and the hilt over the left shoulder
ARMS = {11, 12, 20, 21, 31, 13, 15, 19, 23, 27}  # sleeves, bracers and hands
LEGS = {3, 6, 8, 10, 16, 17, 18, 25, 33, 34, 35, 37, 38}   # trousers and boots
TUNIC_TOP = 0                                    # the tunic piece also carries the left sleeve

# name, parent, pivot (voxels: x forward, y right, z up), soft joint radius to the parent (cm, 0 = rigid)
BONES = [
    ('Root', None, (0, 0, 0), 0),
    ('Torso', 'Root', (-1, -0.5, 24), 0),
    ('Head', 'Torso', (-1, -0.5, 55), 8),
    ('Sword', 'Torso', (-9, -4, 45), 0),
    ('ArmL', 'Torso', (-2, -14, 50), 9),
    ('ForearmL', 'ArmL', (-1, -16.5, 40), 7),
    ('ArmR', 'Torso', (-2, 13, 50), 9),
    ('ForearmR', 'ArmR', (-1, 15.5, 40), 7),
    ('LegL', 'Root', (0, -6.5, 24), 9),
    ('ShinL', 'LegL', (0, -7, 16), 7),
    ('LegR', 'Root', (0, 5.5, 24), 9),
    ('ShinR', 'LegR', (0, 6, 16), 7),
]


def piece_voxels(path):
    j, acc, _ = load(path)
    owner = {}
    for mi, m in enumerate(j['meshes']):
        pr = m['primitives'][0]
        P = acc(pr['attributes']['POSITION'])
        I = acc(pr['indices']).reshape(-1, 3)
        c = P[I].mean(1)
        g = np.stack([np.floor(c[:, 2] * HEIGHT), np.floor(-c[:, 0] * HEIGHT),
                      np.minimum(np.floor(c[:, 1] * HEIGHT), HEIGHT - 1)], 1).astype(int)
        u, cnt = np.unique(g, axis=0, return_counts=True)
        for k, n in zip(map(tuple, u.tolist()), cnt.tolist()):
            d = owner.setdefault(k, {})
            d[mi] = d.get(mi, 0) + n
    return {k: max(d, key=d.get) for k, d in owner.items()}


def bone_of(piece, x, y, z):
    side = 'L' if y < -0.5 else 'R'
    if piece in SWORD:
        return 'Sword'
    if piece in HEAD or (z >= 56 and piece not in ARMS):
        return 'Head'
    if piece in ARMS or (piece == TUNIC_TOP and abs(y + 0.5) >= 12.5):
        return ('Arm' if z >= 40 else 'Forearm') + side
    if piece in LEGS or z < 24:
        return ('Leg' if z >= 16 else 'Shin') + side
    return 'Torso'


def colours_from(path):
    m = json.load(open(path))
    p = m['parts'][0]
    sx, sy, sz = p['size']
    raw = base64.b64decode(p['voxels'])
    flat = np.repeat(np.frombuffer(raw[1::2], np.uint8), np.frombuffer(raw[0::2], np.uint8))
    g = flat.reshape(sz, sy, sx)
    off = -np.array(p['pivot'])                           # grid index + off = voxel coordinate
    out = {}
    for z, y, x in zip(*np.nonzero(g)):
        out[(int(x + off[0]), int(y + off[1]), int(z + off[2]))] = tuple(m['palette'][g[z, y, x]])
    return out


def nearest(col, k, r=4):
    if k in col:
        return col[k]
    x, y, z = k
    best, bd = None, 1e9
    for dx in range(-r, r + 1):
        for dy in range(-r, r + 1):
            for dz in range(-r, r + 1):
                c = col.get((x + dx, y + dy, z + dz))
                if c and dx * dx + dy * dy + dz * dz < bd:
                    best, bd = c, dx * dx + dy * dy + dz * dz
    return best or (128, 128, 128)


def build(parts_glb, ht3):
    own = piece_voxels(parts_glb)
    col = colours_from(ht3)
    label, colour = {}, {}
    for k, piece in own.items():
        label[k] = bone_of(piece, *k)
        colour[k] = nearest(col, k)
    # Fill the whole body solid, then give each inside voxel the bone and colour of the nearest surface voxel.
    solid = fill(colour)
    frontier = list(label)
    while frontier:
        nxt = []
        for x, y, z in frontier:
            for d in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)):
                q = (x + d[0], y + d[1], z + d[2])
                if q in solid and q not in label:
                    label[q] = label[(x, y, z)]
                    colour[q] = colour[(x, y, z)]
                    nxt.append(q)
        frontier = nxt
    groups = {}
    for k, bone in label.items():
        groups.setdefault(bone, {})[k] = colour[k]
    b = Builder('hero-boy', 'Hero Boy', 'hero', 'Hero Boy Parts Model.glb (comparison only)', 3.0)
    piv, total = {}, 0
    for name, parent, P, r in BONES:
        P = np.array(P, float)
        vox = groups.get(name)
        if vox:
            k = np.array(list(vox))
            lo, hi = k.min(0), k.max(0)
            g = np.zeros(hi - lo + 1, np.uint8)
            for p, c in vox.items():
                g[tuple(np.array(p) - lo)] = b.color('#%02X%02X%02X' % c, c)
            total += len(vox)
        else:
            g, lo = np.zeros((1, 1, 1), np.uint8), P.astype(int)
        b.part(name, parent, g, P - lo, P - (piv[parent] if parent else 0))
        piv[name] = P
        if r and parent and parent != 'Root':
            b.m['joints'].append({'a': parent, 'b': name, 'at': [float(v * 3) for v in P], 'r': float(r), 'mode': 'p'})
        elif r and parent == 'Root':
            b.m['joints'].append({'a': 'Torso', 'b': name, 'at': [float(v * 3) for v in P], 'r': float(r), 'mode': 'p'})
    b.m['animations'] = json.load(open(os.path.join(HERE, 'anims.json')))['hero']
    return b.m, total, {n: len(v) for n, v in groups.items()}


if __name__ == '__main__':
    out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(HERE, 'library')
    m, n, counts = build(sys.argv[1], sys.argv[2])
    dst = os.path.join(out, 'hero-boy.cmmodel.json')
    json.dump(m, open(dst, 'w'), separators=(',', ':'))
    print(f'hero-boy: {n} voxels in {len(m["parts"])} parts -> {dst}')
    print(counts)
