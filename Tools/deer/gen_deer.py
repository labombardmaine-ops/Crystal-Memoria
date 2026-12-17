"""The forest deer (v0.8.x): a stag with antlers in the game's voxel style, from Matt's concept
(Docs/Images/deer_concept.jpg): warm brown coat, white spots along the back, cream bib and muzzle,
black eyes and nose, dark hooves, three-pronged antlers.

Builds rigid voxel parts (3 cm voxels like the puppy and the hero's body) and writes them in the
cm-model format, the same layout as the puppy's rig:

    Tools/deer/DeerRig.cmmodel.json     for the Animation Studio / Model Lab
    Content/Models/Deer.cmmodel.json    what the game will load, same content

    python Tools/deer/gen_deer.py

Size: 93 cm at the shoulder, 156 cm to the top of the head and 204 cm to the antler tips at 100 % (bodyScale 1.0), so a grown
stag's head is level with the hero's chin.

Bones (BodyRoot space: X forward, Y right, Z up; hooves on the ground at Z = 0; cm at 100 %):

    Root     -        (0, 0, 0)          clip track "_root"
    Body     Root     (0, 0, 73.5)       middle of the barrel: pitch + lifts the chest
    Neck     Body     (22.5, 0, 81)        base of the neck: pitch - lowers it (grazing), yaw + turns right
    Head     Neck     neck top           pitch + lifts the nose, yaw + turns right
    Eyes     Head     eye line           scale sz toward 0 to shut them (blink)
    Jaw      Head     back of the chin   pitch - opens the mouth (chewing about -8, a bleat -25)
    EarL/EarR Head    ear roots          pitch + lays an ear back, roll flicks it
    AntlerL/AntlerR Head  antler bases   rigid; keep them still in clips (they are bone)
    Tail     Body     base on the rump   pitch + lifts the tail up and back (alarm flag)
    LegFL/LegFR/LegBL/LegBR  Body        shoulders and hips: pitch + swings the leg forward
    ShinFL/ShinFR/ShinBL/ShinBR  Leg..   knees and hocks: pitch - folds the hoof back and up

Rest rotations are all zero; clip channels are relative to the rest pose.
"""
import base64
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
OUT_TOOLS = os.path.join(HERE, 'DeerRig.cmmodel.json')
OUT_GAME = os.path.join(ROOT, 'Content', 'Models', 'Deer.cmmodel.json')

V = 3.0  # cm per voxel at 100 % scale

PALETTE = [
    (0, 0, 0),
    (156, 94, 50),     # 1 fur: warm brown
    (128, 74, 38),     # 2 fur shade
    (182, 118, 66),    # 3 fur light
    (104, 60, 30),     # 4 fur dark
    (238, 226, 202),   # 5 cream
    (214, 198, 168),   # 6 cream shade
    (204, 150, 100),   # 7 tan (face)
    (26, 20, 18),      # 8 black (eyes, nose)
    (250, 250, 250),   # 9 eye glint
    (54, 38, 30),      # 10 hoof
    (110, 66, 36),     # 11 antler
    (142, 92, 54),     # 12 antler light
    (82, 48, 28),      # 13 antler dark
    (232, 210, 182),   # 14 ear inside
    (96, 44, 42),      # 15 inside of the mouth
    (244, 238, 222),   # 16 spot (white)
]
NAMES = ['', 'Fur', 'FurShade', 'FurLight', 'FurDark', 'Cream', 'CreamShade', 'Tan', 'Black', 'Glint',
         'Hoof', 'Antler', 'AntlerLight', 'AntlerDark', 'EarInside', 'MouthDark', 'Spot']
(FUR, SHADE, LIGHT, DARK, CREAM, CSHADE, TAN, BLACK, GLINT, HOOF, ANTLER, ALIGHT, ADARK, EARIN,
 MOUTH, SPOT) = range(1, 17)


def grid(x, y, z):
    return np.zeros((x, y, z), np.uint8)


def h3(x, y, z, salt=0):
    """A stable 0..1 hash per cell, for the hand-painted look of the concept's coat."""
    x, y, z, salt = int(x), int(y), int(z), int(salt)
    n = ((x * 73856093) ^ (y * 19349663) ^ (z * 83492791) ^ (salt * 2654435761)) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def coat(g, salt, base=FUR, low_shade=0, top_light=None):
    """Paints every filled fur cell with a mottled brown: mostly base, some shade and light cells,
    shaded low down (z < low_shade) and lighter on top (z >= top_light)."""
    sx, sy, sz = g.shape
    for x in range(sx):
        for y in range(sy):
            for z in range(sz):
                if g[x, y, z] != FUR:
                    continue
                r = h3(x, y, z, salt)
                c = base
                if z < low_shade:
                    c = SHADE if r < 0.7 else DARK
                elif top_light is not None and z >= top_light:
                    c = LIGHT if r < 0.55 else FUR
                elif r < 0.12:
                    c = SHADE
                elif r < 0.25:
                    c = LIGHT
                elif r < 0.265:
                    c = DARK
                g[x, y, z] = c
    return g


def body():
    """The barrel: 22 long, 12 wide, 13 tall; rounded edges, a slightly higher shoulder."""
    g = grid(22, 12, 13)
    g[:, :, :] = FUR
    for x in range(22):
        for (y, z) in ((0, 0), (11, 0), (0, 12), (11, 12)):
            g[x, y, z] = 0
    for (x, y) in ((0, 0), (0, 11), (21, 0), (21, 11)):
        g[x, y, :] = 0
    for (x, z) in ((0, 12), (21, 12), (0, 0), (21, 0)):
        g[x, :, z] = 0
    g[0, 1:11, 11] = 0                      # rounder rump
    g[1, 0, 12] = 0; g[1, 11, 12] = 0
    # Belly tucks up a little between the legs.
    g[7:15, 1:11, 0] = 0
    coat(g, 1, low_shade=2, top_light=12)
    # Cream underside and the front of the chest (the concept's big bib starts here).
    g[15:22, 2:10, 0:2] = np.where(g[15:22, 2:10, 0:2] > 0, CREAM, 0)
    g[7:15, 3:9, 1] = CSHADE
    g[20:22, 2:10, 1:9] = np.where(g[20:22, 2:10, 1:9] > 0, CREAM, 0)
    g[21, 3:9, 9:11] = CREAM
    g[20, 1, 1:7] = CSHADE; g[20, 10, 1:7] = CSHADE
    # White spots in two broken rows down the back and a few on the upper flanks.
    spots = [(4, 3), (7, 2), (10, 3), (13, 2), (16, 3), (5, 8), (8, 9), (11, 8), (14, 9), (17, 8),
             (9, 5), (12, 6)]
    for (x, y) in spots:
        g[x, y, 12] = SPOT
        if h3(x, y, 1) < 0.5:
            g[x + 1, y, 12] = SPOT
    for (x, z) in ((5, 10), (9, 11), (13, 10), (16, 11)):
        g[x, 0, z] = SPOT; g[x, 11, z] = SPOT
        if x % 2:
            g[x + 1, 0, z] = SPOT; g[x - 1, 11, z] = SPOT
    return g


def neck():
    """Long and thick at the base, leaning forward a voxel at a time; cream bib down the front."""
    g = grid(9, 6, 20)
    g[0:7, :, 0:7] = FUR
    g[1:8, :, 7:14] = FUR
    g[2:9, :, 14:20] = FUR
    for z in range(20):
        lo = 0 if z < 7 else (1 if z < 14 else 2)
        g[lo, 0, z] = 0; g[lo, 5, z] = 0
        g[lo + 6, 0, z] = 0; g[lo + 6, 5, z] = 0
    coat(g, 2)
    # The bib: the front face and the front corners, low and middle of the neck.
    g[6, 1:5, 0:7] = CREAM
    g[5, 1:5, 0:3] = CREAM
    g[7, 1:5, 7:14] = CREAM
    g[8, 1:5, 14:16] = CREAM
    g[8, 2:4, 16] = CREAM
    g[6, 0, 1:6] = CSHADE; g[6, 5, 1:6] = CSHADE
    g[7, 0, 8:13] = CSHADE; g[7, 5, 8:13] = CSHADE
    return g


def head():
    """Skull 7 x 8 x 8 and a 4-voxel snout; tan face, cream muzzle and chin, black nose."""
    g = grid(11, 8, 8)
    g[0:7, :, :] = FUR
    for (y, z) in ((0, 0), (7, 0), (0, 7), (7, 7)):
        g[0:7, y, z] = 0
    g[0, 0, :] = 0; g[0, 7, :] = 0; g[0, :, 7] = 0
    coat(g, 3, top_light=7)
    g[1:6, 2:6, 7] = LIGHT
    # Tan face and cheeks.
    g[6, 1:7, 0:7] = TAN
    g[5, 0, 1:5] = TAN; g[5, 7, 1:5] = TAN
    g[4:7, 3:5, 6:8] = np.where(g[4:7, 3:5, 6:8] > 0, TAN, 0)   # blaze up the forehead
    # Snout.
    g[7:11, 1:7, 0:5] = CREAM
    g[7:10, 2:6, 4] = TAN                   # bridge of the nose
    g[7:11, 1, 4] = 0; g[7:11, 6, 4] = 0
    g[10, 1, 0:4] = 0; g[10, 6, 0:4] = 0    # narrower tip
    g[10, 2:6, 4] = 0
    g[9:11, 2:6, 2:4] = BLACK               # nose
    g[10, 3:5, 4] = 0
    g[9, 3:5, 4] = BLACK
    g[7:11, 1:7, 0] = np.where(g[7:11, 1:7, 0] > 0, CSHADE, 0)
    g[5:7, 1:7, 0] = CREAM                  # throat under the jaw
    return g


def eyes():
    """Black 2 x 2 eyes on the front corners of the skull, seen from the front and the side."""
    g = grid(1, 8, 2)
    g[0, 0:2, :] = BLACK
    g[0, 6:8, :] = BLACK
    g[0, 1, 1] = GLINT
    g[0, 6, 1] = GLINT
    return g


def jaw():
    g = grid(4, 6, 1)
    g[:, :, 0] = CSHADE
    g[0:3, 1:5, 0] = MOUTH                  # floor of the mouth (shows only when it drops)
    g[3, 1:5, 0] = CREAM
    return g


def ear(left):
    """Sticks straight out to the side, brown back, cream inside on the front, a dark tip."""
    g = grid(2, 4, 3)
    g[:, :, :] = FUR
    out = 0 if left else 3
    g[:, out, 0] = 0
    g[1, 1:3, 1] = EARIN
    g[1, out, 1:3] = EARIN
    g[0, :, :] = np.where(g[0, :, :] > 0, SHADE, 0)
    g[:, out, 2] = np.where(g[:, out, 2] > 0, DARK, 0)
    return g


def antler(left):
    """Main beam stepping up and outward, a brow tine forward and a three-pronged crown.
    Built for the right antler in (u forward, s outward, z up); the left one is mirrored."""
    su, ss, sz = 5, 9, 16
    g = grid(su, ss, sz)
    boxes = [
        (0, 2, 0, 2, 0, 3),     # base
        (0, 2, 1, 3, 3, 5),
        (2, 4, 1, 3, 4, 5),     # brow tine, forward ...
        (3, 5, 1, 2, 5, 8),     # ... and up
        (0, 2, 2, 4, 5, 7),
        (0, 2, 3, 5, 7, 9),
        (0, 2, 1, 9, 9, 10),    # crown bar
        (0, 2, 1, 3, 10, 13),   # inner prong
        (0, 2, 4, 6, 10, 16),   # middle prong, the tallest
        (0, 2, 7, 9, 10, 14),   # outer prong
    ]
    for (u0, u1, s0, s1, z0, z1) in boxes:
        g[u0:u1, s0:s1, z0:z1] = ANTLER
    for (u, s, z) in np.argwhere(g > 0):
        r = h3(u, s, z, 7 if left else 8)
        if z < 3:
            g[u, s, z] = ADARK if r < 0.6 else ANTLER
        elif z >= 12 and r < 0.6:
            g[u, s, z] = ALIGHT
        elif r < 0.25:
            g[u, s, z] = ALIGHT
        elif r < 0.4:
            g[u, s, z] = ADARK
    if left:
        g = g[:, ::-1, :].copy()
    return g


def tail():
    """A short brown flag on the rump, white underneath (shows when it lifts)."""
    g = grid(3, 4, 5)
    g[:, :, 0:3] = FUR
    g[0:2, :, 3:5] = FUR
    g[0, 0, :] = 0; g[0, 3, :] = 0
    coat(g, 9)
    g[0, 1:3, 0:4] = CREAM
    g[0:2, 1:3, 4] = DARK
    return g


def upper_leg(hind):
    """Shoulder or thigh, 4 x 4 x 10; the thigh bulges a voxel further back at the top."""
    g = grid(5, 4, 10)
    g[1:5, :, :] = FUR
    if hind:
        g[0, :, 5:10] = FUR
        g[0, 0, 5] = 0; g[0, 3, 5] = 0
    g[1, 0, 0] = 0; g[1, 3, 0] = 0; g[4, 0, 0] = 0; g[4, 3, 0] = 0
    coat(g, 11 if hind else 10)
    g[1, :, 0:5] = np.where(g[1, :, 0:5] > 0, SHADE, 0)
    return g


def shin():
    """Cannon and hoof, 3 x 3 x 10; the hoof is the bottom two rows, a voxel longer in front."""
    g = grid(4, 3, 10)
    g[0:3, :, 2:10] = FUR
    coat(g, 12)
    g[0, :, 2:10] = np.where(g[0, :, 2:10] > 0, SHADE, 0)
    g[0:3, :, 2] = CSHADE                   # pale band above the hoof
    g[0:4, :, 0:2] = HOOF
    g[3, :, 1] = 0
    g[0, 1, 2] = HOOF                       # dew claw
    return g


def unrle(p):
    sx, sy, sz = p['size']
    b = base64.b64decode(p['voxels'])
    out = np.zeros(sx * sy * sz, np.uint8)
    k = 0
    for i in range(0, len(b) - 1, 2):
        out[k:k + b[i]] = b[i + 1]
        k += b[i]
    return out.reshape(sz, sy, sx).transpose(2, 1, 0)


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


# World layout in voxels (Y from -6 to 6 across the body; X forward from the middle of the barrel).
BODY_MIN = np.array([-11.0, -6.0, 18.0])     # the barrel's grid corner in the world
LEG_TOP_Z = 20.0                              # shoulder and hip joints, 2 voxels up inside the barrel
KNEE_Z = 10.0


def parts():
    """(name, parent, grid, pivot in grid voxels, joint position in cm in BodyRoot space)."""
    def at(p):
        return np.array(p, float) * V

    b = body()
    bp = np.array([11.0, 6.0, 6.5])                       # middle of the barrel
    n = neck()
    neck_min = np.array([4.0, -3.0, 26.0])
    npv = np.array([3.5, 3.0, 1.0])                       # base of the neck
    h = head()
    head_min = np.array([6.0, -4.0, 44.0])
    hpv = np.array([3.0, 4.0, 1.0])                       # top of the neck
    # Eyes are their own part (head x = 6, z 5..7): fur behind them.
    h[6, 0:2, 5:7] = 0; h[6, 6:8, 5:7] = 0
    h[5, 0:2, 5:7] = FUR
    h[5, 6:8, 5:7] = FUR
    # The Jaw is the snout's bottom row; the roof of the mouth above it goes dark.
    h[7:11, 1:7, 0] = 0
    h[8:10, 2:6, 1] = MOUTH
    e = eyes()
    epv = np.array([0.0, 4.0, 1.0])
    j = jaw()
    jpv = np.array([0.0, 3.0, 1.0])
    el, er = ear(True), ear(False)
    al, ar = antler(True), antler(False)
    t = tail()
    tpv = np.array([2.0, 2.0, 0.0])
    lf, lh = upper_leg(False), upper_leg(True)
    lpv = np.array([3.0, 2.0, 10.0])
    s = shin()
    spv = np.array([1.5, 1.5, 10.0])

    def world(minc, piv):
        return at(minc + piv)

    out = [
        ('Body', 'Root', b, bp, world(BODY_MIN, bp)),
        ('Neck', 'Body', n, npv, world(neck_min, npv)),
        ('Head', 'Neck', h, hpv, world(head_min, hpv)),
        ('Eyes', 'Head', e, epv, world(head_min + [6, 0, 5], epv)),
        ('Jaw', 'Head', j, jpv, world(head_min + [7, 1, 0], jpv)),
        ('EarL', 'Head', el, np.array([1.0, 4.0, 0.0]), world(head_min + [2, -4, 4], [1.0, 4.0, 0.0])),
        ('EarR', 'Head', er, np.array([1.0, 0.0, 0.0]), world(head_min + [2, 8, 4], [1.0, 0.0, 0.0])),
        ('AntlerL', 'Head', al, np.array([1.0, 8.0, 0.0]), world(head_min + [3, -6, 8], [1.0, 8.0, 0.0])),
        ('AntlerR', 'Head', ar, np.array([1.0, 1.0, 0.0]), world(head_min + [3, 5, 8], [1.0, 1.0, 0.0])),
        ('Tail', 'Body', t, tpv, world(np.array([-12.0, -2.0, 27.0]), tpv)),
    ]
    for name, x, y, hind in (('FL', 7.0, -3.5, False), ('FR', 7.0, 3.5, False),
                             ('BL', -7.0, -3.5, True), ('BR', -7.0, 3.5, True)):
        up = lh if hind else lf
        out.append(('Leg' + name, 'Body', up, lpv, at([x, y, LEG_TOP_Z])))
        out.append(('Shin' + name, 'Leg' + name, s, spv, at([x, y, KNEE_Z])))
    return out


def model_dict(ps):
    pos = {'Root': np.zeros(3)}
    out = [{'name': 'Root', 'parent': None, 'size': [1, 1, 1], 'pivot': [0.0, 0.0, 0.0], 'offset': [0.0, 0.0, 0.0],
            'scale': [1, 1, 1], 'hidden': False, 'glow': False, 'voxels': rle(np.zeros((1, 1, 1), np.uint8))}]
    for name, parent, g, piv, at in ps:
        pos[name] = at
        off = (at - pos[parent]) / V
        out.append({'name': name, 'parent': parent, 'size': [int(s) for s in g.shape],
                    'pivot': [round(float(x), 4) for x in piv], 'offset': [round(float(x), 4) for x in off],
                    'scale': [1, 1, 1], 'hidden': False, 'glow': False, 'voxels': rle(g)})
    return {
        'format': 'cm-model', 'version': 1, 'id': 'deer-rig', 'name': 'Deer Rig (rigid parts)',
        'kind': 'creature', 'source': 'Tools/deer/gen_deer.py',
        'voxelSize': 3, 'bodyScale': 1.0,
        'units': 'pivot/offset in 3 cm voxels at 100% scale; game scales the whole body by bodyScale',
        'palette': [list(c) for c in PALETTE], 'colorNames': NAMES,
        'parts': out,
        'gear': [],
        'joints': [], 'animations': {},
        'notes': 'Clips: Content/Anim/Deer/<Clip>.cmanim.json, rig "Deer". Every rest rotation is zero. '
                 'Legs are two parts each: Leg* (shoulder/hip, pitch + swings forward) and Shin* (knee/hock, '
                 'pitch - folds the hoof back). Neck pitch - lowers the head to graze; Jaw pitch - opens the mouth. '
                 'Antlers are rigid: leave them unkeyed.',
    }


def main():
    ps = parts()
    model = model_dict(ps)
    counts = {name: int((g > 0).sum()) for name, _, g, _, _ in ps}
    os.makedirs(os.path.dirname(OUT_GAME), exist_ok=True)
    for path in (OUT_TOOLS, OUT_GAME):
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(model, f, separators=(',', ':'))
        back = json.load(open(path))
        for p in back['parts'][1:]:
            assert int((unrle(p) > 0).sum()) == counts[p['name']], p['name']
        print('wrote', os.path.relpath(path, ROOT), f'({len(model["parts"])} parts, {sum(counts.values())} voxels)')
    for name, parent, g, piv, at in ps:
        print(f'  {name:8s} parent {parent:6s} joint ({at[0]:6.1f}, {at[1]:6.1f}, {at[2]:6.1f}) cm  size {g.shape}')


if __name__ == '__main__':
    main()
