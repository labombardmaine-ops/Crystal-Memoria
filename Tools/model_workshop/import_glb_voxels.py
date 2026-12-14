"""Turn a voxel-style .glb (cube faces with vertex colours, like the Hero_Voxel.glb export) into a
Workshop model with one part. Comparison models only; nothing here goes to the game.

  python3 Tools/model_workshop/import_glb_voxels.py <file.glb> <id> "<Name>" [voxel_size_m] [out_dir]

glTF is +Y up and faces +Z; the game is x forward, y right, z up, so game (x, y, z) = (Z, -X, Y).
Colours in COLOR_0 are linear and are converted to sRGB. The surface shell is filled solid.
"""
import json
import os
import struct
import sys
from collections import deque

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from import_models import Builder  # noqa: E402


def read_glb(path):
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    bl = struct.unpack('<I', b[off:off + 4])[0]
    data = b[off + 8:off + 8 + bl]

    def acc(i):
        a = j['accessors'][i]
        bv = j['bufferViews'][a['bufferView']]
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a['componentType']]
        nc = {'VEC3': 3, 'VEC4': 4, 'SCALAR': 1}[a['type']]
        s = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        arr = np.frombuffer(data, dt, a['count'] * nc, s)
        return arr.reshape(a['count'], nc) if nc > 1 else arr
    return j, acc


def lin2srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def voxels(path, vs):
    j, acc = read_glb(path)
    out = {}
    for mesh in j['meshes']:
        for pr in mesh['primitives']:
            P, N = acc(pr['attributes']['POSITION']), acc(pr['attributes']['NORMAL'])
            C = acc(pr['attributes']['COLOR_0']) if 'COLOR_0' in pr['attributes'] else np.ones((len(P), 4))
            if C.dtype != np.float32:
                C = C.astype(np.float32) / (255 if C.dtype == np.uint8 else 65535)
            tri = acc(pr['indices']).reshape(-1, 3)
            for t in tri:
                c = P[t].mean(0) - N[t[0]] * vs / 2       # step from the face into its cube
                X, Y, Z = np.floor(c / vs + 1e-3 * np.sign(-N[t[0]])).astype(int)
                rgb = tuple(int(round(v * 255)) for v in lin2srgb(C[t[0]][:3]))
                out.setdefault((int(Z), int(-X - 1), int(Y)), rgb)
    return out


def fill(vox):
    k = np.array(list(vox))
    lo, hi = k.min(0) - 1, k.max(0) + 1
    shape = hi - lo + 1
    solid = np.zeros(shape, bool)
    for p in vox:
        solid[tuple(np.array(p) - lo)] = True
    outside = np.zeros(shape, bool)
    q = deque([(0, 0, 0)])
    outside[0, 0, 0] = True
    while q:
        x, y, z = q.popleft()
        for dx, dy, dz in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)):
            a, b, c = x + dx, y + dy, z + dz
            if 0 <= a < shape[0] and 0 <= b < shape[1] and 0 <= c < shape[2] and not outside[a, b, c] and not solid[a, b, c]:
                outside[a, b, c] = True
                q.append((a, b, c))
    filled = dict(vox)
    for idx in zip(*np.nonzero(~outside & ~solid)):
        p = tuple(int(v) for v in np.array(idx) + lo)
        x, y, z = p                                          # take the colour of the nearest shell voxel behind it
        for d in range(1, 40):
            c = vox.get((x - d, y, z)) or vox.get((x + d, y, z))
            if c:
                filled[p] = c
                break
    return filled


def build(path, mid, name, vs):
    vox = fill(voxels(path, vs))
    k = np.array(list(vox))
    lo, hi = k.min(0), k.max(0)
    b = Builder(mid, name, 'hero', os.path.basename(path) + ' (comparison only)', vs * 100)
    g = np.zeros(hi - lo + 1, np.uint8)
    for p, c in vox.items():
        g[tuple(np.array(p) - lo)] = b.color('#%02X%02X%02X' % c, c)
    centre = np.array([(lo[0] + hi[0] + 1) / 2, (lo[1] + hi[1] + 1) / 2, lo[2]])
    b.part('Body', None, g, centre - lo, np.zeros(3))
    return b.m, len(vox), hi - lo + 1


if __name__ == '__main__':
    path, mid, name = sys.argv[1:4]
    vs = float(sys.argv[4]) if len(sys.argv) > 4 else 0.05
    out = sys.argv[5] if len(sys.argv) > 5 else os.path.join(HERE, 'library')
    m, n, size = build(path, mid, name, vs)
    os.makedirs(out, exist_ok=True)
    dst = os.path.join(out, mid + '.cmmodel.json')
    json.dump(m, open(dst, 'w'), separators=(',', ':'))
    print(f'{mid}: {n} voxels, {size[0]} deep x {size[1]} wide x {size[2]} tall -> {dst}')
