"""The hero's puppy (v0.8.0): a small corgi-like pup in the game's voxel style.

Builds the rigid voxel parts (3 cm voxels like the hero's body, scaled by 0.85 in game like him)
and writes them in the cm-model format used by the hero's rig export:

    Tools/puppy/PuppyRig.cmmodel.json   for the Animation Studio
    Content/Models/Puppy.cmmodel.json    what the game loads (ACMPuppy), same content

    python Tools/puppy/gen_puppy.py

Bones (BodyRoot space: X forward, Y right, Z up; feet on the ground at Z = 0; cm at 100 %):

    Root   -            (0, 0, 0)       clip track "_root"
    Body   Root         (-15, 0, 21)    hip pivot: pitch + lifts the front (sitting)
    Head   Body         (+30, 0, +10.5) neck: pitch + lifts the nose, yaw + turns right
    Eyes   Head         eye line        scale sz toward 0 to shut them (Sleep)
    EarL / EarR  Head   ear bases       pitch + lays an ear back, roll + tips it toward -Y
    LegFL / LegFR / LegBL / LegBR  Body hips and shoulders, 18 cm legs: pitch + swings forward
    Tail   Body         base on the rump: roll wags it (the game adds the wag), pitch + lays it back
    Jaw    Head         top-back edge of the snout's bottom row: pitch - opens the mouth
                        (about -25 for a pant, -40 for a bark or a yawn)
    Tongue Jaw          rooted at the back, on the jaw; hidden at rest (a "show" key brings it
                        out): pitch - lets it hang over the lip, sx above 1 sticks it out

Mouth (v0.7.8, spec "cm-puppy-mouth" v1): the snout's bottom row is the Jaw part; the cells above
it are dark (MouthDark), the roof of the mouth seen when the jaw drops.

Rest rotations are all zero; clip channels are relative to the rest pose.
"""
import base64
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
OUT_TOOLS = os.path.join(HERE, 'PuppyRig.cmmodel.json')
OUT_GAME = os.path.join(ROOT, 'Content', 'Models', 'Puppy.cmmodel.json')

V = 3.0  # cm per voxel at 100 % scale

PALETTE = [
    (0, 0, 0),
    (214, 128, 54),    # 1 fur: orange-tan
    (186, 102, 38),    # 2 fur shade
    (236, 162, 86),    # 3 fur highlight
    (250, 244, 232),   # 4 white
    (226, 216, 200),   # 5 white shade
    (34, 24, 24),      # 6 nose and eyes
    (255, 255, 255),   # 7 eye glint
    (238, 158, 148),   # 8 ear inside
    (226, 98, 112),    # 9 tongue
    (120, 40, 48),     # 10 inside of the mouth
]
NAMES = ['', 'Fur', 'FurShade', 'FurLight', 'White', 'WhiteShade', 'Black', 'Glint', 'EarInside', 'Tongue', 'MouthDark']
FUR, SHADE, LIGHT, WHITE, WSHADE, BLACK, GLINT, PINK, TONGUE, MOUTH = range(1, 11)


def jaw():
    """The snout's bottom row, cut from the head: white, the shaded chin, the old tongue tip."""
    g = grid(4, 4, 1)
    g[0:2, :, 0] = WHITE
    g[2, :, 0] = WSHADE
    g[2, 1:3, 0] = TONGUE
    g[3, :, 0] = WSHADE
    # The middle of the jaw behind the old tongue tip is the floor of the mouth: dark red, so an
    # open mouth reads as a mouth from the game's camera above. Shut, the head covers its top and
    # its sides touch other jaw cells, so only its underside could show (from below).
    g[0:2, 1:3, 0] = MOUTH
    return g


def tongue():
    g = grid(4, 2, 1)
    g[:, :, :] = TONGUE
    return g


def grid(x, y, z):
    return np.zeros((x, y, z), np.uint8)


def body():
    g = grid(16, 10, 8)
    g[:, :, :] = FUR
    g[:, :, 0:2] = SHADE                    # darker flanks low down
    g[:, :, 7] = FUR
    # Round the long edges and the corners a little.
    for x in range(16):
        for (y, z) in ((0, 0), (9, 0), (0, 7), (9, 7)):
            g[x, y, z] = 0
    for (x, y) in ((0, 0), (0, 9), (15, 0), (15, 9)):
        g[x, y, :] = 0
    for (x, z) in ((0, 7), (15, 7), (0, 0), (15, 0)):
        g[x, 1:9, z] = 0
    # White belly, chest and bib.
    g[4:15, 2:8, 0] = WHITE
    g[12:16, 1:9, 0:5] = np.where(g[12:16, 1:9, 0:5] > 0, WHITE, 0)
    g[15, 2:8, 1:6] = WHITE
    g[14, 1:9, 5] = np.where(g[14, 1:9, 5] > 0, WSHADE, 0)
    # A lighter saddle stripe along the back.
    g[2:14, 3:7, 7] = LIGHT
    return g


def leg(front):
    g = grid(3, 3, 6)
    g[:, :, :] = FUR
    g[:, :, 0:2] = WHITE                    # white socks
    g[2, :, 0] = WSHADE                     # toes
    if front:
        g[:, :, 2] = WHITE
    g[0, :, 3:] = SHADE                     # back of the leg in shade
    return g


def head():
    g = grid(11, 10, 9)
    # Skull, rounded.
    g[0:8, :, :] = FUR
    for (y, z) in ((0, 0), (9, 0), (0, 8), (9, 8)):
        g[0:8, y, z] = 0
    for (x, z) in ((0, 8), (0, 0)):
        g[x, :, z] = 0
    g[0, 0, :] = 0; g[0, 9, :] = 0
    g[1:7, 2:8, 8] = LIGHT                  # sunny top of the head
    # White blaze up the forehead and the white cheeks and muzzle.
    g[6:8, 4:6, 3:9] = WHITE
    g[7, 1:9, 0:4] = WHITE
    g[6, 1:9, 0:2] = WHITE
    g[7, 0, 0:3] = WHITE; g[7, 9, 0:3] = WHITE
    # Snout: three voxels out, white, a black nose on the tip, a little pink tongue.
    g[8:11, 3:7, 0:4] = WHITE
    g[8:11, 3, 3] = 0; g[8:11, 6, 3] = 0     # rounder top
    g[10, 4:6, 2:4] = BLACK                 # nose
    g[10, 3, 3] = 0; g[10, 6, 3] = 0
    g[9:11, 3:7, 0] = WSHADE                # chin
    g[9, 4:6, 0] = TONGUE
    return g


def eyes():
    """The eyes sit in the face (head x = 7); the head keeps fur behind them."""
    g = grid(1, 10, 2)
    g[0, 2:4, :] = BLACK
    g[0, 6:8, :] = BLACK
    g[0, 3, 1] = GLINT
    g[0, 6, 1] = GLINT
    return g


def ear(left):
    """Pointed, tipped outward a little; pink inside on the front face."""
    g = grid(2, 3, 5)
    out = 0 if left else 2                  # the side away from the head's middle
    inn = 2 if left else 0
    g[:, :, 0:2] = FUR
    g[:, :, 2:4] = FUR
    g[:, inn, 2:4] = 0
    g[:, :, 4] = 0
    g[:, out, 4] = FUR
    g[1, 1, 0:3] = PINK
    g[0, :, 3:5] = np.where(g[0, :, 3:5] > 0, SHADE, 0)
    return g


def tail():
    g = grid(3, 3, 4)
    g[:, :, 0:2] = FUR
    g[0:2, :, 2] = FUR
    g[0:2, 0:2, 3] = LIGHT
    g[1, 1, 3] = WHITE
    g[0, 2, 3] = LIGHT
    return g


# name, parent, grid, pivot (voxels, in the grid), joint position (cm, BodyRoot space at rest)
HIP = np.array([-15.0, 0.0, 21.0])


def parts():
    b = body()
    bp = np.array([3.5, 5.0, 2.0])          # the hip, low at the rump
    hp = np.array([2.0, 5.0, 1.0])          # the neck, at the back of the head's underside
    head_at = HIP + (np.array([13.5, 5.0, 5.5]) - bp) * V
    e = eyes()
    ep = np.array([0.0, 5.0, 1.0])          # eye line: shuts by scaling Z toward it
    eyes_at = head_at + (np.array([7.0, 5.0, 5.0]) - hp) * V
    h = head()
    # Make room for the eyes (they are their own part) with fur behind them.
    h[7, 2:4, 4:6] = 0; h[7, 6:8, 4:6] = 0
    h[6, 2:4, 4:6] = FUR; h[6, 6:8, 4:6] = FUR
    # The mouth: the bottom row of the snout becomes the Jaw; the roof above it goes dark.
    h[7:11, 3:7, 0] = 0
    h[8:10, 4:6, 1] = MOUTH
    jaw_piv = np.array([0.0, 2.0, 1.0])
    jaw_at = head_at + (np.array([7.0, 5.0, 1.0]) - hp) * V
    tongue_at = jaw_at + np.array([1.0, 0.0, 0.05]) * V
    leg_f, leg_b = leg(True), leg(False)
    lp = np.array([1.5, 1.5, 6.0])          # top of the leg
    def leg_at(x, y):
        return HIP + (np.array([x, y, 1.0]) - bp) * V
    ep_l, ep_r = ear(True), ear(False)
    erp = np.array([1.0, 1.5, 0.0])
    tp = np.array([1.5, 1.5, 0.0])
    return [
        ('Body', 'Root', b, bp, HIP),
        ('Head', 'Body', h, hp, head_at),
        ('Eyes', 'Head', e, ep, eyes_at),
        ('EarL', 'Head', ep_l, erp, head_at + (np.array([3.5, 1.5, 9.0]) - hp) * V),
        ('EarR', 'Head', ep_r, erp, head_at + (np.array([3.5, 8.5, 9.0]) - hp) * V),
        ('LegFL', 'Body', leg_f, lp, leg_at(12.5, 2.5)),
        ('LegFR', 'Body', leg_f, lp, leg_at(12.5, 7.5)),
        ('LegBL', 'Body', leg_b, lp, leg_at(2.5, 2.5)),
        ('LegBR', 'Body', leg_b, lp, leg_at(2.5, 7.5)),
        ('Tail', 'Body', tail(), tp, HIP + (np.array([0.5, 5.0, 7.5]) - bp) * V),
        ('Jaw', 'Head', jaw(), jaw_piv, jaw_at),
        ('Tongue', 'Jaw', tongue(), np.array([0.0, 1.0, 0.0]), tongue_at),
    ]


HIDDEN = {'Tongue'}


def rle(g):
    flat = g.transpose(2, 1, 0).reshape(-1)  # z, y, x order (x fastest)
    out = bytearray()
    i, n = 0, len(flat)
    while i < n:
        v = flat[i]
        j = i
        while j < n and flat[j] == v and j - i < 255:
            j += 1
        out += bytes((j - i, int(v)))
        i = j
    return base64.b64encode(bytes(out)).decode()


def unrle(p):
    sx, sy, sz = p['size']
    b = base64.b64decode(p['voxels'])
    out = np.zeros(sx * sy * sz, np.uint8)
    k = 0
    for i in range(0, len(b) - 1, 2):
        out[k:k + b[i]] = b[i + 1]
        k += b[i]
    return out.reshape(sz, sy, sx).transpose(2, 1, 0)


def main():
    ps = parts()
    pos = {'Root': np.zeros(3)}
    out = [{'name': 'Root', 'parent': None, 'size': [1, 1, 1], 'pivot': [0.0, 0.0, 0.0], 'offset': [0.0, 0.0, 0.0],
            'scale': [1, 1, 1], 'hidden': False, 'glow': False, 'voxels': rle(np.zeros((1, 1, 1), np.uint8))}]
    counts = {}
    for name, parent, g, piv, at in ps:
        pos[name] = at
        off = (at - pos[parent]) / V
        out.append({'name': name, 'parent': parent, 'size': [int(s) for s in g.shape],
                    'pivot': [round(float(x), 4) for x in piv], 'offset': [round(float(x), 4) for x in off],
                    'scale': [1, 1, 1], 'hidden': name in HIDDEN, 'glow': False, 'voxels': rle(g)})
        counts[name] = int((g > 0).sum())
    model = {
        'format': 'cm-model', 'version': 1, 'id': 'puppy-rig', 'name': 'Puppy Rig (rigid parts)',
        'kind': 'pet', 'source': 'Tools/puppy/gen_puppy.py',
        'voxelSize': 3, 'bodyScale': 0.85,
        'units': 'pivot/offset in 3 cm voxels at 100% scale; game scales the whole body by bodyScale',
        'palette': [list(c) for c in PALETTE], 'colorNames': NAMES,
        'parts': out,
        'gear': [],
        'joints': [], 'animations': {},
        'notes': 'Clips: Content/Anim/Puppy/<Clip>.cmanim.json, rig "Puppy". Every rest rotation is zero. '
                 'The game adds on top of the clips: the tail wag (Tail roll), springy ears (EarL/EarR pitch and roll) '
                 'and the head turning toward the hero (Head yaw). Jaw pitch - opens the mouth; Tongue is hidden '
                 'at rest and only shows while a clip keys its "show" channel.',
    }
    os.makedirs(os.path.dirname(OUT_GAME), exist_ok=True)
    for path in (OUT_TOOLS, OUT_GAME):
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(model, f, separators=(',', ':'))
        back = json.load(open(path))
        for p in back['parts'][1:]:
            assert int((unrle(p) > 0).sum()) == counts[p['name']], p['name']
        print('wrote', os.path.relpath(path, ROOT), f'({len(out)} parts, {sum(counts.values())} voxels)')
    for name, parent, g, piv, at in ps:
        print(f'  {name:6s} parent {parent:5s} joint ({at[0]:6.1f}, {at[1]:6.1f}, {at[2]:6.1f}) cm  size {g.shape}')
    # Quick look: a side and a front view as PNG (optional).
    try:
        from PIL import Image
        img = render(ps)
        img.save(os.path.join(os.environ.get('PUPPY_PREVIEW_DIR', HERE), 'puppy_preview.png'))
    except ImportError:
        pass


def render(ps, px=6):
    """Orthographic side (from +Y... the right side) and front views of the rest pose."""
    from PIL import Image
    pts = []
    for name, parent, g, piv, at in ps:
        for (x, y, z) in np.argwhere(g > 0):
            c = (np.array([x, y, z]) + 0.5 - piv) * V + at
            pts.append((c, g[x, y, z]))
    W, H = 2 * 40 * px, 26 * px
    img = Image.new('RGB', (W, H), (40, 44, 52))
    pix = img.load()
    def draw(ox, pick):
        depth = {}
        for c, col in pts:
            u, w, d = pick(c)
            key = (int(np.floor(u / V)), int(np.floor(w / V)))
            if key not in depth or d > depth[key][0]:
                depth[key] = (d, col)
        for (u, w), (d, col) in depth.items():
            for a in range(px):
                for b in range(px):
                    X, Y = ox + (u + 20) * px + a, H - 1 - ((w + 1) * px + b)
                    if 0 <= X < W and 0 <= Y < H:
                        pix[X, Y] = PALETTE[col]
    draw(0, lambda c: (c[0], c[2], c[1]))             # side: X right, seen from +Y
    draw(W // 2, lambda c: (c[1], c[2], c[0]))        # front: Y right, seen from +X
    return img


if __name__ == '__main__':
    main()
