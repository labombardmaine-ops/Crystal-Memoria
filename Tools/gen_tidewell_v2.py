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

# Where the timber tunnel to Brackenfold Meadow is (same 5 x 3 tunnel and mid-tunnel wipe either way):
#   True:  in the East Gate itself (Matt's Tidewell.jpg: "East gate tunnel to the Meadow").
#   False: the v0.8 draft: a real gate, the road on across the trail to a tunnel in the east ridge.
GATE_TUNNEL = True
TUNNEL_X0 = 75 if GATE_TUNNEL else 95   # first tunnel floor column; the exit column is TUNNEL_X0 + 4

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
# Coast: sea to the west and south, sandy beaches.
# =============================================================================================
WEST_SEA = [(0, 4), (10, 5), (20, 8), (26, 10), (29, 11), (33, 12), (44, 12), (46, 21), (99, 21)]
WEST_SAND = [(0, 7), (10, 8), (20, 6), (28, 2), (33, 1), (44, 1), (46, 4), (99, 4)]


def west_coast(y):
    """Last sea column on row y."""
    return int(lerp_pts(WEST_SEA, y) + smooth_noise(0, y, 5, 3) * 1.6)


def south_coast(x):
    """First sea row in column x (the harbor bay and the south-east beach)."""
    if x <= 69:
        return 78 + int(smooth_noise(x, 0, 6, 4) * 1.6)
    if x <= 86:
        return 98
    return 100   # forest down to the edge; the sea margin lies beyond


for y in range(H):
    wc = west_coast(y)
    sand = int(lerp_pts(WEST_SAND, y))
    for x in range(W):
        sc = south_coast(x)
        if x <= wc or y >= sc:
            setc(x, y, "W", 0)
        elif x <= wc + sand:
            setc(x, y, "S", 0)
        elif x <= 69 and y >= sc - 3:
            setc(x, y, "S", 0)           # the town's south beach, three rows deep

# South-east beach at the end of the Eastern Meadow Trail.
for x in range(72, 87):
    for y in range(92 + int(smooth_noise(x, 1, 4, 5) * 2), 98):
        setc(x, y, "S", 0)

# Low rocky shore on the bay's east side (x 70-71), and the far west rocks the sea falls pour from.
rect(70, 74, 71, 97, "R", 2)
rect(0, 0, 3, 0, "R", 7)

# =============================================================================================
# North: Observatory Ridge (the Town Sage's domed house) and the Watchtower plateau.
# =============================================================================================
def plateau(top, ring_w, top_h, ring_h, seed):
    """top: set of (x, y) at height top_h; a rock ring ring_w wide around it (not over water)."""
    for x, y in top:
        setc(x, y, "G", top_h)
    for x, y in top:
        for dy in range(-ring_w, ring_w + 1):
            for dx in range(-ring_w, ring_w + 1):
                nx, ny = x + dx, y + dy
                if inb(nx, ny) and (nx, ny) not in top and terrain[ny][nx] not in "Ww":
                    setc(nx, ny, "R", ring_h + int(smooth_noise(nx, ny, 3, seed) * 2))


sage_top = {(x, y) for y in range(0, 13) for x in range(int(10 + y * 0.3) + 2, 38)}
plateau(sage_top, 2, 4, 5, 11)
tower_top = {(x, y) for y in range(0, 14) for x in range(52, int(76 - y * 0.7))}
plateau(tower_top, 2, 4, 5, 12)

# Stone stairs down the ridge's south face (wooden 'Z' tiles for now; see [props] Stairs).
rect(26, 11, 30, 12, "D", 4)       # apron in front of the Sage's door
rect(27, 13, 29, 16, "Z", 2)       # 2 m down over four tiles
rect(60, 12, 62, 13, "D", 4)       # watchtower apron
rect(60, 14, 62, 17, "Z", 2)

# Second wooded plateau east of the trail (scenery, no way up).
east_top = {(x, y) for y in range(23, 31) for x in range(84 + (1 if y < 25 else 0), 100)}
plateau(east_top, 2, 3, 4, 13)

# =============================================================================================
# The stream: from a waterfall at the north edge, past the Footbridge, under the Arch Bridge,
# out to the west coast.
# =============================================================================================
STREAM = [(47.5, 1), (47.5, 8), (46.8, 14), (46.5, 17.5), (43.5, 21), (39.5, 22.5), (36.5, 23.5),
          (31, 25.5), (24, 26.5), (17, 27.5), (11, 28.5), (8, 28.5)]
stream_tiles = stamp_line(STREAM, 1.45, lambda x, y: setc(x, y, "W", 0))
rect(46, 0, 48, 0, "R", 6)          # the rock the stream pours from

# =============================================================================================
# Paths outside the core (dirt) and the bridges.
# =============================================================================================
def path(pts, width, t="D"):
    def put(x, y):
        if terrain[y][x] in "Ww":
            setc(x, y, "B", 0)       # a bridge where a path crosses water
        elif terrain[y][x] not in "RZ" or height[y][x] == 0:
            setc(x, y, t, 0)
    stamp_line(pts, width / 2.0, put)


path([(37, 34.5), (37, 17.5)], 3)                     # core north side -> Arch Bridge -> junction
path([(37, 17.5), (28, 17.5)], 2.2)                   # junction -> the Sage's stairs
path([(40.5, 18), (40.5, 0)], 2.2)                     # north along the stream's west bank
path([(37, 19.5), (44, 19.5), (49, 20.5), (60, 20.5), (70, 21.5), (79, 22)], 2.6)   # Footbridge -> NE junction
path([(61, 18), (61, 20)], 2.2)                        # to the watchtower stairs
path([(81, 22), (81.5, 10), (81.5, 0)], 2.6)            # north trail (closed by a rockslide)
TRAIL = [(80, 22), (80, 34), (80.5, 46), (84.5, 52), (85, 64), (84.5, 76), (82, 86), (80.5, 93)]
path(TRAIL, 3)                                         # Eastern Meadow Trail -> south-east beach

# The Arch Bridge is the N-S road's crossing; the Footbridge the E-W path's (both B tiles).

# Pond by the north-east junction.
for y in range(16, 25):
    for x in range(80, 93):
        if ((x + 0.5 - 86) / 3.6) ** 2 + ((y + 0.5 - 20.3) / 2.4) ** 2 < 1.0 + (smooth_noise(x, y, 3, 21) - 0.5) * 0.4:
            setc(x, y, "W", 0)

# =============================================================================================
# The east ridge (scenery). v0.8 (Matt): the Meadow is reached through the East Gate tunnel,
# built further down with the gatehouse.
# =============================================================================================
for y in range(46, 77):
    for x in range(91, W):
        setc(x, y, "R", 6 + int(smooth_noise(x, y, 4, 9) * 3))

# =============================================================================================
# The town core.
# =============================================================================================
# Hero's bluff over the west beach (height 2) with stairs down its south side.
bluff_top = {(x, y) for y in range(34, 43) for x in range(15, 35)}
plateau(bluff_top, 1, 2, 3, 14)
rect(15, 41, 34, 42, "D", 2)        # lane in front of the two bluff houses
rect(29, 43, 31, 44, "Z", 1)        # wooden stairs: 1 m over two tiles
rect(22, 45, 35, 46, "D", 0)        # lane at the foot of the bluff, beach -> main road

# Town fence (north side, outside row 2) and the east wall with its gatehouse.
rect(39, 34, 73, 34, "F")
rect(74, 34, 74, 56, "Q")
rect(74, 66, 74, 76, "Q")
rect(74, 77, 74, 90, "F")

# Streets (P = cobbles) and lanes (D).
rect(26, 60, 76, 62, "P")           # main road: west dock -> plaza -> east gate
rect(36, 35, 38, 77, "P")           # north side -> plaza -> cargo deck
rect(36, 42, 63, 44, "P")           # street A (south of row 2)
rect(26, 52, 63, 53, "P")           # street B (south of row 3)
rect(47, 42, 49, 53, "P")           # between Home 5 and Home 3
rect(61, 42, 63, 60, "P")           # east street down to the main road
rect(39, 32, 63, 33, "D")           # lane in front of Home 7 and the Northern Homestead
rect(64, 32, 79, 33, "D")           # ...and on east, outside the wall's north end, to the Eastern Meadow Trail
rect(50, 22, 51, 31, "D")           # Homestead lane up to the Footbridge path
rect(54, 67, 56, 76, "D")           # between the Tavern and the Inn, down to the beach
rect(22, 60, 25, 62, "S")           # the main road meets the beach

# Crystal Plaza and the market square.
rect(39, 54, 47, 65, "P")
setc(43, 59, "Y", 0)
rect(48, 63, 55, 66, "P")

# Gatehouse: two towers either side of the road (props on M), the road through it.
rect(74, 57, 76, 59, "M")
rect(74, 63, 76, 65, "M")
if GATE_TUNNEL:
    rect(74, 60, 74, 62, "P")       # the gate's arch, in front of the tunnel mouth
    # The tunnel's mouth is between the towers; it runs east into a rocky knoll so its far end is
    # never seen from the trail.
    rect(77, 56, 81, 66, "R", 6)
else:
    rect(74, 60, 76, 62, "P")       # the road through the gate
    path([(76, 61), (TUNNEL_X0, 61)], 3)   # east gate -> across the trail -> tunnel
    rect(91, 60, 94, 62, "D", 0)    # a rock cut from the trail to the tunnel mouth
    for y in range(63, 69):         # low rock south of the cut and tunnel: never hides the hero
        for x in range(91, W):
            if terrain[y][x] == "R":
                height[y][x] = 2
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
rect(23, 2, 35, 10, "M", 4)          # the Town Sage's House (Observatory Ridge)
rect(66, 3, 70, 7, "M", 4)           # North Watchtower

# Houses (H clusters): THE building table. One line per building; to renumber or rename a home,
# change its display name here (the key is only the generator's handle). Columns: x0 y0 x1 y1
# (inclusive tiles), display name, interior kind (home | shop_item | shop_weapon | tavern | inn),
# roof colour (red blue slate teal orange dark thatch wood), extra [props] flags.
BUILDING_TABLE = {
    "hero":      (18, 35, 25, 40, "Hero's House",             "home",        "blue",   "start=1"),
    "home1":     (40, 36, 46, 40, "Home 1",                   "home",        "red",    ""),
    "home2":     (27, 47, 34, 51, "Home 2",                   "home",        "blue",   ""),
    "home3":     (52, 46, 59, 51, "Home 3",                   "home",        "slate",  ""),
    "home4":     (26, 64, 34, 70, "Home 4",                   "home",        "slate",  "hidden_chest=1"),
    "home5":     (39, 45, 46, 51, "Home 5",                   "home",        "red",    "steps=1"),
    "home6":     (28, 35, 33, 40, "Home 6",                   "home",        "orange", ""),
    "home7":     (41, 27, 48, 31, "Home 7",                   "home",        "slate",  ""),
    "home8":     (51, 35, 59, 40, "Home 8",                   "home",        "dark",   ""),
    "home9":     (65, 35, 72, 40, "Home 9",                   "home",        "thatch", ""),
    "homestead": (52, 26, 61, 31, "Northern Homestead",       "home",        "wood",   ""),
    "item":      (27, 54, 35, 59, "Item Shop",                "shop_item",   "red",    "awning=1"),
    "weapon":    (50, 54, 59, 59, "Weapon Shop",              "shop_weapon", "dark",   "forge=north"),
    "tavern":    (40, 67, 52, 73, "Tavern & Trading Company", "tavern",      "wood",   ""),
    "inn":       (58, 64, 71, 73, "Tidewell Inn & Tavern",    "inn",         "wood",   ""),
}
BUILDINGS = {k: v[:4] for k, v in BUILDING_TABLE.items()}
for name, (x0, y0, x1, y1) in BUILDINGS.items():
    h = 2 if name in ("hero", "home6") else 0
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


# Fenced yards with flowers around some homes (fence ring two tiles out, gap at the door).
for name in ("home7", "homestead", "home2", "home3", "home4", "home8"):
    x0, y0, x1, y1 = BUILDINGS[name]
    side = door_side(x0, y0, x1, y1)
    fx0, fy0, fx1, fy1 = x0 - 2, y0 - 2, x1 + 2, y1 + 2
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    for y in range(fy0, fy1 + 1):
        for x in range(fx0, fx1 + 1):
            if not inb(x, y) or terrain[y][x] not in "Gg":
                continue
            on_ring = x in (fx0, fx1) or y in (fy0, fy1)
            if on_ring:
                gap = ((side == "S" and y == fy1 and abs(x - cx) <= 1) or
                       (side == "E" and x == fx1 and abs(y - cy) <= 1) or
                       (side == "W" and x == fx0 and abs(y - cy) <= 1))
                if not gap:
                    setc(x, y, "F")
            elif hash_noise(x, y, 61) < 0.45:
                setc(x, y, "g")

# Flower beds on the bluff and around the plaza.
for y in range(35, 41):
    for x in range(15, 35):
        if terrain[y][x] == "G" and hash_noise(x, y, 63) < 0.35:
            setc(x, y, "g")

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
# Trees and tall grass.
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
        n = hash_noise(x, y, 41)
        f = smooth_noise(x, y, 6, 42)
        core = 13 <= x <= 74 and 34 <= y <= 78
        if core:
            continue
        dense = x >= 92 or (x >= 86 and y > 32) or (y <= 15 and 52 <= x <= 76)
        if near(x, y, "DPBZSHMVXNQK", 1) or near(x, y, "Ww", 0):
            continue
        p = 0.55 if dense else (0.30 if y < 34 or x > 74 else 0.12)
        if n < p * (0.6 + f):
            setc(x, y, "E")
# A few shade trees inside the core.
for x, y in [(37, 30), (49, 25), (64, 29), (66, 33), (15, 31), (19, 30), (24, 31), (29, 30),
             (44, 24), (57, 24), (68, 24), (34, 72), (24, 73), (72, 41), (73, 52), (50, 46)]:
    if terrain[y][x] in "Gg":
        setc(x, y, "E")
rect(88, 36, 90, 39, "T", only="G")
rect(76, 70, 78, 73, "T", only="G")
rect(14, 18, 17, 20, "T", only="G")

# =============================================================================================
# Spawns (every v0.7 type kept) and [props] (new, for phase 2).
# =============================================================================================
spawns = [
    # Waterfalls: a three-wide fall where the stream enters, two narrow ones into the sea (NW).
    ("Waterfall", 46, 0), ("Waterfall", 47, 0), ("Waterfall", 48, 0),
    ("Waterfall", 1, 0), ("Waterfall", 2, 0),
    ("Start", 22, 39),                 # New Game: inside the Hero's House, on the clear way in from its door
    ("Entry_Meadow", TUNNEL_X0 + 1, 61),   # arriving from the Meadow: the town end of the tunnel
    ("Tunnel", TUNNEL_X0, 60), ("Tunnel", TUNNEL_X0 + 4, 62),
    ("NPC_Elder", 41, 56),             # the plaza, by the Memory Crystal
    ("NPC_Guard", 73, 59),
    ("NPC_Shopkeeper", 31, 56),
    ("NPC_Smith", 55, 56),
    ("NPC_Innkeeper", 61, 75),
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
    ("Sign", 65, 31),                  # where the town's north lane heads out to the Eastern Meadow Trail
    ("NPC_Fisher", 49, 90),            # the fishing boy at the end of the pier's east leg
    ("NPC_Fisher", 35, 85),            # his sister on the south leg, over the boat slips
    ("DockCleatN", 18, 60), ("DockBarrels", 20, 62), ("DockCrates", 16, 62),
    ("DockCleatW", 31, 86), ("DockCleatE", 35, 90),
    ("DockCrates", 34, 79), ("DockBarrels", 38, 79), ("DockCrates", 44, 80), ("DockCleatN", 40, 88),
    ("Cat", 40, 63), ("Cat", 57, 74), ("Chicken", 64, 41), ("Chicken", 60, 37), ("Dog", 48, 61),
    ("Birds", 44, 57), ("Gulls", 24, 61), ("Gulls", 42, 77), ("Gulls", 62, 77),
    ("Fish", 10, 50), ("Fish", 27, 90), ("Fish", 60, 86), ("Fish", 47, 6),
]

# Rectangles and points for phase 2. kind: home | shop_item | shop_weapon | inn | tavern | scenery.
props = [
    # Buildings (every H cluster), from the building table above.
    *[("Building", *v[:4], ('name="%s" kind=%s roof=%s %s' % (v[4], v[5], v[6], v[7])).strip()) for v in BUILDING_TABLE.values()],
    ("Manor", 23, 2, 35, 10, 'name="Town Sage\'s House" kind=scenery locked=1 dome=1'),
    ("Watchtower", 66, 3, 70, 7, 'name="North Watchtower" kind=scenery locked=1 round=1'),
    ("Stable", 67, 45, 72, 48, 'name="Horse Stable" kind=scenery'),
    ("GatehouseTower", 74, 57, 76, 59, 'gate="East Gate"'),
    ("GatehouseTower", 74, 63, 76, 65, 'gate="East Gate"'),
    ("GateArch", 74, 60, 74 if GATE_TUNNEL else 76, 62, 'note="the gate arch"'),
    ("Wall", 74, 34, 74, 56, 'tile=Q'), ("Wall", 74, 66, 74, 76, 'tile=Q'),
    ("Stairs", 27, 13, 29, 16, 'style=stone'), ("Stairs", 60, 14, 62, 17, 'style=stone'),
    ("ArchBridge", 35, 21, 39, 25, 'note="restyle the B tiles of the N-S road as a stone arch"'),
    ("Footbridge", 42, 17, 47, 22, 'note="wooden bridge: existing B tiles"'),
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
    ("Hedge", 44, 23, 53, 23, 'note="short hedge north of the lane"'),
    ("FallenTree", 39, 1, 42, 2, 'reason="A storm-felled oak blocks the old stream path. The woodcutters are on it."'),
    ("Rockslide", 80, 1, 83, 2, 'reason="Rockslide! The north road is buried until the miners clear it."'),
    ("SignText", 72, 63, 72, 63, ('yaw=0 text="East: the East Gate tunnel to Brackenfold Meadow.|North lane: the Eastern Meadow Trail.|West: the plaza and the harbor."' if GATE_TUNNEL else
                                  'yaw=0 text="East: the gate and the tunnel to Brackenfold Meadow.|West: the plaza and the harbor."')),
    ("SignText", 42, 3, 42, 3, 'yaw=0 text="Path closed: a storm-felled oak lies across it."'),
    ("SignText", 79, 3, 79, 3, 'yaw=0 text="North road closed: rockslide."'),
    ("SignText", 25, 63, 25, 63, 'yaw=180 text="West dock.|East: the Crystal Plaza."'),
    ("SignText", 65, 31, 65, 31, ('yaw=0 text="West: Tidewell.|East: the Eastern Meadow Trail.|Brackenfold Meadow: ' + ('through the East Gate, south of here."' if GATE_TUNNEL else 'by the trail, then east through the ridge tunnel."'))),
    ("Arrival", TUNNEL_X0 + 1, 61, TUNNEL_X0 + 1, 61, 'from=Meadow yaw=180 note="out of the tunnel, facing west into town"'),
    ("SignText", 39, 18, 39, 18, 'yaw=0 text="West: Observatory Ridge.|East: the Eastern Meadow Trail.|South: Tidewell."'),
    ("NPCPlanned", 66, 51, 66, 51, 'role=Stablehand'),
    ("NPCPlanned", 33, 80, 33, 80, 'role=Dockmaster'),
    ("NPCPlanned", 47, 72, 47, 72, 'role=Trader note="inside the Tavern & Trading Company"'),
    ("LegacySave", 43, 59, 43, 59, 'note="v0.7 saves in Tidewell respawn beside this crystal"'),
]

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
        ok = t in "GgSDPTZ" or (name in ("Gulls", "Birds") and t == "K") or (
            name in ("NPC_Shopkeeper", "NPC_Smith", "ChestHidden", "Start") and t == "H")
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
    return inb(x, y) and terrain[y][x] in WALK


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
    if d not in reach:
        problems.append(f"door of {name} at {d} unreachable")
for name, x, y in spawns:
    if name == "Start":
        hx0, hy0, hx1, hy1 = BUILDINGS["hero"]
        if not (hx0 < x < hx1 and hy0 < y <= hy1) or door_tile("hero") != (x, y + 2):
            problems.append(f"Start at {x},{y} is not on the way in from the Hero's House door {door_tile('hero')}")
        continue
    if name.startswith("NPC_") or name in ("Sign", "Lamp"):
        if name in ("NPC_Shopkeeper", "NPC_Smith"):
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
