# Felix (solid, facing +x) -> rigid-part rig with the puppy's bone names, so puppy moves play on Felix.
import sys, json, numpy as np
sys.path.insert(0, __import__('os').path.dirname(__file__)); import vox
from scipy import ndimage as nd
g = np.load(sys.argv[1]); meta = json.load(open(sys.argv[1].replace('.npy', '_pal.json')))
pal = [list(map(int, c)) for c in meta['palette']]; names = list(meta['colorNames'])
NX, NY, NZ = g.shape
X, Y, Z = np.meshgrid(np.arange(NX) + .5, np.arange(NY) + .5, np.arange(NZ) + .5, indexing='ij')
solid = g > 0
lab = np.full(g.shape, 'Body', dtype=object)
YC = 34.5
P = {  # pivots in global voxel coords (x forward, y right, z up)
    'Root': (112, YC, 0), 'Body': (78, YC, 72), 'Head': (184, YC, 112), 'Jaw': (201, YC, 103), 'Tongue': (206, YC, 102),
    'Eyes': (206, YC, 125), 'EarL': (187, 15, 133), 'EarR': (187, 54, 133),
    'LegFL': (162, 18, YC and 70), 'LegFR': (162, 52, 70), 'LegBL': (72, 20, 76), 'LegBR': (72, 50, 76), 'Tail': (47, YC, 95),
}
PARENT = {'Root': None, 'Body': 'Root', 'Head': 'Body', 'Jaw': 'Head', 'Tongue': 'Jaw', 'Eyes': 'Head', 'EarL': 'Head', 'EarR': 'Head',
          'LegFL': 'Body', 'LegFR': 'Body', 'LegBL': 'Body', 'LegBR': 'Body', 'Tail': 'Body'}
# Legs: the voxels on the leg's side inside a disc round the shoulder/hip axis, and the strip below it.
# Pitching a leg slides the disc's edge along itself, so the seam stays closed.
def leg(name, rc, side):
    px, _, pz = P[name]
    inside = ((X - px) ** 2 + (Z - pz) ** 2 < rc * rc) | ((np.abs(X - px) < rc) & (Z < pz))
    return inside & side
lab[leg('LegFL', 18, Y < 31)] = 'LegFL'; lab[leg('LegFR', 18, Y > 38)] = 'LegFR'
lab[leg('LegBL', 19, Y < 33)] = 'LegBL'; lab[leg('LegBR', 19, Y > 36)] = 'LegBR'
# Everything near the floor is leg: nearest leg by connected piece
low = solid & (Z < 44)
cc, n = nd.label(low)
for k in range(1, n + 1):
    m = cc == k; cx, cy = X[m].mean(), Y[m].mean()
    best = min(('LegFL', 'LegFR', 'LegBL', 'LegBR'), key=lambda b: (cx - P[b][0]) ** 2 + (cy - P[b][1]) ** 2)
    lab[m] = best
# Tail
lab[(X < 47) & (Z > 80)] = 'Tail'
# Head: in front of the slanted neck line (just ahead of the bandana)
head = 36 * (X - 176) + 17 * (Z - 130) > 0
head &= Z > 86
rgb0 = np.array(pal, float)
blue = (rgb0[:, 2] > rgb0[:, 0] + 25)[g]
lab[head & solid & ~blue] = 'Head'
head &= ~blue
# Ears: above the skull at the sides, and anything above the forehead
ear = head & (((Z >= 133) & ((Y < 22) | (Y > 47))) | (Z >= 139) | ((Z >= 118) & (X <= 193) & ((Y < 12) | (Y > 57))))
lab[ear & (Y < YC)] = 'EarL'; lab[ear & (Y >= YC)] = 'EarR'
# Jaw: below the mouth line, front of the mouth corner
jaw = head & (X >= 199) & (Z <= 103 - np.maximum(0, X - 205) * 0.15)
lab[jaw & solid] = 'Jaw'
# Tongue: the red voxels of the jaw's top
rgb = np.array(pal, float)
red = (rgb[:, 0] > rgb[:, 2] + 35) & (rgb[:, 0] > rgb[:, 1] + 30) & (rgb[:, 0] > 60)
isred = red[g] & solid
tongue = (lab == 'Jaw') & isred & (Z > 98)
lab[tongue] = 'Tongue'
# Eyes: dark or reddish voxels on the face surface around each eye
lum = rgb @ [0.3, 0.59, 0.11]
dark = (lum < 95) | red
surf = solid & ~nd.binary_erosion(solid)
eyebox = (X >= 199) & (X <= 213) & (Z >= 119) & (Z <= 131) & (((Y >= 16) & (Y <= 30)) | ((Y >= 39) & (Y <= 54)))
eyes = eyebox & surf & dark[g] & (lab == 'Head')
eyes = nd.binary_opening(eyes, structure=np.ones((1, 2, 2))) | (eyes & nd.binary_dilation(nd.binary_opening(eyes, structure=np.ones((1, 2, 2))), iterations=1))
print('eye voxels', eyes.sum())
# Lid colour under the eyes: the commonest light face colour around them
ring = nd.binary_dilation(eyes, iterations=3) & ~eyes & surf & (lab == 'Head')
vals, cnt = np.unique(g[ring], return_counts=True); lid = int(vals[np.argmax(cnt)])
print('lid', names[lid])
# Eyes part: the eye voxels, one voxel proud of the face (outwards in y); the head keeps lid colour there
eyepart = np.zeros_like(g)
for (i, j, k) in np.argwhere(eyes):
    jj = j - 1 if j < YC else j + 1
    eyepart[i, jj, k] = g[i, j, k]
gh = g.copy(); gh[eyes] = lid
F = int(sys.argv[3]) if len(sys.argv) > 3 else 2   # output voxel size in cm (1 = the Lab's full detail)
order = ['Root', 'Body', 'Head', 'Jaw', 'Tongue', 'Eyes', 'EarL', 'EarR', 'LegFL', 'LegFR', 'LegBL', 'LegBR', 'Tail']
L = np.full(g.shape, -1, np.int16); C = np.where(solid, gh, 0).astype(np.uint8)
for i, nm in enumerate(order):
    if nm not in ('Root', 'Eyes'): L[solid & (lab == nm)] = i
ep = eyepart > 0; L[ep] = order.index('Eyes'); C[ep] = eyepart[ep]
# down-sample: each FxFxF block takes its commonest part (when at least 3/8 of it is filled) and that part's commonest colour
pad = [(0, (-n) % F) for n in g.shape]
L = np.pad(L, pad, constant_values=-1); C = np.pad(C, pad)
bx, by, bz = [n // F for n in L.shape]
Lb = L.reshape(bx, F, by, F, bz, F).transpose(0, 2, 4, 1, 3, 5).reshape(bx, by, bz, F ** 3)
Cb = C.reshape(bx, F, by, F, bz, F).transpose(0, 2, 4, 1, 3, 5).reshape(bx, by, bz, F ** 3)
nl = len(order)
cnt = np.stack([(Lb == i).sum(-1) for i in range(nl)], -1)
filled = (Lb >= 0).sum(-1)
eyes_i = order.index('Eyes')
best = cnt.argmax(-1)
best = np.where(cnt[..., eyes_i] > 0, eyes_i, best)     # keep the tiny eyes
keep = (filled * 8 >= 3 * F ** 3) | (cnt[..., eyes_i] > 0)
OL = np.where(keep, best, -1)
OC = np.zeros(OL.shape, np.uint8)
for idx in np.argwhere(keep):
    i, j, k = idx; cs = Cb[i, j, k][Lb[i, j, k] == OL[i, j, k]]
    v, c = np.unique(cs, return_counts=True); OC[i, j, k] = v[np.argmax(c)]
parts = []; counts = {}
for i, nm in enumerate(order):
    piv = np.array(P[nm], float) / F
    par = PARENT[nm]; off = piv - np.array(P[par], float) / F if par else piv * 0
    if nm == 'Root':
        sub = np.zeros((1, 1, 1), np.uint8); a0 = np.floor(piv)
    else:
        m = OL == i; idx = np.argwhere(m); a0 = idx.min(0); a1 = idx.max(0) + 1
        sub = np.where(m, OC, 0)[a0[0]:a1[0], a0[1]:a1[1], a0[2]:a1[2]].astype(np.uint8)
    counts[nm] = int((sub > 0).sum())
    parts.append({'name': nm, 'parent': par, 'size': [int(v) for v in sub.shape], 'pivot': [round(float(v), 3) for v in piv - a0],
                  'offset': [round(float(v), 3) for v in off], 'scale': [1, 1, 1], 'hidden': False, 'glow': False, 'voxels': vox.rle(sub)})
print(counts)
model = {'format': 'cm-model', 'version': 1, 'id': 'felix-rig', 'name': 'Felix Rig (rigid parts)', 'kind': 'pet',
         'source': 'Model Lab: Felix 3d Voxel Model v31 (Felix 3d Voxel Model.glb), turned to face +x, filled solid, cut into the puppy\'s bones by Tools/felix/rig_felix.py',
         'voxelSize': F, 'units': 'pivot/offset in %d cm voxels' % F, 'palette': pal, 'colorNames': names, 'parts': parts, 'gear': [], 'joints': [], 'animations': {},
         'notes': 'Same bone names as the puppy rig (Body, Head, Jaw, Tongue, Eyes, EarL/R, LegFL/FR/BL/BR, Tail) so puppy moves play on Felix. Faces +x. The bandana stays on Body. The tongue shows at rest (Felix\'s mouth is open in the model).'}
json.dump(model, open(sys.argv[2], 'w'), separators=(',', ':'))
np.save(sys.argv[2] + '.labels.npy', OL)
