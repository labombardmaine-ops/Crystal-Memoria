"""
Make the Giant Crystal Snapper's legs sit under its shell and stay joined when they move.

    python Tools/snapper_legs.py in.cmvox out.cmvox [--tuck 3] [--back 2] [--socket 5] [--ankle 2]

Input is a Snapper .cmvox with the Model Workshop v4 leg layout: LegFL/FR/BL/BR (upper legs)
each with a FootXX child hinged at its top, plus static BellyXX parts on the Shell. For every leg:

  1. Solid: the voxelizer keeps only a 2-voxel skin, so a leg or foot is a hollow tube and any
     tilt shows its dark inside. Each layer of each leg and foot is filled in, coloured from the
     nearest skin voxel.
  2. Tuck: leg and foot move --tuck voxels in towards the centre line and --back voxels towards
     the middle of the body, so the hip sits under the overhanging shell rim, not out at its edge.
     Belly voxels the moved leg now covers are dropped (the leg wins; it is the one that moves).
  3. Hip socket: the leg's top layer grows up to --socket voxels into empty cells under the shell
     (never into a cell another part uses), so as the leg swings its top stays inside the shell.
  4. Ankle: the foot's top layer grows --ankle voxels up into the leg, coloured like the leg
     voxels it overlaps, so when the foot tips down the joint is filled instead of opening.
  5. Pivots: the hip at the centre of the leg's top, the ankle at the centre of the foot's top.

Other parts are copied unchanged.
"""
import sys
import argparse
import numpy as np
from scipy import ndimage

SIDES = ("FL", "FR", "BL", "BR")


def read(path):
    L = open(path).read().split("\n")
    head, parts, i = [], [], 0
    while i < len(L) and not L[i].startswith("part "):
        if L[i].strip():
            head.append(L[i])
        i += 1
    while i < len(L):
        t = L[i].split()
        if not t:
            i += 1
            continue
        name, parent = t[1], t[2]
        pivot = [float(v) for v in t[3:6]]
        glow, n = int(t[6]), int(t[7])
        vox = [tuple(int(v) for v in L[i + 1 + k].split()) for k in range(n)]
        parts.append(dict(name=name, parent=parent, pivot=pivot, glow=glow, vox=vox))
        i += n + 1
    return head, parts


def write(path, head, parts):
    out = list(head)
    for p in parts:
        out.append("part %s %s %g %g %g %d %d" % (p["name"], p["parent"], *p["pivot"], p["glow"], len(p["vox"])))
        out += ["%d %d %d %d" % v for v in p["vox"]]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")


def solid(vox):
    """Fill the inside of every z layer; new voxels take the nearest skin voxel's colour."""
    v = np.array(vox)
    lo = v[:, :3].min(0) - 1
    dims = v[:, :3].max(0) - lo + 2
    occ = np.zeros(dims, bool)
    col = np.full(dims, -1, int)
    occ[tuple((v[:, :3] - lo).T)] = True
    col[tuple((v[:, :3] - lo).T)] = v[:, 3]
    out = list(map(tuple, v))
    for z in range(dims[2]):
        layer = occ[:, :, z]
        if not layer.any():
            continue
        filled = ndimage.binary_fill_holes(ndimage.binary_closing(layer, iterations=1, border_value=0)) | layer
        new = filled & ~layer
        if not new.any():
            continue
        _, (ix, iy) = ndimage.distance_transform_edt(~layer, return_indices=True)
        for x, y in zip(*np.nonzero(new)):
            out.append((x + lo[0], y + lo[1], z + lo[2], int(col[ix[x, y], iy[x, y], z])))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--tuck", type=int, default=3)
    ap.add_argument("--back", type=int, default=2)
    ap.add_argument("--socket", type=int, default=5)
    ap.add_argument("--ankle", type=int, default=2)
    a = ap.parse_args()
    head, parts = read(a.src)
    by = {p["name"]: p for p in parts}
    need = ["Leg" + s for s in SIDES] + ["Foot" + s for s in SIDES]
    missing = [n for n in need if n not in by]
    if missing:
        sys.exit("%s has no %s (needs the Workshop v4 leg + foot layout)" % (a.src, ", ".join(missing)))
    shell = by["Shell"]
    sv = np.array(shell["vox"])
    cx = (sv[:, 0].min() + sv[:, 0].max()) / 2.0
    cy = (sv[:, 1].min() + sv[:, 1].max()) / 2.0
    moving = set(need)

    for s in SIDES:
        leg, foot = by["Leg" + s], by["Foot" + s]
        lv = np.array(solid(leg["vox"]))
        fv = np.array(solid(foot["vox"]))
        dy = -a.tuck if lv[:, 1].mean() > cy else a.tuck
        dx = -a.back if lv[:, 0].mean() > cx else a.back
        for v in (lv, fv):
            v[:, 0] += dx
            v[:, 1] += dy
        leg["vox"] = [tuple(int(t) for t in r) for r in lv]
        foot["vox"] = [tuple(int(t) for t in r) for r in fv]
        print("%s: solid leg %d, foot %d voxels; moved %+d x, %+d y" % (s, len(lv), len(fv), dx, dy))

    # The legs win over the static belly where they now overlap.
    legcells = {v[:3] for n in moving for v in by[n]["vox"]}
    for s in SIDES:
        b = by.get("Belly" + s)
        if b:
            before = len(b["vox"])
            b["vox"] = [v for v in b["vox"] if v[:3] not in legcells]
            if before != len(b["vox"]):
                print("Belly%s: %d voxels under the moved leg dropped" % (s, before - len(b["vox"])))

    taken = {v[:3] for p in parts if p["name"] not in moving for v in p["vox"]}
    for s in SIDES:
        leg, foot = by["Leg" + s], by["Foot" + s]
        lv = np.array(leg["vox"])
        top = int(lv[:, 2].max())
        bot = int(lv[:, 2].min())
        layer = lv[lv[:, 2] == top]
        cells = {tuple(r[:3]) for r in lv}
        add = []
        for x, y, z, c in layer:
            for dz in range(1, a.socket + 1):
                cell = (int(x), int(y), top + dz)
                if cell in taken or cell in cells:
                    break
                add.append(cell + (int(c),))
                cells.add(cell)
        leg["vox"] += add
        leg["pivot"] = [round(float(layer[:, 0].mean()), 3), round(float(layer[:, 1].mean()), 3), float(top + 1)]
        # Ankle: the foot reaches up into the leg, in the leg's own colours.
        legcol = {tuple(r[:3]): int(r[3]) for r in lv}
        fv = np.array(foot["vox"])
        ftop = int(fv[:, 2].max())
        fl = fv[fv[:, 2] == ftop]
        fcells = {tuple(r[:3]) for r in fv}
        fadd = []
        for x, y, z, c in fl:
            for dz in range(1, a.ankle + 1):
                cell = (int(x), int(y), ftop + dz)
                if cell in fcells:
                    continue
                fadd.append(cell + (legcol.get(cell, int(c)),))
                fcells.add(cell)
        foot["vox"] += fadd
        foot["pivot"] = [round(float(fl[:, 0].mean()), 3), round(float(fl[:, 1].mean()), 3), float(ftop + 1)]
        if ftop + 1 != bot:
            print("warning: Foot%s top %d does not meet Leg%s bottom %d" % (s, ftop, s, bot))
        print("%s: hip socket +%d, ankle +%d; hip pivot %s, ankle pivot %s" % (s, len(add), len(fadd), leg["pivot"], foot["pivot"]))

    write(a.dst, head, parts)
    print("wrote", a.dst)


if __name__ == "__main__":
    main()
