"""Generates Content/MapData/Meadow.txt, the first pass of Brackenfold Meadow.

Original layout for Crystal Memoria. Run:  python Tools/gen_meadow.py
The output is plain text so it can be hand-edited afterwards.

Tile legend (terrain layer)
  R rock cliff     G grass        g grass+flowers   T tall grass
  S sand           D dirt path    W water           B bridge
  E evergreen      O boulder      X exit (to town)  C cave mouth
Height layer: one digit per tile, 1 level = 0.5 m.
"""
import math
from shallows import mark_shallows
import os
import random

W, H = 140, 80
rng = random.Random(1987)

terrain = [["R"] * W for _ in range(H)]
height = [[6] * W for _ in range(H)]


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


def blob(cx, cy, rx, ry, wobble=0.35, seed=1):
    """Yields tiles inside a noise-wobbled ellipse."""
    for y in range(H):
        for x in range(W):
            dx, dy = (x - cx) / rx, (y - cy) / ry
            d = math.sqrt(dx * dx + dy * dy)
            if d < 1.0 + (smooth_noise(x, y, 6, seed) - 0.5) * 2 * wobble:
                yield x, y


def setc(x, y, t, h=None):
    if 0 <= x < W and 0 <= y < H:
        terrain[y][x] = t
        if h is not None:
            height[y][x] = h


# Rock height variation so cliffs read as stepped mountains.
for y in range(H):
    for x in range(W):
        height[y][x] = 5 + int(smooth_noise(x, y, 7, 9) * 4)

# --- Zone 1: Gate Fields (west, open grass) ---
for x, y in blob(19, 41, 17, 19, seed=2):
    setc(x, y, "G", 0)
for x, y in blob(26, 18, 10, 8, seed=3):  # northern pocket
    setc(x, y, "G", 0)
for x, y in blob(22, 66, 12, 8, seed=4):  # southern pocket
    setc(x, y, "G", 0)

# --- Zone 2: Reedbanks (middle, around the river) ---
for x, y in blob(52, 50, 15, 22, seed=5):
    setc(x, y, "G", 0)

# --- Zone 3: Thornwood Rise (north-east plateau, height 2) ---
for x, y in blob(76, 20, 17, 13, seed=6):
    setc(x, y, "G", 2)

# A quiet glade at the end of the plateau path (the Snapper used to sleep here).
for x, y in blob(84, 12, 5, 4, wobble=0.1, seed=7):
    setc(x, y, "G", 2)

# --- Zone 4: the Snapper's Hollow (far east) ---
# A long, winding forest path from the glade: dense evergreens on both sides, then a clearing
# (the arena) with the Giant Crystal Snapper asleep across the mouth of a big rocky cave.
corridor = [(86, 12), (90, 18), (95, 23), (101, 21), (104, 15), (108, 10), (113, 10), (116, 15), (118, 21), (121, 22)]
def along(points, step=0.25):
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        n = int(max(abs(x1 - x0), abs(y1 - y0)) / step)
        for i in range(n + 1):
            t = i / max(n, 1)
            yield x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
for fx, fy in along(corridor):
    for dy in range(-5, 6):
        for dx in range(-5, 6):
            x, y = int(round(fx + dx)), int(round(fy + dy))
            if not (0 <= x < W and 0 <= y < H):
                continue
            d = math.hypot(dx, dy)
            if d <= 1.6:
                setc(x, y, "G", 2)
            elif d <= 5.2 and terrain[y][x] == "R":
                setc(x, y, "E", 2)   # the thick tree walls
# A worn dirt trail down the middle of the forest path.
for fx, fy in along(corridor):
    x, y = int(round(fx)), int(round(fy))
    if terrain[y][x] == "G":
        setc(x, y, "D", 2)
ARENA = (128, 21)
# v0.7: a bigger clearing, room to dodge round the boulders.
for x, y in blob(ARENA[0], ARENA[1], 10.5, 8.2, wobble=0.12, seed=17):
    setc(x, y, "G", 2)
for x, y in blob(ARENA[0], ARENA[1], 12.5, 10.2, wobble=0.15, seed=18):
    if terrain[y][x] == "R":
        setc(x, y, "E", 2)
# v0.8.0: the Snapper three times its size needs room: the clearing grows south and west to about
# four times its area (an oval about 35 x 40 m round SnapperArena), still ringed by trees. (Applied
# to Meadow.txt by hand-edit script; kept here so a regenerated map matches.)
BIG_ARENA = (121, 32)
for x, y in blob(BIG_ARENA[0], BIG_ARENA[1], 17.5, 20.0, wobble=0.08, seed=41):
    if not (y <= 12 and 119 <= x <= 137) and terrain[y][x] in "RE":
        setc(x, y, "G", 2)
for x, y in blob(BIG_ARENA[0], BIG_ARENA[1], 19.9, 22.4, wobble=0.12, seed=42):
    if not (y <= 12 and 119 <= x <= 137) and terrain[y][x] == "R":
        setc(x, y, "E", 2)
# The cave: a wide dark mouth in a tall rock face on the north side of the clearing.
for x in range(125, 132):
    setc(x, 13, "C", 2)
for y in range(8, 13):
    for x in range(121, 136):
        if terrain[y][x] in "RE":
            setc(x, y, "R", 9)

# --- River: enters from the north cliffs, meanders south ---
def river_x(y):
    return 41 + 3.5 * math.sin(y / 8.5) + 1.5 * math.sin(y / 3.7)

for y in range(4, H):
    cx = river_x(y)
    for x in range(int(cx) - 5, int(cx) + 6):
        d = abs(x - cx)
        if d <= 2.2:
            setc(x, y, "W", 0)
        elif d <= 3.4 and terrain[y][x] != "R":
            setc(x, y, "S", 0)
    # river cuts through cliff: keep the water, make it read as a gorge
    for x in range(int(cx) - 2, int(cx) + 3):
        if terrain[y][x] == "W":
            height[y][x] = 0

# Pond in the Reedbanks.
for x, y in blob(57, 62, 4, 3, wobble=0.15, seed=8):
    setc(x, y, "W", 0)
for x, y in blob(57, 62, 5.5, 4.5, wobble=0.15, seed=8):
    if terrain[y][x] == "G":
        setc(x, y, "S", 0)

# Tall grass patches.
for cx, cy, rx, ry, s in [(49, 44, 5, 7, 11), (58, 50, 6, 5, 12), (50, 64, 4, 3, 13),
                          (12, 30, 4, 3, 14), (31, 52, 3, 4, 15), (66, 40, 4, 3, 16)]:
    for x, y in blob(cx, cy, rx, ry, seed=s):
        if terrain[y][x] == "G":
            setc(x, y, "T")

# Flowers in Gate Fields.
for y in range(H):
    for x in range(W):
        if terrain[y][x] == "G" and x < 36 and hash_noise(x, y, 21) < 0.06:
            terrain[y][x] = "g"

# Evergreen clusters on the plateau and field edges.
for cx, cy, r, s in [(68, 12, 3, 31), (76, 26, 3, 32), (88, 24, 2.5, 33), (71, 21, 2, 34),
                     (8, 52, 2.5, 35), (30, 12, 2, 36), (63, 66, 2, 37)]:
    for x, y in blob(cx, cy, r, r, wobble=0.2, seed=s):
        if terrain[y][x] in "Gg" and hash_noise(x, y, 41) < 0.6:
            setc(x, y, "E")

# Boulders.
for _ in range(40):
    x, y = rng.randrange(W), rng.randrange(H)
    if terrain[y][x] in "GT" and terrain[y][x] != "E":
        setc(x, y, "O")

# --- Paths ---
def path(points, tile="D", width=1):
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        steps = max(abs(x1 - x0), abs(y1 - y0)) * 2
        for i in range(steps + 1):
            t = i / max(steps, 1)
            x = round(x0 + (x1 - x0) * t)
            y = round(y0 + (y1 - y0) * t)
            for ox in range(-width // 2 + 1, width // 2 + 1):
                for oy in range(-width // 2 + 1, width // 2 + 1):
                    if 0 <= x + ox < W and 0 <= y + oy < H and terrain[y + oy][x + ox] not in "WB":
                        terrain[y + oy][x + ox] = tile
                        if height[y + oy][x + ox] > 2:
                            height[y + oy][x + ox] = 0

# Gate (west edge) -> first bridge.
path([(0, 40), (8, 40), (16, 38), (26, 39), (34, 40)], "S", 2)
# Bridge 1 crossing.
bridge1_y = 40
cx = river_x(bridge1_y)
for x in range(int(cx) - 3, int(cx) + 4):
    for y in (bridge1_y, bridge1_y + 1):
        setc(x, y, "B", 0)
path([(int(cx) + 4, 40), (50, 38), (58, 36), (61, 35)], "D", 2)
# Bridge 2 (south) linking the southern pocket to the Reedbanks.
bridge2_y = 63
cx2 = river_x(bridge2_y)
path([(16, 60), (24, 64), (int(cx2) - 4, 63)], "D", 1)
for x in range(int(cx2) - 3, int(cx2) + 4):
    setc(x, bridge2_y, "B", 0)
path([(int(cx2) + 4, 63), (48, 60), (52, 56)], "D", 1)

# Thornwood Rise: everything north of row 33 and east of column 50 is plateau (height 2).
for y in range(H):
    for x in range(W):
        if terrain[y][x] not in "RWB" and x >= 50 and y <= 32:
            height[y][x] = 2
path([(60, 32), (66, 28), (72, 22), (78, 16), (83, 12)], "D", 2)
for y in range(H):
    for x in range(W):
        if terrain[y][x] == "D" and x >= 50 and y <= 32:
            height[y][x] = 2
# A gentle dirt ramp (U) up to the plateau: four tiles for the 1 m climb, so the main route
# never needs a jump (the Jumping Boots come later).
for x in range(57, 64):
    setc(x, 32, "D", 2)
    for i, y in enumerate(range(33, 37)):
        setc(x, y, "U", 1)
    setc(x, 37, "D", 0)

# --- Secrets (Jumping Boots only) ---
# Two little grass shelves two height levels up, each reached by one 1-level grass step: one jump
# onto the step, one more onto the shelf. Without the boots they can't be reached, and the minimap
# shows them as rock until you've stood on them.
# North of the Gate Fields' northern pocket: a chest with 50 coins.
for y in range(7, 10):
    for x in range(29, 34):
        setc(x, y, "G", 2)
setc(31, 10, "G", 1)
for y in range(11, 14):          # keep the foot of the step clear of trees
    for x in range(30, 33):
        setc(x, y, "G", 0)
# West of the southern pocket: the crystal guardian statue.
for y in range(65, 70):
    for x in range(7, 12):
        setc(x, y, "G", 2)
setc(12, 67, "G", 1)
setc(13, 67, "G", 0)

# Exit tiles at the west edge and the cave mouth.
for y in (39, 40, 41):
    setc(0, y, "X", 0)
    setc(1, y, "S", 0)

for y in range(H):
    for x in range(W):
        if terrain[y][x] == "R" and height[y][x] < 4:
            height[y][x] = 4

# Keep the cliffs just south of the west gate low so they don't hide the hero from the camera
# (the camera looks north from the south).
for y in range(42, 47):
    for x in range(0, 4):
        if terrain[y][x] == "R":
            height[y][x] = 2

# v0.7: the west gate is a timber-framed stone tunnel (the ACMTunnel actor builds the roof,
# frames and walls). N = tunnel floor. Tall rock on the north side, low rock on the south side
# (the tunnel's own south wall fades when the hero is inside, so nothing hides him).
for y in (37, 38):
    for x in range(0, 7):
        setc(x, y, "R", 6)
for y in (42, 43):
    for x in range(0, 7):
        setc(x, y, "R", 2)
for y in (39, 40, 41):
    for x in range(1, 6):
        setc(x, y, "N", 0)

spawns = [
    ("Start", 9, 40),
    ("Entry_Tidewell", 3, 40),  # arrival point when coming from Tidewell (inside the tunnel)
    ("Tunnel", 0, 39), ("Tunnel", 5, 41),  # the tunnel's floor rectangle (first corner, last corner)
    # Zone 1
    ("Capling", 12, 34), ("Capling", 18, 46), ("Capling", 24, 36), ("Capling", 27, 20),
    ("Capling", 9, 46), ("Capling", 22, 64), ("Capling", 30, 46),
    # Zone 2
    ("Capling", 54, 46),
    ("Lilytoad", 53, 60), ("Lilytoad", 62, 61), ("Lilytoad", 55, 65), ("Lilytoad", 46, 52), ("Chest", 72, 6), ("ChestN", 58, 66), ("Ruin", 24, 30), ("Ruin", 60, 24), ("Ruin", 24, 66), ("Sign", 12, 38), ("Sign", 31, 43), ("Slime", 45, 34), ("Slime", 38, 52), ("Slime", 54, 60),
    # Zone 3
    ("Tuskboar", 70, 18), ("Tuskboar", 80, 26), ("Tuskboar", 74, 12), ("Capling", 66, 24),
    # Mini-boss
    ("CrystalSnapper", 128, 18),
    ("SnapperArena", 121, 32),  # v0.8.0: the middle of the (bigger) clearing the Snapper keeps to
    ("BossChest", 128, 21),   # appears once the Snapper is beaten
    # v0.7: three boulders to hide behind (the Snapper smashes them), and a dead pine at the
    # mouth of the clearing that comes down across the path when it roars.
    ("ArenaRock", 122, 19), ("ArenaRock", 134, 23), ("ArenaRock", 127, 26),
    ("ArenaRock", 112, 31), ("ArenaRock", 131, 38), ("ArenaRock", 119, 44),  # v0.8.0: cover from the beam
    ("ArenaTree", 111, 12),
    # Secrets (see above): a 50-coin chest and the guardian statue; "Secret" marks a hidden shelf.
    ("Chest50", 31, 8), ("Secret", 31, 8),
    ("GuardianStatue", 9, 67), ("Secret", 9, 67),
    # v0.7.1: only ten crystal clusters (1 shard each, they grow back), tucked into corners
    # against the cliffs and woods; two of them on the boots-only shelves.
    ("Crystal", 8, 63), ("Crystal", 98, 18), ("Crystal", 78, 36), ("Crystal", 69, 14),
    ("Crystal", 63, 66), ("Crystal", 53, 23), ("Crystal", 28, 11), ("Crystal", 64, 47),
    ("Crystal", 29, 9), ("Crystal", 11, 65),
    # v0.7.1: big trees all but covering the guardian statue's alcove (the way in along row 67
    # stays open), and bushes in front of the chest by the pond.
    ("HideTree", 11, 66), ("HideTree", 11, 68), ("HideTree", 8, 69), ("HideTree", 7, 65),
    ("HideBush", 10, 69), ("HideBush", 13, 66), ("HideBush", 13, 68),
    ("HideBush", 57, 67), ("HideBush", 58, 67), ("HideBush", 59, 67), ("HideBush", 57, 66), ("HideBush", 59, 66), ("HideBush", 58, 66), ("HideBush", 58, 68),
    # Fish in the river and the pond, birds in the fields.
    ("Fish", 44, 12), ("Fish", 42, 30), ("Fish", 57, 62), ("Fish", 43, 66),
    ("Birds", 22, 45), ("Birds", 66, 22),
]
def nearest_ok(name, x, y):
    want = "S" if name == "Slime" else "GgTSD"
    if name in ("CrystalSnapper", "SnapperArena", "BossChest", "Chest50", "Secret", "GuardianStatue", "Fish", "ArenaRock", "ArenaTree", "Tunnel", "Entry_Tidewell", "Crystal", "HideTree", "HideBush"):
        return x, y
    for r in range(0, 12):
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                nx, ny = x + dx, y + dy
                if 0 <= nx < W and 0 <= ny < H and terrain[ny][nx] in want:
                    if name != "Slime" or any(
                        0 <= nx + ax < W and 0 <= ny + ay < H and terrain[ny + ay][nx + ax] == "W"
                        for ax, ay in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                        return nx, ny
    raise SystemExit(f"no valid tile for {name} near {x},{y}")

spawns = [(n,) + nearest_ok(n, x, y) for n, x, y in spawns]

mark_shallows(terrain, rings=1)  # wadeable strip along the banks

out = os.path.join(os.path.dirname(__file__), "..", "Content", "MapData", "Meadow.txt")
with open(out, "w", newline="\n") as f:
    f.write("# Brackenfold Meadow - generated by Tools/gen_meadow.py, safe to hand-edit\n")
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
    # Outside the map: tall cliffs north/east, low ones south/west so they never block the camera.
    f.write("N R 6\nE R 6\nS R 2\nW R 2\n")
    f.write("[exits]\n")
    f.write("X Tidewell\n")
print("wrote", os.path.abspath(out))
