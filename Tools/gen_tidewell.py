"""Generates Content/MapData/Tidewell.txt, the fishing village of Tidewell.

Original layout for Crystal Memoria. Run:  python Tools/gen_tidewell.py
The output is plain text so it can be hand-edited afterwards.

Tile legend (terrain layer), shared with the Meadow plus the town tiles:
  R rock cliff     G grass        g grass+flowers   T tall grass
  S sand (beach and roads)        D dirt / stair    W water
  E evergreen      X exit (to the Meadow)
  H house footprint: each rectangular cluster of H becomes one voxel building.
    The door goes on the side nearest a road (S, D or P); ties prefer south, east, west.
    Doors never face north (away from the camera).
  P stone plaza paving
  F fence (posts and rails, blocks movement)
  K dock planks (walkable, built over water)
  Y Memory Crystal (spawned as its own actor on a pedestal)
Height layer: one digit per tile, 1 level = 0.5 m. Stairs are D tiles at a middle height
between two walkable tiles two levels apart (same rule as the Meadow).

Spawns: Start, Entry_<Area> (arrival point when coming from <Area>), NPC_<Role>,
BoatEW / BoatNS (moored boats on water, long axis east-west or north-south).
[margin] gives the terrain and height drawn outside the map on each side.
"""
import math
from shallows import mark_shallows
import os

W, H = 48, 52  # v0.7: twelve more rows of sea to the south for the long pier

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


def setc(x, y, t, h=None):
    if 0 <= x < W and 0 <= y < H:
        terrain[y][x] = t
        if h is not None:
            height[y][x] = h


def rect(x0, y0, x1, y1, t, h=None):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            setc(x, y, t, h)


# --- Coast: sea to the west and south, a sandy beach inland of it ---
def west_coast(y):
    return int(5.5 + smooth_noise(0, y, 5, 3) * 2)    # last sea column, 5..7


def south_coast(x):
    return int(34.5 + smooth_noise(x, 0, 6, 4) * 2)   # first sea row, 34..36


for y in range(H):
    for x in range(W):
        wc, sc = west_coast(y), south_coast(x)
        if x <= wc or y >= sc:
            setc(x, y, "W", 0)
        elif x <= wc + 2 or y >= sc - 2:
            setc(x, y, "S", 0)

# --- Cliffs: north rows and the east side (the east cliffs stop at the sea) ---
for y in range(H):
    for x in range(W):
        if y <= 4 or (x >= 43 and terrain[y][x] != "W"):
            setc(x, y, "R", 6 + int(smooth_noise(x, y, 4, 9) * 3))

# --- Elder's ledge (height 2) with a three-wide flight of wooden stairs down to the lane ---
rect(17, 5, 29, 10, "G", 2)
rect(22, 9, 24, 9, "D", 2)       # apron in front of the elder's door
rect(22, 10, 24, 11, "Z", 1)     # wooden stairs (Z): two tiles deep, a gentle 1 m climb

# --- Roads and plaza ---
rect(9, 12, 40, 12, "S", 0)      # lane along the foot of the ledge
rect(22, 12, 24, 15, "S", 0)     # north road: lane -> plaza
rect(17, 16, 29, 24, "S", 0)     # square around the plaza (sandy road)
rect(20, 17, 26, 23, "P", 0)     # Memory Crystal plaza: three tiles on every side of the crystal
for _x, _y in [(17, 18), (29, 18), (17, 22), (29, 22)]:
    setc(_x, _y, "g")            # flower beds in the square's corners
rect(7, 20, 16, 21, "S", 0)      # west road: plaza -> beach and west dock
rect(30, 20, 42, 21, "S", 0)     # east road: plaza -> gate
rect(38, 19, 42, 19, "S", 0)     # road widens before the gate
rect(43, 19, 46, 21, "S", 0)     # gate passage through the east cliffs
rect(47, 19, 47, 21, "X", 0)     # exit to Brackenfold Meadow
rect(43, 19, 46, 21, "N", 0)     # v0.7: the stone tunnel's floor (ACMTunnel builds the rest)
rect(22, 25, 24, 26, "S", 0)     # south road: plaza -> inn lane
rect(17, 27, 29, 27, "S", 0)     # lane along the inn's north wall
rect(17, 28, 17, 33, "S", 0)     # paths down both sides of the inn to the beach
rect(29, 28, 29, 33, "S", 0)
rect(21, 33, 25, 33, "S", 0)     # sandy apron in front of the inn door
rect(15, 24, 16, 25, "S", 0)     # house1 path to the plaza
rect(30, 24, 31, 25, "S", 0)     # house2 path to the plaza
setc(23, 20, "Y", 0)             # Memory Crystal

# Low cliffs just south of the gate passage so they never hide the hero from the camera.
for y in range(22, 27):
    for x in range(43, W):
        if terrain[y][x] == "R":
            height[y][x] = 2

# --- Buildings (rectangular H clusters) ---
BUILDINGS = {
    "elder": (20, 5, 26, 8),
    "store": (10, 14, 16, 18),
    "smithy": (30, 14, 35, 18),
    "inn": (18, 28, 28, 32),
    "house1": (10, 23, 14, 26),
    "house2": (32, 23, 36, 26),
    "house3": (34, 7, 38, 10),
    "house4": (10, 7, 14, 10),
}
for name, (x0, y0, x1, y1) in BUILDINGS.items():
    rect(x0, y0, x1, y1, "H", 2 if name == "elder" else 0)

ROAD = "SDP"


def door_side(x0, y0, x1, y1):
    """Mirror of the renderer's rule: side whose middle third is nearest a road tile (never north)."""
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
                if 0 <= x < W and 0 <= y < H and terrain[y][x] in ROAD:
                    if step + 1 < best_d:
                        best, best_d = side, step + 1
                    break
    return best or "S"


# --- Fenced yards with flower beds around the four houses (fence ring two tiles out) ---
for name in ("house1", "house2", "house3", "house4"):
    x0, y0, x1, y1 = BUILDINGS[name]
    side = door_side(x0, y0, x1, y1)
    fx0, fy0, fx1, fy1 = x0 - 2, y0 - 2, x1 + 2, y1 + 2
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    for y in range(fy0, fy1 + 1):
        for x in range(fx0, fx1 + 1):
            if not (0 <= x < W and 0 <= y < H) or terrain[y][x] not in "Gg":
                continue
            on_ring = x in (fx0, fx1) or y in (fy0, fy1)
            if on_ring:
                gap = ((side == "S" and y == fy1 and abs(x - cx) <= 1) or
                       (side == "N" and y == fy0 and abs(x - cx) <= 1) or
                       (side == "E" and x == fx1 and abs(y - cy) <= 1) or
                       (side == "W" and x == fx0 and abs(y - cy) <= 1))
                if not gap:
                    setc(x, y, "F")
            elif hash_noise(x, y, 61) < 0.45:
                setc(x, y, "g")

# Flower strips along the plaza's north edge.
for x in range(17, 30):
    if terrain[15][x] == "G" and x not in (22, 23, 24):
        setc(x, 15, "g")

# --- Docks: planks from the beach out over the sea ---
for y in (20, 21):
    for x in range(0, W):
        if terrain[y][x] == "W" and x <= west_coast(y):
            setc(x, y, "K", 0)
# v0.7: one long L-shaped pier: south from the beach, then a long arm east over deep water.
# v0.7.1: twice as wide (four tiles), with a raised cargo deck on its east side near the beach.
for y in range(H):
    for x in (13, 14, 15, 16):
        if terrain[y][x] in "Ww" and y <= 47:
            setc(x, y, "K", 0)
for y in (44, 45, 46, 47):
    for x in range(13, 29):
        setc(x, y, "K", 0)
for y in range(36, 41):              # under the cargo deck (built by the CargoDeck spawn)
    for x in range(17, 21):
        setc(x, y, "K", 0)

# --- Evergreens and a patch of tall grass on the quieter edges ---
for x, y in [(31, 6), (41, 8), (41, 14), (41, 26), (39, 30), (9, 30), (30, 9), (16, 6)]:
    if terrain[y][x] in "Gg":
        setc(x, y, "E")
rect(39, 27, 41, 28, "T")

spawns = [
    # v0.8: the waterfalls, by the rock tile they pour from (a map that lists any gets falls only
    # there; the rest of the north cliff meets the sea as plain rock). Two falls of different
    # width and height with rock between them, so they read as separate falls.
    ("Waterfall", 1, 4), ("Waterfall", 2, 4),
    ("Waterfall", 5, 4),
    ("Start", 40, 20),
    ("Entry_Meadow", 45, 20),       # inside the tunnel
    ("Tunnel", 43, 19), ("Tunnel", 47, 21),  # the tunnel's floor rectangle (first corner, last corner)
    ("NPC_Elder", 21, 10),
    ("NPC_Guard", 42, 18),
    ("NPC_Shopkeeper", 13, 16),
    ("NPC_Smith", 32, 16),
    ("NPC_Innkeeper", 26, 27),
    ("NPC_Villager", 19, 23),
    ("NPC_Villager", 9, 17),
    ("NPC_Villager", 37, 13),
    ("NPC_Villager", 12, 33),
    ("BoatEW", 3, 18),
    ("BoatNS", 11, 40),
    ("CargoDeck", 17, 36),     # v0.7.1: north-west corner of the raised cargo deck (4 x 5 tiles)
    ("ChestHidden", 34, 24),  # the old beach chest, now tucked inside a home (keeps id Tidewell_36_34)
    ("Lamp", 19, 17),               # plaza corners, clear of the shop and house doors
    ("Lamp", 27, 17),
    ("Lamp", 19, 23),
    ("Lamp", 27, 23),
    ("Lamp", 41, 17),
    ("Lamp", 41, 22),
    ("Lamp", 8, 19),
    ("Sign", 40, 18),
    # Docks: the fishing boy at the end of the south pier, crates, barrels and mooring cleats.
    # v0.7: the fishing boy at the far end of the long pier's arm, his sister halfway along.
    ("NPC_Fisher", 27, 47),
    ("NPC_Fisher", 20, 47),
    ("DockCleatN", 3, 20), ("DockBarrels", 5, 21), ("DockCrates", 1, 21),
    # v0.7.1: the walkway stays clear; the cargo sits on the raised deck, the rest at the edges.
    ("DockCleatW", 13, 40), ("DockCleatE", 16, 42),
    ("DockCrates", 23, 44), ("DockBarrels", 26, 44), ("DockCleatN", 18, 44),
    # Animals and birds.
    ("Cat", 18, 19), ("Cat", 40, 25), ("Chicken", 12, 30), ("Chicken", 14, 31), ("Dog", 36, 20),
    ("Birds", 25, 18), ("Gulls", 4, 21), ("Gulls", 11, 33),
    ("Fish", 10, 36), ("Fish", 3, 24), ("Fish", 24, 38),
]

for name, x, y in spawns:
    t = terrain[y][x]
    if name.startswith("Boat"):
        ok = t == "W"
    elif name.startswith("Dock") or name == "NPC_Fisher" or name == "CargoDeck":
        ok = t == "K"
    elif name == "Fish":
        ok = t in "Ww"
    elif name == "Waterfall":
        ok = t == "R" and terrain[y + 1][x] in "Ww"
    elif name in ("Tunnel", "Entry_Meadow"):
        ok = t in "NX"
    else:
        ok = t in "GgSDPTZU" or (name in ("Gulls", "Birds") and t == "K") or (name in ("NPC_Shopkeeper", "NPC_Smith", "ChestHidden") and t == "H")
    if not ok:
        raise SystemExit(f"{name} at {x},{y} is on '{t}'")

for name, (x0, y0, x1, y1) in BUILDINGS.items():
    print(f"{name:7s} door {door_side(x0, y0, x1, y1)}")

mark_shallows(terrain, rings=2)  # wadeable strip along the banks

out = os.path.join(os.path.dirname(__file__), "..", "Content", "MapData", "Tidewell.txt")
with open(out, "w", newline="\n") as f:
    f.write("# Tidewell - generated by Tools/gen_tidewell.py, safe to hand-edit\n")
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
print("wrote", os.path.abspath(out))
