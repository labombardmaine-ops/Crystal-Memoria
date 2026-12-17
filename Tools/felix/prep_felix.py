# Felix: rotate to face +x, crop, fill the hollow shell solid, colour the inside from the nearest skin voxel.
import sys, json, numpy as np
sys.path.insert(0, __import__('os').path.dirname(__file__)); import vox
from scipy import ndimage as nd
m = vox.load(sys.argv[1]); g = vox.grid(m['parts'][0])
idx = np.argwhere(g > 0).astype(float)
c = idx[:, :2].mean(0); xy = idx[:, :2] - c
w, v = np.linalg.eigh(np.cov(xy.T)); ax = v[:, 1]
proj = xy @ ax
# head end: the end with the highest voxels
if idx[proj > np.percentile(proj, 90), 2].mean() < idx[proj < np.percentile(proj, 10), 2].mean(): ax = -ax
ang = np.arctan2(ax[1], ax[0]); print('rotate by', -np.degrees(ang))
ca, sa = np.cos(-ang), np.sin(-ang)
R = np.array([[ca, -sa], [sa, ca]])
pts = xy @ R.T
lo = np.floor(pts.min(0)) - 2; hi = np.ceil(pts.max(0)) + 2
NX, NY = int(hi[0] - lo[0]), int(hi[1] - lo[1]); NZ = g.shape[2]
out = np.zeros((NX, NY, NZ), np.uint8)
Rinv = R.T
S = 3  # supersample
for a in range(S):
    for b in range(S):
        tx, ty = np.meshgrid(np.arange(NX) + (a + .5) / S, np.arange(NY) + (b + .5) / S, indexing='ij')
        q = np.stack([tx + lo[0], ty + lo[1]], -1) @ Rinv.T + c
        sx = np.floor(q[..., 0]).astype(int); sy = np.floor(q[..., 1]).astype(int)
        ok = (sx >= 0) & (sy >= 0) & (sx < g.shape[0]) & (sy < g.shape[1])
        src = np.zeros((NX, NY, NZ), np.uint8)
        src[ok] = g[sx[ok], sy[ok], :]
        out = np.where(out == 0, src, out)
shell = out > 0
# solid fill: a voxel is inside when 2 of the 3 axis-slice fills agree
def fill_axis(s, axis):
    r = np.zeros_like(s)
    for k in range(s.shape[axis]):
        sl = [slice(None)] * 3; sl[axis] = k; sl = tuple(sl)
        a = nd.binary_closing(s[sl], iterations=1)
        r[sl] = nd.binary_fill_holes(a)
    return r
votes = fill_axis(shell, 0).astype(int) + fill_axis(shell, 1) + fill_axis(shell, 2)
solid = (votes >= 2) | shell
# inside colour: nearest skin voxel
_, ind = nd.distance_transform_edt(~shell, return_indices=True)
full = np.where(solid, out[ind[0], ind[1], ind[2]], 0).astype(np.uint8)
full[shell] = out[shell]
# crop
nzi = np.argwhere(full > 0); a0 = nzi.min(0); a1 = nzi.max(0) + 1
full = full[a0[0]:a1[0], a0[1]:a1[1], a0[2]:a1[2]]
print('shell', shell.sum(), 'solid', (full > 0).sum(), 'size', full.shape)
np.save(sys.argv[2], full)
json.dump({'palette': m['palette'], 'colorNames': m['colorNames']}, open(sys.argv[2].replace('.npy', '_pal.json'), 'w'))
