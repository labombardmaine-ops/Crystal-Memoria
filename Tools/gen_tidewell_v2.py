"""Generates Content/MapData/Tidewell.txt: Tidewell v0.8 (v2), four times the v0.7 town's area.

Layout follows Matt's labelled map (screenshots/v0.8.0 OverHaul/Maps/Tidewell.jpg, 100 x 100 tiles,
north up), built in the game's own voxel tiles. The v0.7 generator (gen_tidewell.py) is kept, and
its output is saved as Content/MapData/Tidewell_v07.txt for reference.

Run:  python Tools/gen_tidewell_v2.py      (writes Content/MapData/Tidewell.txt)

Tile legend (terrain layer). Existing tiles, unchanged meaning:
  R rock cliff     G grass        g grass+flowers   T tall grass
  S sand (beach)   D dirt path    W water (w = wadeable shallows, added by mark_shallows)
  E evergreen      X exit (to the Meadow)           N tunnel floor (ACMTunnel builds the rest)
  H house footprint: each rectangular cluster of H becomes one enterable voxel building
    (door on the side nearest a road S/D/P, never north).
  P stone paving: the Crystal Plaza and, further than 4 tiles from the crystal, the cobbled
    streets (PlazaColor already draws plain grey slabs there).
  F fence          K dock planks (over water)       B wooden bridge (over water)
  Y Memory Crystal Z wooden stairs (ramp between the tiles before and after the run)
v0.8 v2 extensions (need C++ in phase 2; until then the game draws them as plain grass):
  Q stone town wall: a 1-tile masonry wall, about 2.5 m, blocks movement.
  V vegetable plot: tilled dirt with crop rows; walkable.
  M prop-building footprint: blocks movement and is never a house. The building on it
    (manor, watchtower, stable, gatehouse towers) is a prop listed in [props].
Height layer: one digit per tile, 1 level = 0.5 m.

[spawns] keeps every v0.7 spawn type (Start, Entry_Meadow, Tunnel, NPC_*, Boat*, CargoDeck,
ChestHidden, Lamp, Sign, Dock*, animals, Birds, Gulls, Fish, Waterfall).
[props] is new and ignored by the current loader (unknown sections are skipped):
  <Type> <x0> <y0> <x1> <y1> [key=value ...]     (value may be "quoted text")
It names every building (roof colour, interior kind, locked) and every new prop, for phase 2.
"""
import math
import os
import sys
from collections import deque

sys.path.insert(0, os.path.dirname(__file__))
import shallows  # noqa: E402

W, H = 100, 100

# The East Gate is the timber tunnel to Brackenfold Meadow (Matt: "East gate tunnel to the Meadow"),
# v0.7's 5 x 3 tunnel with its mid-tunnel wipe. TUNNEL_X0 is its first floor column (the mouth,
# between the gate towers); the exit column is TUNNEL_X0 + 4.
TUNNEL_X0 = 75

terrain = [["G"] * W for _ in range(H)]
height = [[0] * W for _ in range(H)]


def hash_noise(x, y, seed=0):
    n = (x * 374761393 + y * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def smooth_noise(x, y, scale, seed):
    fx, fy = x / scale, y / scale
    x0, y0 = int(math.floor(fx)), int(math.floor(fy))
    tx, ty = fx - x0, fy - y0
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a = hash_noise(x0, y0, seed)
    b = hash_noise(x0 + 1, y0, seed)
    c = hash_noise(x0, y0 + 1, seed)
    d = hash_noise(x0 + 1, y0 + 1, seed)
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def inb(x, y):
    return 0 <= x < W and 0 <= y < H


def setc(x, y, t, h=None):
    if inb(x, y):
        terrain[y][x] = t
        if h is not None:
            height[y][x] = h


def rect(x0, y0, x1, y1, t, h=None, only=None):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if inb(x, y) and (only is None or terrain[y][x] in only):
                setc(x, y, t, h)


def lerp_pts(pts, v):
    """Piecewise-linear lookup in [(key, value), ...]."""
    if v <= pts[0][0]:
        return pts[0][1]
    for (k0, v0), (k1, v1) in zip(pts, pts[1:]):
        if v <= k1:
            return v0 + (v1 - v0) * (v - k0) / (k1 - k0)
    return pts[-1][1]


def stamp_line(pts, radius, fn):
    """Calls fn(x, y) for every tile within radius of the polyline."""
    hit = set()
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        n = int(max(abs(bx - ax), abs(by - ay)) * 4) + 1
        for i in range(n + 1):
            px, py = ax + (bx - ax) * i / n, ay + (by - ay) * i / n
            r = int(radius) + 1
            for y in range(int(py) - r, int(py) + r + 1):
                for x in range(int(px) - r, int(px) + r + 1):
                    if (x + 0.5 - px) ** 2 + (y + 0.5 - py) ** 2 <= radius * radius and (x, y) not in hit:
                        hit.add((x, y))
    for x, y in sorted(hit):
        if inb(x, y):
            fn(x, y)
    return hit


# =============================================================================================
# Curves. v0.8 pass 2 (Matt: "his map is organic, ours is ruler-straight"): the stream, the dirt
# paths, the trail and the coast follow smooth curves with a little wobble and changing width.
# =============================================================================================
def catmull(pts, n=6):
    """A smooth curve through the control points (Catmull-Rom), n samples per segment."""
    out = []
    P = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        for k in range(n):
            t = k / n
            t2, t3 = t * t, t * t * t
            out.append(tuple(0.5 * (2 * p1[j] + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2
                                    + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t3) for j in (0, 1)))
    out.append(tuple(pts[-1]))
    return out


def wobble(pts, amp, scale, seed):
    """Pushes every point sideways by smooth noise (the ends stay put)."""
    out = [pts[0]]
    s = 0.0
    for i in range(1, len(pts) - 1):
        (ax, ay), (bx, by) = pts[i - 1], pts[i + 1]
        dx, dy = bx - ax, by - ay
        ln = math.hypot(dx, dy) or 1.0
        s += math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1])
        o = (smooth_noise(s, 0, scale, seed) - 0.5) * 2 * amp
        out.append((pts[i][0] - dy / ln * o, pts[i][1] + dx / ln * o))
    out.append(pts[-1])
    return out


def stamp_var(pts, rfun, fn):
    """Calls fn(x, y) for every tile within rfun(s) of the polyline (s: distance along it)."""
    hit = set()
    s = 0.0
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        ln = math.hypot(bx - ax, by - ay)
        n = int(ln * 4) + 1
        for i in range(n + 1):
            px, py = ax + (bx - ax) * i / n, ay + (by - ay) * i / n
            radius = rfun(s + ln * i / n)
            r = int(radius) + 1
            for y in range(int(py) - r, int(py) + r + 1):
                for x in range(int(px) - r, int(px) + r + 1):
                    if (x + 0.5 - px) ** 2 + (y + 0.5 - py) ** 2 <= radius * radius:
                        hit.add((x, y))
        s += ln
    for x, y in sorted(hit):
        if inb(x, y):
            fn(x, y)
    return hit


def width_fn(w0, w1, seed, scale=5.0):
    """Half-width along a curve, wandering between w0 and w1 (full widths)."""
    return lambda s: (w0 + (w1 - w0) * smooth_noise(s, 0.5, scale, seed)) / 2.0


# =============================================================================================
# Coast: sea to the west and south, sandy beaches with coves and points.
# =============================================================================================
WEST_SEA = [(0, 4), (10, 5), (20, 8), (26, 10), (29, 11), (33, 12), (44, 12), (46, 21), (99, 21)]
WEST_SAND = [(0, 6), (10, 6), (20, 5), (28, 2), (33, 1), (44, 1), (46, 4), (99, 4)]


def west_coast(y):
    """Last sea column on row y: two octaves of noise give coves and points."""
    return int(lerp_pts(WEST_SEA, y) + (smooth_noise(0, y, 3.5, 3) - 0.55) * 2.6 + (smooth_noise(7, y, 9, 4) - 0.6) * 3.4)


def west_sand(y):
    return max(1, int(lerp_pts(WEST_SAND, y) + (smooth_noise(3, y, 4, 8) - 0.4) * 3.0))


def south_coast(x):
    """First sea row in column x (the harbor bay and the south-east beach)."""
    if x <= 69:
        c = 77 + int(smooth_noise(x, 0, 4, 4) * 2.2 + smooth_noise(x, 9, 9, 5) * 1.6)
        return min(c, 78) if 30 <= x <= 54 else c   # the cargo deck stands over water
    if x <= 86:
        return 98
    return 100   # forest down to the edge; the sea margin lies beyond


for y in range(H):
    wc = west_coast(y)
    sand = west_sand(y)
    for x in range(W):
        sc = south_coast(x)
        if x <= wc or y >= sc:
            setc(x, y, "W", 0)
        elif x <= wc + sand:
            setc(x, y, "S", 0)
        elif x <= 69 and y >= sc - 2 - int(smooth_noise(x, 3, 5, 6) * 2.5):
            setc(x, y, "S", 0)           # the town's south beach, two to four rows deep

# South-east beach at the end of the Eastern Meadow Trail: a curved bay.
for x in range(71, 88):
    top = 91 + int(smooth_noise(x, 1, 3.5, 5) * 3.2) + (1 if x in (71, 72, 86, 87) else 0) + (2 if x >= 87 else 0)
    for y in range(top, 98):
        setc(x, y, "S", 0)
    for y in range(98 - int(smooth_noise(x, 2, 3, 15) * 2.5), 98):
        setc(x, y, "W", 0)

# Low rocky shore on the bay's east side, ragged, and a rocky point at its foot.
for y in range(73, 99):
    x0 = 69 + int(smooth_noise(0, y, 3, 31) * 2.4)
    x1 = 70 + int(smooth_noise(1, y, 4, 32) * 2.6)
    for x in range(x0, x1 + 1):
        if terrain[y][x] in "WSG":
            setc(x, y, "R", 2 + int(smooth_noise(x, y, 2.5, 33) * 2))

# =============================================================================================
# Cliffs. Observatory Ridge (the Town Sage's domed house) in two tiers, the Watchtower plateau,
# the Hero's House bluff and the wooded plateau east of the trail: each a raised top with a ring
# of rock round it (rock faces in the Meadow's strata style), and ragged edges.
# =============================================================================================
tops = []        # (set of tiles, top height)


def plateau_ring(ring_w, seed):
    """Rock round every top, ring_w (+ a little noise) wide, as high as the highest top it touches."""
    all_top = {}
    for tiles, h in tops:
        for p in tiles:
            all_top[p] = max(all_top.get(p, 0), h)
    for (x, y), h in sorted(all_top.items()):
        setc(x, y, terrain[y][x] if terrain[y][x] in "DM" else "G", h)
    ring = {}
    for (x, y), h in all_top.items():
        rw = ring_w + (1 if smooth_noise(x, y, 3, seed) > 0.72 else 0)
        for dy in range(-rw, rw + 1):
            for dx in range(-rw, rw + 1):
                nx, ny = x + dx, y + dy
                if not inb(nx, ny) or (nx, ny) in all_top or terrain[ny][nx] in "Ww":
                    continue
                ring[(nx, ny)] = max(ring.get((nx, ny), 0), h)
    for (x, y), h in ring.items():
        setc(x, y, "R", h + (1 if hash_noise(x, y, seed) < 0.3 else 0))


def edge(v, scale, seed, amp):
    return int(round((smooth_noise(v, 0.5, scale, seed) - 0.5) * 2 * amp))


SAGE_H, TOWER_H, BLUFF_H, EAST_H, LOW_H = 6, 6, 4, 5, 3
# Observatory Ridge, upper tier: the Sage's house on top, stone stairs down the south face.
sage_top = set()
for x in range(17, 37):
    bottom = 12 if 25 <= x <= 31 else 11 + edge(x, 3.5, 15, 1.4)
    for y in range(0, bottom + 1):
        left = int(19 + y * 0.35) + edge(y, 3, 16, 1.5)
        right = 35 + edge(y, 3, 17, 1.2)
        if left <= x <= right:
            sage_top.add((x, y))
# The lower, wooded tier to the west and south-west, over the beach and the stream.
low_top = set()
for y in range(0, 23):
    bottom_ok = y <= 20 + edge(0, 1, 18, 0)
    for x in range(0, 24):
        if x <= west_coast(y) + west_sand(y) + 1:
            continue
        right = 22 + edge(y, 3, 19, 1.5) - (0 if y >= 12 else 4)
        lowest = 20 + edge(x, 3, 20, 1.5)
        if x <= right and y <= lowest and bottom_ok:
            if all((x + dx, y + dy) not in sage_top for dx in range(-3, 4) for dy in range(-3, 4)):
                low_top.add((x, y))
# Watchtower plateau.
tower_top = set()
for x in range(51, 78):
    if 55 <= x <= 57:
        bottom = 12
    elif 60 <= x <= 62:
        bottom = 13
    else:
        bottom = 12 + edge(x, 3, 21, 1.5)
    for y in range(0, bottom + 1):
        left = 52 + edge(y, 3, 22, 1.2)
        right = int(75 - y * 0.7) + edge(y, 3, 23, 1.5)
        if left <= x <= right:
            tower_top.add((x, y))
# The Hero's House bluff over the west beach (stairs down its south face).
bluff_top = set()
for x in range(13, 36):
    for y in range(33, 42):
        left = 15 + edge(y, 2.5, 24, 1.4)
        top = 34 + edge(x, 3, 25, 1.0)
        if left <= x <= 34 and y >= top and x > west_coast(y) + 2:
            bluff_top.add((x, y))
# The wooded plateau east of the trail (scenery, no way up).
east_top = set()
for x in range(83, 100):
    for y in range(20, 33):
        left = 85 + edge(y, 3, 26, 1.6)
        top = 23 + edge(x, 3, 27, 1.4)
        bottom = 30 + edge(x, 3, 28, 1.6)
        if x >= left and top <= y <= bottom:
            east_top.add((x, y))

tops += [(low_top, LOW_H), (sage_top, SAGE_H), (tower_top, TOWER_H), (bluff_top, BLUFF_H), (east_top, EAST_H)]
plateau_ring(2, 13)
# The bluff's ring is a single tile (the houses stand near its edge); thin out the extra.
for x, y in list(bluff_top):
    for dx, dy in ((2, 0), (-2, 0), (0, 2), (0, -2)):
        nx, ny = x + dx, y + dy
        if inb(nx, ny) and terrain[ny][nx] == "R" and height[ny][nx] <= BLUFF_H + 1 and not any(
                (nx + ex, ny + ey) in bluff_top for ex, ey in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            if all((nx + ex, ny + ey) not in sage_top and (nx + ex, ny + ey) not in low_top for ex in (-2, -1, 0, 1, 2) for ey in (-2, -1, 0, 1, 2)):
                setc(nx, ny, "G", 0)

# Stone stairs up the ridge and to the watchtower (3 m), the Sage's and the tower's aprons.
rect(26, 11, 30, 12, "D", SAGE_H)
rect(27, 13, 29, 17, "Z", 3)
rect(60, 12, 62, 13, "D", TOWER_H)
rect(60, 14, 62, 18, "Z", 3)

# The rock the stream pours from (the north edge), and the spring that falls off the tower plateau.
rect(43, 0, 50, 2, "R", 8)
rect(44, 3, 47, 3, "R", 8)
FALL_A = [(45, 3), (46, 3)]                    # two wide, 4 m: the stream's head
FALL_B = (56, 14)                               # one wide, 3.5 m: off the Watchtower plateau
rect(55, 13, 57, 14, "R", 7)

# =============================================================================================
# The stream: from the falls at the north edge, down the ravine, past the Footbridge, under the
# Arch Bridge, winding west to the sea. The spring off the tower plateau joins it as a brook.
# =============================================================================================
STREAM = [(45.9, 4.0), (45.7, 6.5), (44.6, 9.5), (45.3, 12.5), (45.9, 15.0), (44.6, 17.8), (41.8, 20.0),
          (38.6, 21.7), (35.2, 23.0), (31.2, 24.0), (27.2, 24.3), (23.4, 25.3), (19.4, 26.8), (15.2, 27.5),
          (11.0, 27.9), (6.0, 28.3), (1.0, 28.6)]
stream_pts = wobble(catmull(STREAM, 6), 0.5, 3.0, 51)


def stream_w(s):
    base = 1.05 + min(s, 50) / 50 * 0.45         # it widens on the way down
    return base + (smooth_noise(s, 0.5, 3.0, 52) - 0.5) * 0.7


def wet(x, y):
    if terrain[y][x] != "R" or height[y][x] <= 1:
        setc(x, y, "W", 0)


stream_tiles = stamp_var(stream_pts, stream_w, wet)
BROOK = [(56.5, 15.2), (54.0, 15.9), (51.0, 15.7), (48.5, 15.0), (46.4, 14.4)]
brook_tiles = stamp_var(wobble(catmull(BROOK, 5), 0.3, 2.0, 53), lambda s: 0.75 + (smooth_noise(s, 0, 2, 54) - 0.5) * 0.4, wet)
for fx, fy in FALL_A + [FALL_B]:
    setc(fx, fy + 1, "W", 0)
# Boulders on the banks, here and there.
for x, y in sorted(stream_tiles | brook_tiles):
    for dx, dy in ((2, 0), (-2, 0), (0, 2), (0, -2), (2, 1), (-2, -1)):
        nx, ny = x + dx, y + dy
        if inb(nx, ny) and terrain[ny][nx] == "G" and height[ny][nx] == 0 and hash_noise(nx, ny, 55) < 0.05:
            setc(nx, ny, "O", 0)

# Small drops: a ledge of stones across the water with white water over it ([props] Rapids).
RAPIDS = []
for s_at in (8.0, 13.0, 30.0, 36.0, 47.0, 53.0):
    s = 0.0
    for (ax, ay), (bx, by) in zip(stream_pts, stream_pts[1:]):
        ln = math.hypot(bx - ax, by - ay)
        if s + ln >= s_at:
            t = (s_at - s) / ln
            px, py = ax + (bx - ax) * t, ay + (by - ay) * t
            RAPIDS.append((int(px), int(py), abs(bx - ax) > abs(by - ay)))
            break
        s += ln

# =============================================================================================
# Paths outside the core (dirt, curving, changing width) and the bridges.
# =============================================================================================
def path(pts, width, t="D", seed=0, w1=None, amp=0.45):
    def put(x, y):
        if terrain[y][x] in "Ww":
            setc(x, y, "B", 0)       # a bridge where a path crosses water
        elif terrain[y][x] not in "RZO" or height[y][x] == 0:
            setc(x, y, t, 0)
    curve = catmull(pts, 6) if len(pts) > 2 else pts
    if amp and len(curve) > 2:
        curve = wobble(curve, amp, 3.5, seed + 70)
    stamp_var(curve, width_fn(width, w1 if w1 else width + 0.9, seed + 71), put)


path([(37.2, 35.0), (37.6, 31.0), (36.8, 26.5), (37.0, 22.5), (37.4, 19.6), (37.0, 18.0)], 2.8, seed=1, w1=3.4, amp=0.35)  # core north -> Arch Bridge -> junction
path([(37.0, 18.6), (34.0, 17.6), (30.8, 18.6), (28.0, 18.6)], 2.0, seed=2, w1=2.8)                               # junction -> the Sage's stairs
path([(37.5, 18.0), (39.6, 15.0), (40.6, 11.0), (40.0, 7.0), (40.8, 3.0), (40.5, 0.0)], 1.8, seed=3, w1=2.6)      # north along the stream's west bank
path([(37.5, 18.4), (41.0, 17.4), (44.5, 16.9), (48.0, 18.4), (53.0, 20.2), (59.0, 20.8), (65.0, 20.4),
      (71.0, 21.6), (76.0, 22.0), (80.0, 22.2)], 2.2, seed=4, w1=3.2)                                                # Footbridge -> NE junction
path([(61.0, 18.6), (61.2, 20.4)], 2.4, seed=5, amp=0)                                                               # to the watchtower stairs
path([(80.5, 22.0), (81.6, 16.0), (80.8, 9.0), (81.8, 4.0), (81.5, 0.0)], 2.2, seed=6, w1=3.0)                     # north trail (closed by a rockslide)
TRAIL = [(80.2, 22.0), (79.4, 29.0), (80.6, 37.0), (82.8, 45.0), (85.2, 53.0), (84.4, 62.0), (85.4, 71.0),
         (83.6, 80.0), (81.4, 88.0), (80.4, 94.0)]
path(TRAIL, 2.4, seed=7, w1=3.6, amp=0.7)                                                                             # Eastern Meadow Trail -> south-east beach
trail_curve = catmull(TRAIL, 6)


def trail_x(y):
    best = min(trail_curve, key=lambda p: abs(p[1] - y))
    return int(best[0])


# Pond by the north-east junction.
for y in range(15, 26):
    for x in range(79, 94):
        if ((x + 0.5 - 86) / 3.8) ** 2 + ((y + 0.5 - 20.3) / 2.6) ** 2 < 1.0 + (smooth_noise(x, y, 2.5, 21) - 0.5) * 0.7:
            if terrain[y][x] in "GT":
                setc(x, y, "W", 0)

# =============================================================================================
# The east ridge (scenery). v0.8 (Matt): the Meadow is reached through the East Gate tunnel.
# =============================================================================================
for y in range(45, 78):
    for x in range(88, W):
        if x >= 91 + edge(y, 3, 9, 2.2) and 46 + edge(x, 3, 10, 1.2) <= y <= 76 + edge(x, 3, 11, 1.2):
            setc(x, y, "R", 6 + int(smooth_noise(x, y, 4, 9) * 3))

# =============================================================================================
# The town core.
# =============================================================================================
rect(15, 41, 34, 41, "D", BLUFF_H)      # lane in front of the two bluff houses
rect(29, 42, 31, 44, "Z", 2)            # stone stairs: 2 m over three tiles
path([(23.5, 45.8), (26.0, 46.3), (30.5, 45.6), (35.6, 45.7)], 1.8, seed=8, w1=2.3, amp=0.25)  # lane at the bluff's foot

# Town fence (north side, outside row 2) and the east wall with its gatehouse.
rect(39, 34, 73, 34, "F", h=0)
rect(74, 34, 74, 56, "Q")
rect(74, 66, 74, 76, "Q")
rect(74, 77, 74, 90, "F")

# Streets (P = cobbles) and lanes (D).
rect(26, 60, 76, 62, "P", h=0)           # main road: west dock -> plaza -> east gate
rect(36, 35, 38, 77, "P", h=0)           # north side -> plaza -> cargo deck
rect(36, 42, 63, 44, "P", h=0)           # street A (south of row 2)
rect(26, 52, 63, 53, "P", h=0)           # street B (south of row 3)
rect(47, 42, 49, 53, "P", h=0)           # between Home 5 and Home 3
rect(61, 42, 63, 60, "P", h=0)           # east street down to the main road
path([(39.0, 32.6), (45.0, 32.2), (51.0, 33.0), (57.0, 32.4), (63.5, 32.8)], 1.8, seed=9, w1=2.4, amp=0.3)  # lane before Home 7 and the Homestead
# The side gate: street A runs on east to a small postern in the town wall, then out to the
# Eastern Meadow Trail.
rect(64, 42, 73, 43, "D", h=0)
rect(74, 42, 74, 43, "D", h=0)           # the postern (a small arch over it: [props] SideGate)
path([(74.5, 42.6), (77.0, 42.2), (79.5, 43.0), (trail_x(43) + 0.5, 43.0)], 2.0, seed=10, w1=2.4, amp=0.2)
path([(50.8, 32.0), (51.4, 27.0), (50.4, 23.0), (51.2, 20.0)], 1.8, seed=11, w1=2.4, amp=0.3)     # Homestead lane up to the Footbridge path
path([(55.0, 66.5), (55.6, 70.0), (54.8, 73.5), (55.4, 77.0)], 2.2, seed=12, w1=2.8, amp=0.2)       # between the Tavern and the Inn, down to the beach
rect(22, 60, 25, 62, "S", h=0)           # the main road meets the beach

# Crystal Plaza and the market square.
rect(39, 54, 47, 65, "P", h=0)
setc(43, 59, "Y", 0)
rect(48, 63, 55, 66, "P", h=0)

# Gatehouse: two towers either side of the road (props on M), the road through it. v0.8 pass 2:
# the south tower is a low bastion so the tunnel mouth shows from the game camera.
rect(74, 57, 76, 59, "M")
rect(74, 60, 74, 62, "P")           # the gate's arch, in front of the tunnel mouth
# The tunnel runs east into a rocky knoll, so its far end is never seen from the trail.
for y in range(55, 68):
    for x in range(77, 83):
        if x <= 78 and y >= 63:
            continue                 # open ground along the tunnel's south side (see below)
        if x <= 81 + edge(y, 2, 34, 1.0) and 56 + edge(x, 2, 35, 1.0) <= y <= 66 + edge(x, 2, 36, 1.0) or 59 <= y <= 63 and x <= 81:
            setc(x, y, "R", 6 + (1 if hash_noise(x, y, 37) < 0.3 else 0))
# v0.8 pass 2: the gatehouse is open on its south side (no south tower): the town wall ends at
# the tunnel's corner and a strip of open ground (blocked, 'M') runs along the tunnel's flank,
# where arches in its south wall let the game camera (looking north) see inside.
rect(74, 63, 74, 65, "Q", 0)
rect(75, 63, 78, 64, "M", 0)
rect(TUNNEL_X0, 60, TUNNEL_X0 + 3, 62, "N", 0)   # tunnel floor
rect(TUNNEL_X0 + 4, 60, TUNNEL_X0 + 4, 62, "X", 0)  # exit to Brackenfold Meadow

# Paddock, stable and vegetable plots.
rect(64, 44, 73, 53, "F")
rect(65, 45, 72, 52, "D")
rect(67, 45, 72, 48, "M")            # Horse Stable (scenery)
rect(64, 48, 64, 49, "D")            # paddock gate onto the east street
rect(64, 54, 72, 59, "F")
rect(65, 55, 71, 58, "V")
rect(64, 56, 64, 57, "G")            # plot gate
rect(61, 36, 63, 40, "V")            # Home 9's vegetable plot

# Scenery buildings up north.
rect(23, 2, 35, 10, "M", SAGE_H)     # the Town Sage's House (Observatory Ridge)
rect(66, 3, 70, 7, "M", TOWER_H)     # North Watchtower

# Houses (H clusters): THE building table. One line per building; to renumber or rename a home,
# change its display name here (the key is only the generator's handle). Columns: x0 y0 x1 y1
# (inclusive tiles), display name, interior kind (home | shop_item | shop_weapon | tavern | inn),
# roof colour (red blue slate teal orange dark thatch wood), extra [props] flags.
# v0.8 pass 2 flags: shape=gable|hip|cross|wings (cross: a front gable over the door; wings: a
# tall hall with lower cross-gabled wings at both ends), timber=1 (half-timbered walls),
# smoke=1 (a chimney with smoke, as on Matt's map), steps=1 (a stone stoop at the door).
BUILDING_TABLE = {
    "hero":      (18, 35, 25, 40, "Hero's House",             "home",        "blue",   "start=1 shape=cross smoke=1"),
    "home1":     (40, 36, 46, 40, "Home 1",                   "home",        "red",    "shape=gable smoke=1"),
    "home2":     (27, 47, 34, 51, "Home 2",                   "home",        "blue",   "shape=gable smoke=1"),
    "home3":     (52, 46, 59, 51, "Home 3",                   "home",        "slate",  "shape=gable smoke=1"),
    "home4":     (26, 64, 34, 70, "Home 4",                   "home",        "slate",  "hidden_chest=1 shape=cross smoke=1"),
    "home5":     (39, 45, 46, 51, "Home 5",                   "home",        "red",    "steps=1 shape=cross smoke=1 timber=1"),
    "home6":     (28, 35, 33, 40, "Home 6",                   "home",        "orange", "shape=gable timber=1"),
    "home7":     (41, 27, 48, 31, "Home 7",                   "home",        "slate",  "shape=gable smoke=1"),
    "home8":     (51, 35, 59, 40, "Home 8",                   "home",        "dark",   "shape=cross timber=1"),
    "home9":     (65, 35, 72, 40, "Home 9",                   "home",        "thatch", "shape=hip smoke=1"),
    "homestead": (52, 26, 61, 31, "Northern Homestead",       "home",        "wood",   "shape=gable smoke=1"),
    "item":      (27, 54, 35, 59, "Item Shop",                "shop_item",   "red",    "awning=1 shape=gable smoke=1"),
    "weapon":    (50, 54, 59, 59, "Weapon Shop",              "shop_weapon", "dark",   "forge=north shape=hip"),
    "tavern":    (40, 67, 52, 73, "Tavern & Trading Company", "tavern",      "wood",   "shape=gable timber=1 smoke=1"),
    "inn":       (58, 64, 71, 73, "Tidewell Inn & Tavern",    "inn",         "wood",   "shape=wings timber=1 smoke=1"),
}
BUILDINGS = {k: v[:4] for k, v in BUILDING_TABLE.items()}
for name, (x0, y0, x1, y1) in BUILDINGS.items():
    h = BLUFF_H if name in ("hero", "home6") else 0
    rect(x0, y0, x1, y1, "H", h)

ROAD = "SDP"


def door_side(x0, y0, x1, y1):
    """Mirror of ACMArea::FindHouses: side whose middle third is nearest a road (never north)."""
    best, best_d = None, 99
    w, h = x1 - x0 + 1, y1 - y0 + 1
    mx0, mx1 = x0 + w // 3, x1 - w // 3
    my0, my1 = y0 + h // 3, y1 - h // 3
    sides = {
        "S": [(x, y1 + 1, 0, 1) for x in range(mx0, mx1 + 1)],
        "E": [(x1 + 1, y, 1, 0) for y in range(my0, my1 + 1)],
        "W": [(x0 - 1, y, -1, 0) for y in range(my0, my1 + 1)],
    }
    for side in "SEW":
        for sx, sy, dx, dy in sides[side]:
            for step in range(4):
                x, y = sx + dx * step, sy + dy * step
                if inb(x, y) and terrain[y][x] in ROAD:
                    if step + 1 < best_d:
                        best, best_d = side, step + 1
                    break
    return best or "S"


def door_tile(name):
    x0, y0, x1, y1 = BUILDINGS[name]
    s = door_side(x0, y0, x1, y1)
    if s == "S":
        return (x0 + (x1 - x0 + 1) // 2, y1 + 1)
    if s == "E":
        return (x1 + 1, y0 + (y1 - y0 + 1) // 2)
    return (x0 - 1, y0 + (y1 - y0 + 1) // 2)


# Door sides are fixed now, before yards and paths change what lies next to the houses.
DOORS = {name: (door_side(*BUILDINGS[name]), door_tile(name)) for name in BUILDINGS}

# =============================================================================================
# Harbor: west dock, cargo deck, L-shaped pier.
# =============================================================================================
for y in (60, 61, 62):
    for x in range(14, W):
        if terrain[y][x] in "W" and x <= west_coast(y):
            setc(x, y, "K", 0)
for y in range(76, 83):              # Cargo Deck & Holding Area (planks only over the water)
    for x in range(31, 54):
        if terrain[y][x] == "W":
            setc(x, y, "K", 0)
rect(31, 83, 35, 92, "K", 0)         # south leg
rect(31, 88, 49, 92, "K", 0)         # east leg

# =============================================================================================
# Trees in natural clumps (broadleaf and evergreen mixed: the game picks per tree), meadow
# flowers and tall grass in patches.
# =============================================================================================
def near(x, y, chars, r):
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if inb(x + dx, y + dy) and terrain[y + dy][x + dx] in chars:
                return True
    return False


for y in range(H):
    for x in range(W):
        if terrain[y][x] != "G":
            continue
        core = 13 <= x <= 74 and 34 <= y <= 79
        if core:
            continue
        if near(x, y, "DPBZSHMVXNQK", 1) or near(x, y, "Ww", 0):
            continue
        clump = smooth_noise(x, y, 4.5, 42) * 0.7 + smooth_noise(x, y, 2.2, 43) * 0.3
        dense = x >= 90 or (x >= 86 and y > 32) or (y <= 14 and 50 <= x <= 78)
        thr = 0.42 if dense else (0.5 if (y < 34 or x > 74) else 0.62)
        if clump > thr and hash_noise(x, y, 41) < 0.2 + (clump - thr) * 3.0:
            setc(x, y, "E")
        elif clump < 0.3 and hash_noise(x, y, 44) < 0.25:
            setc(x, y, "g")              # flowers in the clearings
        elif 0.3 <= clump < 0.36 and hash_noise(x, y, 45) < 0.5:
            setc(x, y, "T")              # tall grass at the woods' edge
# Clumps of shade trees inside the core.
for cx, cy, n in [(37, 30, 3), (49, 24, 4), (64, 29, 3), (15, 31, 4), (21, 30, 5), (29, 30, 4), (44, 24, 3),
                  (57, 23, 3), (68, 24, 4), (24, 73, 3), (72, 41, 2), (73, 52, 2), (11, 33, 3), (68, 32, 3)]:
    for k in range(n * 3):
        x = cx + int((hash_noise(cx * 7 + k, cy, 46) - 0.5) * 4.2)
        y = cy + int((hash_noise(cx, cy * 7 + k, 47) - 0.5) * 3.4)
        if inb(x, y) and terrain[y][x] in "Gg" and not near(x, y, "DPHBZMVQ", 1) and hash_noise(x, y, 48) < 0.6:
            setc(x, y, "E")
# Nothing tall in front of the gate tunnel's open side.
rect(74, 63, 82, 69, "G", only="ET")
# Keep the falls' pools clear of trees, so the falls show from the game camera.
for fx, fy in FALL_A + [FALL_B]:
    for dy in range(1, 5):
        for dx in range(-2, 3):
            if inb(fx + dx, fy + dy) and terrain[fy + dy][fx + dx] in "ET":
                setc(fx + dx, fy + dy, "G")
rect(88, 36, 90, 39, "T", only="G")
rect(76, 70, 78, 73, "T", only="G")
rect(14, 18, 17, 20, "T", only="G")

# =============================================================================================
# Spawns (every v0.7 type kept) and [props] (new, for phase 2).
# =============================================================================================
spawns = [
    # Waterfalls (v0.8 pass 2): the stream's head pours two wide off the north cliff; a spring
    # drops one wide off the Watchtower plateau into the brook that joins it.
    *[("Waterfall", x, y) for x, y in FALL_A], ("Waterfall", *FALL_B),
    ("Start", 22, 39),                 # New Game: inside the Hero's House, on the clear way in from its door
    ("Entry_Meadow", TUNNEL_X0 + 1, 61),   # arriving from the Meadow: the town end of the tunnel
    ("Tunnel", TUNNEL_X0, 60), ("Tunnel", TUNNEL_X0 + 4, 62),
    ("NPC_Elder", 41, 56),             # the plaza, by the Memory Crystal
    ("NPC_Guard", 73, 59),
    ("NPC_Shopkeeper", 31, 56),
    ("NPC_Smith", 55, 56),
    ("NPC_Innkeeper", 66, 65),         # v0.8 pass 2: inside the inn, behind the bar
    ("NPC_Villager", 45, 64),          # v0.7 order kept: variant 0..3 keep their looks and lines
    ("NPC_Villager", 24, 58),
    ("NPC_Villager", 45, 33),          # variant 2, the late stroller
    ("NPC_Villager", 28, 76),
    ("BoatNS", 18, 57),
    ("BoatNS", 28, 85),
    ("BoatEW", 40, 84), ("BoatEW", 47, 84), ("BoatEW", 43, 86),
    ("CargoDeck", 49, 78),             # raised 4 x 5 deck at the east end of the cargo dock
    ("ChestHidden", 28, 69),           # Home 4 (keeps chest id Tidewell_36_34)
    ("Lamp", 39, 55), ("Lamp", 47, 55), ("Lamp", 39, 65), ("Lamp", 47, 65),
    ("Lamp", 73, 63), ("Lamp", 73, 59), ("Lamp", 25, 59), ("Lamp", 36, 41), ("Lamp", 60, 44),
    ("Lamp", 26, 54), ("Lamp", 53, 66), ("Lamp", 39, 76), ("Lamp", 57, 76),
    ("Sign", 72, 63),                  # by the east gate (text: [props] SignText)
    ("Sign", 42, 3), ("Sign", 79, 3), ("Sign", 25, 63), ("Sign", 39, 18),
    ("Sign", 71, 41),                  # by the side gate out to the Eastern Meadow Trail
    ("NPC_Fisher", 49, 90),            # the fishing boy at the end of the pier's east leg
    ("NPC_Fisher", 35, 85),            # his sister on the south leg, over the boat slips
    ("DockCleatN", 18, 60), ("DockBarrels", 20, 62), ("DockCrates", 16, 62),
    ("DockCleatW", 31, 86), ("DockCleatE", 35, 90),
    ("DockCrates", 34, 79), ("DockBarrels", 38, 79), ("DockCrates", 44, 80), ("DockCleatN", 40, 88),
    ("Cat", 40, 63), ("Cat", 57, 74), ("Chicken", 64, 41), ("Chicken", 60, 37), ("Dog", 48, 61),
    ("Birds", 44, 57), ("Gulls", 24, 61), ("Gulls", 42, 77), ("Gulls", 62, 77),
    ("Fish", 10, 50), ("Fish", 27, 90), ("Fish", 60, 86), ("Fish", 45, 8),
    # v0.8 pass 2: the planned townsfolk.
    ("NPC_Stablehand", 66, 51),        # in the paddock by the Horse Stable
    ("NPC_Dockmaster", 33, 80),        # on the cargo deck, by the crane
    ("NPC_Trader", 47, 72),            # the Trading Company's desk, inside the tavern
]

# Rectangles and points for phase 2. kind: home | shop_item | shop_weapon | inn | tavern | scenery.
props = [
    # Buildings (every H cluster), from the building table above.
    *[("Building", *v[:4], ('name="%s" kind=%s roof=%s %s' % (v[4], v[5], v[6], v[7])).strip()) for v in BUILDING_TABLE.values()],
    ("Manor", 23, 2, 35, 10, 'name="Town Sage\'s House" kind=scenery locked=1 dome=1'),
    ("Watchtower", 66, 3, 70, 7, 'name="North Watchtower" kind=scenery locked=1 round=1'),
    ("Stable", 67, 45, 72, 48, 'name="Horse Stable" kind=scenery'),
    ("GatehouseTower", 74, 57, 76, 59, 'gate="East Gate"'),
    ("GateArch", 74, 60, 74, 62, 'note="the gate arch, in front of the tunnel mouth"'),
    ("SideGate", 74, 42, 74, 43, 'note="small arch in the town wall, out to the Eastern Meadow Trail"'),
    ("Wall", 74, 34, 74, 56, 'tile=Q'), ("Wall", 74, 63, 74, 76, 'tile=Q'),
    ("Stairs", 27, 13, 29, 17, 'style=stone'), ("Stairs", 60, 14, 62, 18, 'style=stone'), ("Stairs", 29, 42, 31, 44, 'style=stone'),
    ("Well", 46, 54, 46, 54, 'name="Town Well"'),
    ("Trough", 48, 38, 49, 38, ''),
    ("MarketStall", 49, 63, 50, 64, 'awning=green'), ("MarketStall", 52, 63, 53, 64, 'awning=red'),
    ("Awning", 34, 59, 35, 59, 'building=item stripes=red'),
    ("Crane", 31, 77, 31, 77, 'on=cargo dock'),
    ("Crates", 33, 78, 36, 79, 'note="holding area cargo"'),
    ("Ship", 33, 93, 49, 97, 'name="Multi-Masted Cargo Ship" static=1 masts=3 blocks=1'),
    ("OutdoorTables", 59, 74, 70, 75, 'building=inn'),
    ("BarrelsCart", 50, 74, 53, 75, 'building=tavern'),
    ("Horse", 68, 50, 68, 50, ''), ("Horse", 70, 51, 70, 51, ''),
    # Barrels, crates and carts about town (v0.8 pass 2).
    ("Barrels", 26, 57, 26, 57, ''), ("Barrels", 60, 57, 60, 57, ''), ("Barrels", 62, 29, 62, 29, ''),
    ("Barrels", 72, 70, 72, 71, ''), ("Barrels", 65, 45, 65, 45, ''), ("Barrels", 56, 63, 56, 63, ''),
    ("Crates", 57, 74, 58, 75, 'note="by the inn kitchen"'), ("BarrelsCart", 34, 72, 37, 73, 'note="by Home 4"'),
    ("BarrelsCart", 64, 31, 67, 32, 'note="by the Homestead"'),
    ("FallenTree", 39, 1, 42, 2, 'reason="A storm-felled oak blocks the old stream path. The woodcutters are on it."'),
    ("Rockslide", 80, 1, 83, 2, 'reason="Rockslide! The north road is buried until the miners clear it."'),
    ("SignText", 72, 63, 72, 63, 'yaw=0 text="East: the East Gate tunnel to Brackenfold Meadow.|North, by the side gate: the Eastern Meadow Trail.|West: the plaza and the harbor."'),
    ("SignText", 42, 3, 42, 3, 'yaw=0 text="Path closed: a storm-felled oak lies across it."'),
    ("SignText", 79, 3, 79, 3, 'yaw=0 text="North road closed: rockslide."'),
    ("SignText", 25, 63, 25, 63, 'yaw=180 text="West dock.|East: the Crystal Plaza."'),
    ("SignText", 71, 41, 71, 41, 'yaw=0 text="West: Tidewell.|East, through the side gate: the Eastern Meadow Trail.|South: the East Gate tunnel to Brackenfold Meadow."'),
    ("Arrival", TUNNEL_X0 + 1, 61, TUNNEL_X0 + 1, 61, 'from=Meadow yaw=180 note="out of the tunnel, facing west into town"'),
    ("SignText", 39, 18, 39, 18, 'yaw=0 text="West: Observatory Ridge.|East: the Eastern Meadow Trail.|South: Tidewell."'),
    ("LegacySave", 43, 59, 43, 59, 'note="v0.7 saves in Tidewell respawn beside this crystal"'),
]

# =============================================================================================
# Yards (v0.8 pass 2): a path from each home's door out to the road, flower beds along the
# front wall, and a fence or a hedge round the yard (two tiles out, open where the path runs).
# Spawn and prop tiles are left alone.
# =============================================================================================
RESERVED = {(x, y) for _, x, y in spawns}
for p in props:
    if p[0] in ("Trough", "Well", "Barrels", "BarrelsCart", "Crates", "SignText", "Horse"):
        for yy in range(p[2], p[4] + 1):
            for xx in range(p[1], p[3] + 1):
                RESERVED.add((xx, yy))
YARDS = {"hero": "fence", "home6": "fence", "home1": "hedge", "home8": "fence", "home9": "fence",
         "home7": "fence", "homestead": "fence", "home2": "hedge", "home5": "hedge", "home3": "fence",
         "home4": "fence"}
hedge_tiles = set()
STEP = {"S": (0, 1), "E": (1, 0), "W": (-1, 0)}
for name, style in YARDS.items():
    x0, y0, x1, y1 = BUILDINGS[name]
    side, (dx0, dy0) = DOORS[name]
    sx, sy = STEP[side]
    yard_path = set()
    x, y = dx0, dy0
    for _ in range(6):
        if not inb(x, y) or terrain[y][x] in "PS" or (terrain[y][x] == "D" and (x, y) != (dx0, dy0) and (x, y) not in yard_path):
            break
        if terrain[y][x] in "GgTE":
            setc(x, y, "D")
        yard_path.add((x, y))
        x, y = x + sx, y + sy
    fx0, fy0, fx1, fy1 = x0 - 2, y0 - 2, x1 + 2, y1 + 2
    for y in range(fy0, fy1 + 1):
        for x in range(fx0, fx1 + 1):
            if not inb(x, y) or (x, y) in RESERVED or (x, y) in yard_path or terrain[y][x] not in "GgTE":
                continue
            ring = x in (fx0, fx1) or y in (fy0, fy1)
            if not ring:
                front = (side == "S" and y == y1 + 1) or (side == "E" and x == x1 + 1) or (side == "W" and x == x0 - 1)
                if front or hash_noise(x, y, 61) < 0.3:
                    setc(x, y, "g")          # flower bed
                elif terrain[y][x] in "ET":
                    setc(x, y, "G")
                continue
            # Keep a gap in the ring beside the door path too (a gate).
            if any((x + ex, y + ey) in yard_path for ex, ey in ((1, 0), (-1, 0), (0, 1), (0, -1))) and (side == "S") == (y == fy1):
                continue
            if style == "fence":
                setc(x, y, "F")
            else:
                setc(x, y, "G")
                hedge_tiles.add((x, y))
# Hedges as props: runs of hedge tiles along rows and columns.
def runs(cells, horiz):
    out, cells = [], sorted(cells, key=(lambda c: (c[1], c[0])) if horiz else (lambda c: (c[0], c[1])))
    for c in cells:
        if out and ((horiz and out[-1][1][1] == c[1] and out[-1][1][0] + 1 == c[0]) or
                    (not horiz and out[-1][1][0] == c[0] and out[-1][1][1] + 1 == c[1])):
            out[-1][1] = c
        else:
            out.append([c, c])
    return out
row_cells = {c for c in hedge_tiles if (c[0] - 1, c[1]) in hedge_tiles or (c[0] + 1, c[1]) in hedge_tiles}
col_cells = hedge_tiles - row_cells
for (ax, ay), (bx, by) in runs(row_cells, True) + runs(col_cells, False):
    props.append(("Hedge", ax, ay, bx, by, ""))

# The Homestead's vegetable patch, fenced, with a gate on the lane side.
rect(65, 26, 69, 30, "F", only="GgTE")
rect(66, 27, 68, 29, "V")
setc(67, 30, "G")

# Bridges: each cluster of B tiles; the one on the north-south road is the stone Arch Bridge.
seen_b = set()
for y in range(H):
    for x in range(W):
        if terrain[y][x] != "B" or (x, y) in seen_b:
            continue
        q, cl = [(x, y)], []
        seen_b.add((x, y))
        while q:
            cx, cy = q.pop()
            cl.append((cx, cy))
            for ex, ey in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = cx + ex, cy + ey
                if inb(nx, ny) and terrain[ny][nx] == "B" and (nx, ny) not in seen_b:
                    seen_b.add((nx, ny))
                    q.append((nx, ny))
        bx0, by0 = min(c[0] for c in cl), min(c[1] for c in cl)
        bx1, by1 = max(c[0] for c in cl), max(c[1] for c in cl)
        if bx0 <= 38 and bx1 >= 36 and by0 >= 18:
            props.append(("ArchBridge", bx0, by0, bx1, by1, 'note="the north-south road over the stream"'))
        else:
            props.append(("Footbridge", bx0, by0, bx1, by1, 'note="wooden bridge"'))
# Small drops in the stream: a ledge of stones across it with white water.
for rx, ry, along_x in RAPIDS:
    if near(rx, ry, "B", 3):
        continue
    if along_x:
        props.append(("Rapids", rx, ry - 2, rx, ry + 2, "across=y"))
    else:
        props.append(("Rapids", rx - 2, ry, rx + 2, ry, "across=x"))

# =============================================================================================
# Validation: spawn tiles, doors and reachability.
# =============================================================================================
for name, x, y in spawns:
    t = terrain[y][x]
    if name.startswith("Boat"):
        ok = t == "W"
    elif name.startswith("Dock") or name in ("NPC_Fisher", "CargoDeck"):
        ok = t == "K"
    elif name == "Fish":
        ok = t in "Ww"
    elif name == "Waterfall":
        ok = t == "R" and terrain[y + 1][x] in "Ww"
    elif name in ("Tunnel", "Entry_Meadow"):
        ok = t in "NX"
    else:
        ok = t in "GgSDPTZ" or (name in ("Gulls", "Birds", "NPC_Dockmaster") and t == "K") or (
            name in ("NPC_Shopkeeper", "NPC_Smith", "NPC_Innkeeper", "NPC_Trader", "ChestHidden", "Start") and t == "H")
    if not ok:
        raise SystemExit(f"{name} at {x},{y} is on '{t}'")
for x in range(TUNNEL_X0, TUNNEL_X0 + 4):   # the tunnel floor
    for y in range(60, 63):
        assert terrain[y][x] == "N"
# CargoDeck: its 4 x 5 tiles must be planks.
for yy in range(78, 83):
    for xx in range(49, 53):
        assert terrain[yy][xx] == "K", (xx, yy, terrain[yy][xx])

WALK = set("GgTSDPYKBZXNVw")


def walkable(x, y):
    return inb(x, y) and terrain[y][x] in WALK and (x, y) not in hedge_tiles


def bfs(start):
    seen = {start}
    q = deque([start])
    while q:
        x, y = q.popleft()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if (nx, ny) in seen or not walkable(nx, ny):
                continue
            if height[ny][nx] != height[y][x] and terrain[ny][nx] != "Z" and terrain[y][x] != "Z":
                continue
            seen.add((nx, ny))
            q.append((nx, ny))
    return seen


reach = bfs((22, 41))                  # the street outside the Hero's House (Start is inside it)
problems = []
for name in BUILDINGS:
    d = door_tile(name)
    if (door_side(*BUILDINGS[name]), d) != DOORS[name]:
        problems.append(f"door of {name} moved from {DOORS[name]} to {d}")
    if d not in reach:
        problems.append(f"door of {name} at {d} unreachable")
for name, x, y in spawns:
    if name == "Start":
        hx0, hy0, hx1, hy1 = BUILDINGS["hero"]
        if not (hx0 < x < hx1 and hy0 < y <= hy1) or door_tile("hero") != (x, y + 2):
            problems.append(f"Start at {x},{y} is not on the way in from the Hero's House door {door_tile('hero')}")
        continue
    if name.startswith("NPC_") or name in ("Sign", "Lamp"):
        if name in ("NPC_Shopkeeper", "NPC_Smith", "NPC_Innkeeper", "NPC_Trader"):
            continue
        if (x, y) not in reach:
            problems.append(f"{name} at {x},{y} unreachable")
for tx, ty in [(28, 12), (61, 12), (40, 1), (81, 1), (80, 95), (43, 58), (49, 91), (17, 61)]:
    if (tx, ty) not in reach:
        problems.append(f"place {tx},{ty} unreachable")
if problems:
    raise SystemExit("\n".join(problems))

for name, (x0, y0, x1, y1) in BUILDINGS.items():
    print(f"{name:10s} {x1 - x0 + 1:2d}x{y1 - y0 + 1:<2d} door {door_side(x0, y0, x1, y1)} at {door_tile(name)}")
print(f"reachable walkable tiles from Start: {len(reach)}")

shallows.LAND = set(shallows.LAND) | set("QVMNZB")
shallows.mark_shallows(terrain, rings=2)   # wadeable strip along every bank (the stream becomes all shallows)

out = os.path.join(os.path.dirname(__file__), "..", "Content", "MapData", "Tidewell.txt")
with open(out, "w", newline="\n") as f:
    f.write("# Tidewell v0.8 (v2) - generated by Tools/gen_tidewell_v2.py, safe to hand-edit\n")
    f.write(f"[size]\n{W} {H}\n")
    f.write("[terrain]\n")
    for row in terrain:
        f.write("".join(row) + "\n")
    f.write("[height]\n")
    for row in height:
        f.write("".join(str(min(9, h)) for h in row) + "\n")
    f.write("[spawns]\n")
    for name, x, y in spawns:
        f.write(f"{name} {x} {y}\n")
    f.write("[margin]\n")
    f.write("N R 6\nE R 6\nS W 0\nW W 0\n")
    f.write("[exits]\n")
    f.write("X Meadow\n")
    f.write("# [props]: read by phase 2 C++ (ignored by the v0.7 loader). <Type> <x0> <y0> <x1> <y1> [key=value]\n")
    f.write("[props]\n")
    for p in props:
        f.write(" ".join(str(v) for v in p if v != "") + "\n")
print("wrote", os.path.abspath(out))
