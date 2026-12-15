"""Builds the Behemoth Crystal Snapper Workshop model from the Tripo .glb (rigged, 200 voxels long).

    python Tools/model_workshop/behemoth.py <Behemoth Crystal Snapper.glb> <out dir>

Steps: dense texture-coloured voxelization -> solid fill -> split into rig parts -> cm-model file.
After building, the committed file also had the Lab's "Close joint gaps" (model-core op close_joints)
applied, which plugs each bending joint so rigid parts do not crack open in game (travel is the game's step lift and bite lunge in voxels, so plugs cover slides too):
    node -e "const C=require('./Tools/model_workshop/app/model-core.js'),fs=require('fs'),f=process.argv[1],m=C.decode(JSON.parse(fs.readFileSync(f)));C.applyEdit(m,{op:'close_joints',travel:{HipFL:[0,0,12.1],HipFR:[0,0,11.12],HipBL:[0,0,11.12],HipBR:[0,0,12.1],Head:[10,0,0]}});fs.writeFileSync(f,JSON.stringify(C.encode(m)))" <file>
Rig: Body (shell, root) with ShellCrystals; each leg Hip (under the shell) -> Knee -> Foot -> one
part per claw; Tail1..Tail5; Neck1..Neck4 -> Head -> Jaw -> Tongue.
"""
import io, json, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from import_mesh_voxels import load  # noqa: E402
from import_models import Builder  # noqa: E402

L = 200            # voxels nose-to-tail
VOXEL_CM = 2.8     # 200 x 2.8 cm = 5.6 m, the same length as the Giant Crystal Snapper
K = np.ones((3, 3, 3))


def voxelize(path, ncol=48):
    j, acc, view = load(path)
    pr = j['meshes'][0]['primitives'][0]
    P = acc(pr['attributes']['POSITION']).astype(np.float64)
    UV = acc(pr['attributes']['TEXCOORD_0']).astype(np.float64)
    I = acc(pr['indices']).reshape(-1, 3)
    tex = j['materials'][pr['material']]['pbrMetallicRoughness']['baseColorTexture']['index']
    img = Image.open(io.BytesIO(bytes(view(j['images'][j['textures'][tex]['source']]['bufferView'])))).convert('RGB')
    q = img.quantize(colors=ncol, method=Image.Quantize.MEDIANCUT)
    pal = np.array(q.getpalette()[:ncol * 3]).reshape(-1, 3); qa = np.array(q); H, W = qa.shape
    G = np.stack([P[:, 2], -P[:, 0], P[:, 1]], 1)  # glTF -> game: x fwd, y right, z up
    lo, hi = G.min(0), G.max(0)
    s = L / (hi[0] - lo[0]); V = (G - lo) * s
    dims = np.ceil((hi - lo) * s).astype(int) + 1
    votes = np.zeros(tuple(dims) + (ncol,), np.uint16)
    T = V[I]; TU = UV[I]
    e = np.maximum(np.linalg.norm(T[:, 1] - T[:, 0], axis=1), np.maximum(np.linalg.norm(T[:, 2] - T[:, 0], axis=1), np.linalg.norm(T[:, 2] - T[:, 1], axis=1)))
    n = np.clip(np.ceil(e / 0.4).astype(int), 1, 60)
    for k in np.unique(n):
        sel = np.nonzero(n == k)[0]
        a, b = np.meshgrid(np.arange(k + 1), np.arange(k + 1)); m = a + b <= k
        u = a[m] / k; v = b[m] / k; w = 1 - u - v
        for s0 in range(0, len(sel), 20000):
            ss = sel[s0:s0 + 20000]; t = T[ss]; tu = TU[ss]
            pts = (w[None, :, None] * t[:, None, 0] + u[None, :, None] * t[:, None, 1] + v[None, :, None] * t[:, None, 2]).reshape(-1, 3)
            uvs = (w[None, :, None] * tu[:, None, 0] + u[None, :, None] * tu[:, None, 1] + v[None, :, None] * tu[:, None, 2]).reshape(-1, 2)
            vi = np.clip(np.floor(pts).astype(int), 0, dims - 1)
            px = np.clip((uvs[:, 0] % 1) * W, 0, W - 1).astype(int); py = np.clip((uvs[:, 1] % 1) * H, 0, H - 1).astype(int)
            np.add.at(votes, (vi[:, 0], vi[:, 1], vi[:, 2], qa[py, px]), 1)
    surf = votes.sum(-1) > 0
    col = votes.argmax(-1)
    # solid: close small gaps in the scan, then fill the inside
    cl = ndimage.binary_closing(np.pad(surf, 3), K, iterations=2)[3:-3, 3:-3, 3:-3]
    solid = surf | ndimage.binary_fill_holes(cl)
    idx = ndimage.distance_transform_edt(~surf, return_distances=False, return_indices=True)
    return solid, col[tuple(idx)].astype(np.uint8), pal


TAN = [4, 5, 8, 9, 10, 14, 15, 16]      # bone / claw colours in the quantized texture
CYAN = [0, 1, 2, 3, 6, 7]                # crystal colours
MOUTH = 37                               # inside of the mouth


def foot_zone(m, z0):
    z = np.indices(m.shape)[2]
    return m & (z <= z0 + 8)


def column(S, axis, a, b, seed, limit=1500, grow=1.5):
    """A limb's voxels from slice a to slice b along an axis: follow its cross-section while it stands
    apart from the trunk, then carry that outline (leaning the way the limb leans) on to b."""
    Sa = np.moveaxis(S, axis, 0); step = 1 if b >= a else -1
    blobs, cents, prev = {}, [], None
    for k in range(a, b + step, step):
        lb, n = ndimage.label(Sa[k])
        if not n: break
        ids = np.unique(lb[(prev if prev is not None else seed) & (lb > 0)])
        if not len(ids): break
        bl = np.isin(lb, ids)
        areas = [int(v.sum()) for v in blobs.values()]
        if bl.sum() > limit or (len(areas) >= 4 and bl.sum() > grow * max(areas)): break
        blobs[k] = bl; prev = bl
        cents.append((k, *np.argwhere(bl).mean(0)))
    out = np.zeros_like(Sa)
    for k, bl in blobs.items(): out[k] = bl
    last = list(blobs)[-1]
    c = np.array(cents); w = np.abs(c[:, 0] - last) <= 6
    lean = np.polyfit(c[w, 0], c[w, 1:], 1)[0] if w.sum() >= 3 else np.zeros(2)
    base = ndimage.binary_dilation(blobs[last], iterations=1)
    for k in range(last + step, b + step, step):
        sh = np.round(lean * (k - last)).astype(int)
        out[k] = np.roll(base, tuple(sh), (0, 1)) & Sa[k]
    out = np.moveaxis(out, 0, axis)
    # keep only what hangs together with the start
    lb, n = ndimage.label(out, K)
    st = np.take(out, [a], axis); keep = np.unique(np.take(lb, [a], axis)[st])
    return np.isin(lb, keep[keep > 0])


def leg_column(S, dark, z0, z1):
    """The whole leg, not just its dark scales: up from the foot to the hip line under the shell."""
    return column(S, 2, z0, z1, dark[:, :, z0:z0 + 6].any(2))


def segment(S, C, pal):
    """Returns (labels int16 grid, names, joints {name: (parent, [x,y,z] pivot voxel)}, extra tongue voxels)."""
    x, y, z = np.indices(S.shape)
    lum = pal.mean(1)[C]; tan = np.isin(C, TAN) & S; cyan = np.isin(C, CYAN) & S
    lab = np.zeros(S.shape, np.int16); lab[~S] = -1; names = ['Body']; piv = {}
    def put(mask, name, parent, p):
        if name not in names: names.append(name)
        lab[mask & S & (lab == 0)] = names.index(name)
        piv[name] = (parent, np.array(p, float))
    def centre(mask):
        return np.array([x[mask].mean(), y[mask].mean(), z[mask].mean()])

    # ---- legs: the dark scaly columns under the shell, each with its tan claws
    dark = S & (z <= 32) & (lum < 80) & (x > 50) & (x < 160)
    for nm, xs, ys in [('FL', (110, 160), (0, 44)), ('FR', (110, 160), (58, 200)), ('BL', (50, 100), (0, 44)), ('BR', (50, 100), (58, 200))]:
        m = dark & (x >= xs[0]) & (x < xs[1]) & (y >= ys[0]) & (y < ys[1])
        lb, n = ndimage.label(m, K); sz = ndimage.sum(m, lb, range(1, n + 1)); m = lb == (np.argmax(sz) + 1)
        m = ndimage.binary_closing(m, K, iterations=2)
        m = ndimage.binary_opening(m, K, iterations=2)          # drop thin dark streaks on the belly
        lb, n = ndimage.label(m, K); sz = ndimage.sum(m, lb, range(1, n + 1)); m = lb == (np.argmax(sz) + 1)
        m = (m | (ndimage.binary_dilation(m, K, iterations=2) & (z <= 32) & ~tan)) & S
        z0, z1 = int(z[m].min()), 32
        near = ndimage.binary_dilation(foot_zone(m, z0), K, iterations=7)
        t = tan & (z <= z0 + 4) & near & ~m
        m = leg_column(S, m, z0, z1) & ~t          # the whole leg, not just its dark scales
        lb, n = ndimage.label(t, K); sz = ndimage.sum(t, lb, range(1, n + 1))
        comps = [lb == i + 1 for i in range(n) if sz[i] >= 30]
        for i in range(n):
            if sz[i] < 30: m |= lb == i + 1          # crumbs stay on the foot
        merged = True
        while merged:                                  # pieces of one claw that only just touch
            merged = False
            for i in range(len(comps)):
                for j in range(i + 1, len(comps)):
                    if min(comps[i].sum(), comps[j].sum()) < 50 and np.linalg.norm(centre(comps[i])[:2] - centre(comps[j])[:2]) < 4.5:
                        comps[i] = comps[i] | comps[j]; del comps[j]; merged = True; break
                if merged: break
        claws = []
        for c in comps:
            k = int(round(c.sum() / 58))
            if k < 2: claws.append(c); continue
            idx = np.argwhere(c); pts = idx.astype(float); mu = pts.mean(0)
            _, _, vt = np.linalg.svd(pts[:, :2] - mu[:2]); u = (pts[:, :2] - mu[:2]) @ vt[0]
            edges = np.quantile(u, np.linspace(0, 1, k + 1)); edges[-1] += 1
            for q in range(k):
                sel = idx[(u >= edges[q]) & (u < edges[q + 1])]
                cc = np.zeros_like(c); cc[sel[:, 0], sel[:, 1], sel[:, 2]] = True; claws.append(cc)
        hk = z0 + 0.62 * (z1 - z0); kf = z0 + 0.28 * (z1 - z0)
        hip, knee, foot = m & (z >= hk), m & (z < hk) & (z >= kf), m & (z < kf)
        top = hip & (z >= z1 - 3)
        P_hip = centre(top if top.any() else hip); P_hip[2] = z1 + 2
        P_knee = centre(m & (abs(z - hk) < 1.5)); P_knee[2] = hk
        P_foot = centre(m & (abs(z - kf) < 1.5)); P_foot[2] = kf
        fc = centre(foot)
        claws.sort(key=lambda c: np.arctan2(*(centre(c)[:2] - fc[:2])[::-1]))

        for k, c in enumerate(claws):
            pts = np.argwhere(c); dd = np.linalg.norm(pts[:, :2] - fc[:2], axis=1)
            root = pts[np.argmin(dd)].astype(float); root[2] = max(root[2], z0 + 1)
            put(c, f'Claw{nm}{k + 1}', f'Foot{nm}', root)
        put(hip, f'Hip{nm}', 'Body', P_hip)
        put(knee, f'Knee{nm}', f'Hip{nm}', P_knee)
        put(foot, f'Foot{nm}', f'Knee{nm}', P_foot)

    # ---- tail: five segments from the shell to the tip
    cuts = [60, 48, 37, 26, 14, -1]
    tail_root = column(S & (z < 50), 0, 40, 60, (np.indices(S.shape[1:])[1] < 50) & S[40])  # where the tail runs into the shell
    prev = 'Body'
    for i in range(5):
        a, b = cuts[i + 1], cuts[i]
        seg = S & (x > a) & (x <= b) & (lab == 0) & (tail_root if i == 0 else True)
        rim = seg & (x >= b - 2)
        p = centre(rim if rim.any() else seg); p[0] = b + 0.5
        put(seg, f'Tail{i + 1}', prev, p); prev = f'Tail{i + 1}'

    # ---- neck, head, jaw, tongue
    region = S & (lab == 0) & (x >= 148) & (z >= 20) & (y >= 14) & (y <= 62) & ~((x < 156) & (z > 62))
    ncuts = [148, 153, 158, 163, 168]
    stalk = column(region, 0, 168, 148, region[168], limit=1050)        # the neck stalk, not the chest around it
    root = (x < 153) & ndimage.binary_dilation(stalk & (x < 153), np.ones((1, 5, 5)))   # a little wider where it meets the shell
    region = region & ((x >= 168) | stalk | root)
    prev = 'Body'
    for i in range(4):
        a, b = ncuts[i], ncuts[i + 1]
        seg = region & (x >= a) & (x < b)
        rim = seg & (x <= a + 1)
        p = centre(rim); p[0] = a
        put(seg, f'Neck{i + 1}', prev, p); prev = f'Neck{i + 1}'
    head = region & (x >= 168)
    hinge_z = 43
    jaw = head & (z < hinge_z)
    hz = head & (x <= 171) & (abs(z - hinge_z) < 2)
    P_head = centre(region & (x >= 166) & (x < 170)); P_head[0] = 168
    P_jaw = centre(hz if hz.any() else jaw); P_jaw[0] = 169; P_jaw[2] = hinge_z
    # tongue: the dark floor of the mouth, raised two voxels into a tongue shape
    floor = jaw & (C == MOUTH)
    topz = np.where(jaw.any(2), np.argmax(np.cumsum(jaw, 2) == jaw.sum(2, keepdims=True), 2), -1)
    cols = np.argwhere(floor.any(2))
    tongue = np.zeros_like(S); extra = []
    ys = cols[:, 1]; ymid = np.median(ys); yhalf = max(3, (ys.max() - ys.min()) * 0.3)
    for cx, cy in cols:
        if cx < 172 or cx > 188 or abs(cy - ymid) > yhalf * (1 - 0.5 * (cx - 172) / 16): continue
        tz = topz[cx, cy]
        if tz < 0 or C[cx, cy, tz] != MOUTH: continue
        tongue[cx, cy, tz] = True
        for dz in (1, 2):
            if tz + dz < S.shape[2] and not S[cx, cy, tz + dz] and tz + dz < hinge_z - 1:
                extra.append((cx, cy, tz + dz))
    tp = np.argwhere(tongue)
    P_tongue = tp[tp[:, 0] == tp[:, 0].min()].mean(0); P_tongue[0] -= 0.5
    put(tongue, 'Tongue', 'Jaw', P_tongue)
    put(jaw, 'Jaw', 'Head', P_jaw)
    put(head, 'Head', 'Neck4', P_head)

    # ---- glowing crystals on the shell
    cr = cyan & (z >= 48) & (x >= 56) & (x <= 160) & (lab == 0)
    lb, n = ndimage.label(cr, K); sz = ndimage.sum(cr, lb, range(1, n + 1))
    cr = np.isin(lb, 1 + np.nonzero(sz >= 60)[0])               # the crystals themselves, not cyan specks in the shell texture
    put(cr, 'ShellCrystals', 'Body', centre(S & (z >= 48) & (x >= 56) & (x <= 160)))
    # stray crumbs cut off from their part join whichever part they touch most
    for i, n in enumerate(names):
        if n in ('ShellCrystals', 'Tongue'): continue
        m = lab == i; lb, k = ndimage.label(m, K)
        if k < 2: continue
        sz = ndimage.sum(m, lb, range(1, k + 1)); big = np.argmax(sz) + 1
        for j in range(1, k + 1):
            if j == big: continue
            c = lb == j; ring = ndimage.binary_dilation(c, K) & ~c & (lab >= 0) & (lab != i)
            if ring.any(): lab[c] = np.bincount(lab[ring]).argmax()
    piv['Body'] = (None, centre(S & (lab == 0)))
    return lab, names, piv, extra


def build(S, C, pal):
    lab, names, piv, extra = segment(S, C, pal)
    if os.environ.get('BEH_DEBUG'): np.savez_compressed(os.environ['BEH_DEBUG'], lab=lab, names=np.array(names))
    xs, ys = np.nonzero(S.any(2))
    origin = np.array([(xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2, 0.0])
    b = Builder('behemoth-snapper', 'Behemoth Crystal Snapper', 'boss', 'Behemoth Crystal Snapper.glb (Tripo), voxelized 200 long', VOXEL_CM)
    cidx = {}
    def ci(c):
        if c not in cidx: cidx[c] = b.color('#%02X%02X%02X' % tuple(pal[c]), pal[c])
        return cidx[c]
    tongue_col = b.color('Tongue', [132, 66, 70])
    ex = {}
    for p in extra: ex.setdefault('Tongue', []).append(p)
    absP = {}
    order = ['Body'] + [n for n in names if n != 'Body']
    # parents before children
    done, seq = set(), []
    while len(seq) < len(order):
        for n in order:
            par = piv[n][0]
            if n not in done and (par is None or par in done): seq.append(n); done.add(n)
    counts = {}
    for n in seq:
        par, P = piv[n]
        pts = np.argwhere(lab == names.index(n))
        more = np.array(ex.get(n, []), int).reshape(-1, 3)
        allp = np.concatenate([pts, more]) if len(more) else pts
        lo = allp.min(0); hi = allp.max(0)
        g = np.zeros(hi - lo + 1, np.uint8)
        q = pts - lo
        lut = np.zeros(256, np.uint8)
        for c in np.unique(C[pts[:, 0], pts[:, 1], pts[:, 2]]): lut[c] = ci(int(c))
        g[q[:, 0], q[:, 1], q[:, 2]] = lut[C[pts[:, 0], pts[:, 1], pts[:, 2]]]
        if len(more): g[more[:, 0] - lo[0], more[:, 1] - lo[1], more[:, 2] - lo[2]] = tongue_col
        Pm = P - origin
        absP[n] = Pm
        off = Pm - (absP[par] if par else 0)
        b.part(n, par, g, P - lo, off, glow=(n == 'ShellCrystals'))
        counts[n] = len(allp)
    # soft skin at the bending joints (cm, model space)
    R = {'Hip': 4, 'Knee': 3.5, 'Foot': 3, 'Tail': 4, 'Neck': 4, 'Head': 4}
    for n in seq:
        par = piv[n][0]
        if not par: continue
        key = next((k for k in R if n.startswith(k)), None)
        if key is None: continue
        b.m['joints'].append({'a': par, 'b': n, 'at': [round(float(v) * VOXEL_CM, 2) for v in absP[n]], 'r': round(R[key] * VOXEL_CM, 2), 'mode': 'p'})
    claw_dir = {}
    for n in seq:
        if n.startswith('Claw'):
            pts = np.argwhere(lab == names.index(n)).astype(float)
            d = pts.mean(0)[:2] - piv[n][1][:2]; d /= (np.linalg.norm(d) or 1)
            claw_dir[n] = d
    b.m['animations'] = animations(seq, claw_dir)
    return b.m, counts


def f(v):
    return ('%.2f' % v).rstrip('0').rstrip('.')


def animations(parts, claw_dir):
    W = 2 * np.pi / 2.6   # walk: 2.6 s per stride
    ph = {'FL': 0.0, 'BR': 0.0, 'FR': np.pi, 'BL': np.pi}
    walk = {'_root': {'z': f'abs(sin(t * {f(W)})) * 3', 'roll': f'sin(t * {f(W)}) * 1.5'},
            'Body': {'pitch': f'sin(t * {f(2 * W)}) * 0.8'}}
    for leg, o in ph.items():
        s = f'sin(t * {f(W)} + {f(o)})'; lift = f'max(0, cos(t * {f(W)} + {f(o)}))'
        side = -1 if leg.endswith('L') else 1
        walk[f'Hip{leg}'] = {'pitch': f'{s} * 18', 'roll': f'{lift} * {f(-8 * side)}'}
        walk[f'Knee{leg}'] = {'pitch': f'-{lift} * 30'}
        walk[f'Foot{leg}'] = {'pitch': f'-{s} * 12 + {lift} * 22'}
    for n, d in claw_dir.items():
        leg = n[4:6]; o = ph[leg]
        curl = f'(max(0, cos(t * {f(W)} + {f(o)})) * 34 - 6)'
        walk[n] = {'pitch': f'-{curl} * {f(d[0])}', 'roll': f'{curl} * {f(d[1])}'}
    for i in range(1, 6):
        walk[f'Tail{i}'] = {'yaw': f'sin(t * {f(W)} - {f(0.6 * i)}) * {f(3 + 1.5 * i)}'}
    for i in range(1, 5):
        walk[f'Neck{i}'] = {'yaw': f'sin(t * {f(W)} + {f(0.5 * i)}) * 2', 'pitch': f'sin(t * {f(2 * W)}) * 1'}

    # Roar: rear the neck back, open the jaw wide, tongue lifts and curls, then a shaking roar
    ramp = 'smooth(t / 0.7)'; hold = '(t < 2.6 ? 1 : 1 - smooth((t - 2.6) / 0.8))'
    shake = 'sin(t * 38) * (t > 0.7 && t < 2.6 ? 1 : 0)'
    roar = {'_root': {'x': f'-6 * {ramp} * {hold}'},
            'Body': {'pitch': f'5 * {ramp} * {hold}'},
            'Jaw': {'pitch': f'-(38 * {ramp} * {hold} + {shake} * 3)'},
            'Tongue': {'pitch': f'(14 * {ramp} * {hold}) + {shake} * 4', 'x': f'2 * {ramp} * {hold}'},
            'Head': {'pitch': f'8 * {ramp} * {hold} + {shake} * 1.5', 'yaw': f'{shake} * 1.5'}}
    for i in range(1, 5):
        roar[f'Neck{i}'] = {'pitch': f'{f(2 + i)} * {ramp} * {hold}', 'yaw': f'sin(t * 3) * {f(1.5 * i)} * {ramp} * {hold}'}
    for i in range(1, 6):
        roar[f'Tail{i}'] = {'yaw': f'sin(t * 6 - {f(0.7 * i)}) * {f(2 + i)} * {ramp} * {hold}', 'pitch': f'{f(2 * i)} * {ramp} * {hold}'}
    for leg in ph:
        roar[f'Hip{leg}'] = {'pitch': f'{"-" if leg[0] == "F" else ""}6 * {ramp} * {hold}'}
    for n in claw_dir:
        roar[n] = {'pitch': f'{f(12 * claw_dir[n][0])} * {ramp} * {hold}', 'roll': f'{f(-12 * claw_dir[n][1])} * {ramp} * {hold}'}

    idle = {'_root': {'z': 'sin(t * 1.6) * 0.8'},
            'Jaw': {'pitch': '-(3 + 3 * max(0, sin(t * 0.8)))'},
            'Tongue': {'pitch': 'sin(t * 1.3) * 4'},
            'Head': {'yaw': 'sin(t * 0.5) * 6', 'pitch': 'sin(t * 0.7) * 2'}}
    for i in range(1, 5):
        idle[f'Neck{i}'] = {'yaw': f'sin(t * 0.5 - {f(0.3 * i)}) * 2.5'}
    for i in range(1, 6):
        idle[f'Tail{i}'] = {'yaw': f'sin(t * 0.9 - {f(0.5 * i)}) * {f(1 + i)}'}

    test = {}   # Joint test: every joint bends in turn so each hinge can be checked up close
    groups = [['HipFL', 'HipFR', 'HipBL', 'HipBR'], ['KneeFL', 'KneeFR', 'KneeBL', 'KneeBR'], ['FootFL', 'FootFR', 'FootBL', 'FootBR'],
              [n for n in parts if n.startswith('Claw')], [f'Tail{i}' for i in range(1, 6)], [f'Neck{i}' for i in range(1, 5)], ['Head'], ['Jaw'], ['Tongue']]
    for k, g in enumerate(groups):
        env = f'max(0, sin((t - {k}) * PI)) * (t >= {k} && t < {k + 1} ? 1 : 0)'
        for n in g:
            if n.startswith('Claw'):
                d = claw_dir[n]; test[n] = {'pitch': f'-{env} * {f(35 * d[0])}', 'roll': f'{env} * {f(35 * d[1])}'}
            elif n.startswith('Tail') or n.startswith('Neck'):
                test[n] = {'yaw': f'{env} * 12'}
            elif n == 'Jaw':
                test[n] = {'pitch': f'-{env} * 40'}
            elif n.startswith('Knee'):
                test[n] = {'pitch': f'-{env} * 35'}
            else:
                test[n] = {'pitch': f'{env} * 25'}
    return {'Walk': {'duration': 2.6, 'loop': True, 'tracks': walk},
            'Roar': {'duration': 3.6, 'loop': True, 'tracks': roar},
            'Idle': {'duration': 12.566, 'loop': True, 'tracks': idle},
            'Joint test': {'duration': float(len(groups)), 'loop': True, 'tracks': test}}


if __name__ == '__main__':
    src, out = sys.argv[1], sys.argv[2]
    cache = os.environ.get('BEH_CACHE')
    if cache and os.path.exists(cache):
        d = np.load(cache); S, C, pal = d['solid'], d['col'], d['pal']
    else:
        S, C, pal = voxelize(src)
        if cache: np.savez_compressed(cache, solid=S, col=C, pal=pal)
    m, counts = build(S, C, pal)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, 'behemoth-snapper.cmmodel.json')
    json.dump(m, open(path, 'w'), separators=(',', ':'))
    print(path, os.path.getsize(path), 'bytes,', len(m['parts']), 'parts,', sum(counts.values()), 'voxels')
    for n, c in counts.items(): print(f'  {n:16s} {c}')
