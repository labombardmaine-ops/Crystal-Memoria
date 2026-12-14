"""Voxelize a textured mesh .glb (e.g. a Tripo export) into a one-part Workshop model.
Comparison models only; nothing here goes to the game.

  python3 Tools/model_workshop/import_mesh_voxels.py <file.glb> <id> "<Name>" <height_voxels> <voxel_cm> [colours] [out_dir]

The mesh is scaled so it stands <height_voxels> tall. Each triangle's centre picks a colour from the
base-colour texture (quantised to [colours] palette entries, default 40); each voxel takes the colour
most of its triangles show. The surface is then filled solid. glTF is +Y up and faces +Z, so
game (x, y, z) = (Z, -X, Y).
"""
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from import_models import Builder  # noqa: E402
from import_glb_voxels import fill  # noqa: E402


def load(path):
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    bl = struct.unpack('<I', b[off:off + 4])[0]
    data = memoryview(b)[off + 8:off + 8 + bl]

    def view(i):
        bv = j['bufferViews'][i]
        s = bv.get('byteOffset', 0)
        return data[s:s + bv['byteLength']]

    def acc(i):
        a = j['accessors'][i]
        dt = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']]
        nc = {'VEC2': 2, 'VEC3': 3, 'SCALAR': 1}[a['type']]
        arr = np.frombuffer(view(a['bufferView']), dt, a['count'] * nc, a.get('byteOffset', 0))
        return arr.reshape(a['count'], nc) if nc > 1 else arr
    return j, acc, view


def build(path, mid, name, height_vox, voxel_cm, ncol=40):
    j, acc, view = load(path)
    pr = j['meshes'][0]['primitives'][0]
    P = acc(pr['attributes']['POSITION']).astype(np.float32)
    UV = acc(pr['attributes']['TEXCOORD_0']).astype(np.float32)
    I = acc(pr['indices']).reshape(-1, 3)
    tex = j['materials'][pr['material']]['pbrMetallicRoughness']['baseColorTexture']['index']
    img = Image.open(io.BytesIO(bytes(view(j['images'][j['textures'][tex]['source']]['bufferView'])))).convert('RGB')
    q = img.quantize(colors=ncol, method=Image.Quantize.MEDIANCUT)
    pal = np.array(q.getpalette()[:ncol * 3]).reshape(-1, 3)
    qa = np.array(q)
    H, W = qa.shape

    lo, hi = P.min(0), P.max(0)
    scale = height_vox / (hi[1] - lo[1])                  # model units -> voxels
    cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
    votes = {}
    for s in range(0, len(I), 1_000_000):
        t = I[s:s + 1_000_000]
        c = P[t].mean(1)
        uv = UV[t].mean(1)
        px = np.clip((uv[:, 0] % 1) * W, 0, W - 1).astype(int)
        py = np.clip((uv[:, 1] % 1) * H, 0, H - 1).astype(int)
        col = qa[py, px]
        gx = np.floor((c[:, 2] - cz) * scale).astype(int)          # forward
        gy = np.floor(-(c[:, 0] - cx) * scale).astype(int)         # right
        gz = np.minimum(np.floor((c[:, 1] - lo[1]) * scale).astype(int), height_vox - 1)
        key = ((gx + 512) << 20) | ((gy + 512) << 10) | (gz + 512)
        k2 = key.astype(np.int64) * 64 + col
        u, cnt = np.unique(k2, return_counts=True)
        for kk, n in zip(u.tolist(), cnt.tolist()):
            votes[kk] = votes.get(kk, 0) + n
    best = {}
    for kk, n in votes.items():
        key, c = divmod(kk, 64)
        if key not in best or n > best[key][1]:
            best[key] = (c, n)
    vox = {}
    for key, (c, _) in best.items():
        x, y, z = (key >> 20) - 512, ((key >> 10) & 1023) - 512, (key & 1023) - 512
        vox[(x, y, z)] = tuple(int(v) for v in pal[c])
    shell = len(vox)
    vox = fill(vox)

    k = np.array(list(vox))
    vlo, vhi = k.min(0), k.max(0)
    b = Builder(mid, name, 'hero', os.path.basename(path) + ' (comparison only)', voxel_cm)
    g = np.zeros(vhi - vlo + 1, np.uint8)
    for p, c in vox.items():
        g[tuple(np.array(p) - vlo)] = b.color('#%02X%02X%02X' % c, c)
    b.part('Body', None, g, np.array([-vlo[0], -vlo[1], -vlo[2]], float), np.zeros(3))
    return b.m, shell, len(vox), vhi - vlo + 1


if __name__ == '__main__':
    path, mid, name = sys.argv[1:4]
    hv, vcm = int(sys.argv[4]), float(sys.argv[5])
    ncol = int(sys.argv[6]) if len(sys.argv) > 6 else 40
    out = sys.argv[7] if len(sys.argv) > 7 else os.path.join(HERE, 'library')
    m, shell, n, size = build(path, mid, name, hv, vcm, ncol)
    os.makedirs(out, exist_ok=True)
    dst = os.path.join(out, mid + '.cmmodel.json')
    json.dump(m, open(dst, 'w'), separators=(',', ':'))
    print(f'{mid}: {shell} surface / {n} voxels, {size[0]} deep x {size[1]} wide x {size[2]} tall, {len(m["palette"]) - 1} colours -> {dst}')
