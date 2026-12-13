"""Marks wadeable shallow water ('w') along the banks of deep water ('W').

Deep water drowns the hero until they can swim, so every bank you can walk up to gets a strip
of shallows to splash about in. Cliff ('R') banks get none.
"""

LAND = set("GgTSDXEOPYHF")


def mark_shallows(terrain, rings=1):
    """terrain: list of rows (lists of chars), edited in place. rings: strip width in tiles."""
    H, W = len(terrain), len(terrain[0])
    near = LAND
    for _ in range(rings):
        hits = []
        for y in range(H):
            for x in range(W):
                if terrain[y][x] != "W":
                    continue
                if any(0 <= x + dx < W and 0 <= y + dy < H and terrain[y + dy][x + dx] in near
                       for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    hits.append((x, y))
        for x, y in hits:
            terrain[y][x] = "w"
        near = {"w"}
