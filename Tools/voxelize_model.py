"""
Voxelize a textured 3D model (GLB from Tripo, etc.) into a Crystal Memoria voxel model.

    python Tools/voxelize_model.py snapper "F:/path/Crystal Snapper.glb"

Samples the mesh surface, takes each voxel's color from the base color texture, fills the
inside, quantizes to a small palette and splits the voxels into named parts (head, jaw, legs...)
by the rules in MODELS below, so the game's per-part animation keeps working.

Writes Content/Models/<Name>.cmvox (text), read by ACMCombatCharacter::LoadVoxelModel:

    CMVOX 1
    origin ox oy oz                      model voxel that sits at the actor's feet
    colors N                             then N lines "r g b"
    part Name Parent px py pz glow N     Parent is "-" for the body root; pivot in model voxels;
                                         glow 1 = uses the glowing crystal material; then N lines "x y z c"

Model voxel axes are the game's: x forward, y right, z up.
Needs: pip install trimesh scipy pillow numpy
"""
import os, sys
import numpy as np
import trimesh
from scipy import ndimage
from scipy.cluster.vq import kmeans2

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def snapper_parts(x, y, z, crystal, dims):
    """Part name for every voxel of the Giant Crystal Snapper (80 long, 37 wide, 30 tall)."""
    cy = dims[1] / 2.0
    part = np.full(x.shape, "Shell", dtype=object)
    near = np.abs(y - cy) <= 7
    part[(x < 30) & (z <= 12)] = "Tail"
    legs = z <= 5
    part[legs & (x >= 26) & (x <= 47) & (y < cy)] = "LegBL"
    part[legs & (x >= 26) & (x <= 47) & (y >= cy)] = "LegBR"
    part[legs & (x >= 52) & (x <= 72) & (y < cy)] = "LegFL"
    part[legs & (x >= 52) & (x <= 72) & (y >= cy)] = "LegFR"
    part[(x >= 63) & (x < 68) & (z >= 6) & (z <= 13) & near] = "Neck"
    head = (x >= 68) & (z >= 5) & near
    part[head] = "Head"
    part[head & (z <= 9)] = "Jaw"
    part[crystal] = "Crystal"  # split into connected clusters later
    return part


MODELS = {
    "snapper": dict(
        out="Snapper", length_voxels=80, forward="+z", colors=22, saturation=1.7, gain=0.92,
        parts=snapper_parts,
        origin=(50, None, 0),
        # name: (parent, pivot x, y, z); y None = center line
        joints={
            "Shell": ("-", 32, None, 4),
            "Neck": ("Shell", 63, None, 10),
            "Head": ("Neck", 68, None, 10),
            "Jaw": ("Head", 69, None, 9),
            "LegFL": ("Shell", 62, "L", 6), "LegFR": ("Shell", 62, "R", 6),
            "LegBL": ("-", 37, "L", 6), "LegBR": ("-", 37, "R", 6),
            "Tail": ("-", 30, None, 8),
        },
    ),
}


def load_mesh(path):
    s = trimesh.load(path)
    if isinstance(s, trimesh.Scene):
        meshes = []
        for node in s.graph.nodes_geometry:
            T, name = s.graph[node]
            g = s.geometry[name].copy()
            g.apply_transform(T)
            meshes.append(g)
        if len(meshes) != 1:
            raise SystemExit("expected one textured mesh, found %d" % len(meshes))
        return meshes[0]
    return s


def to_game(points, forward):
    """glTF axes (y up, right handed) to game axes (x forward, y right, z up)."""
    x, y, z = points[:, 0], points[:, 1], points[:, 2]
    if forward == "+z":
        return np.stack([z, -x, y], 1)
    if forward == "-z":
        return np.stack([-z, x, y], 1)
    if forward == "+x":
        return np.stack([x, z, y], 1)
    return np.stack([-x, -z, y], 1)


def voxelize(spec, path):
    g = load_mesh(path)
    tex = np.asarray(g.visual.material.baseColorTexture.convert("RGB"))
    TH, TW, _ = tex.shape
    pts, fi = trimesh.sample.sample_surface(g, 2_000_000)
    bc = trimesh.triangles.points_to_barycentric(g.triangles[fi], pts)
    uv = (g.visual.uv[g.faces[fi]] * bc[:, :, None]).sum(1)
    px = np.clip((uv[:, 0] % 1) * TW, 0, TW - 1).astype(int)
    py = np.clip((1 - (uv[:, 1] % 1)) * TH, 0, TH - 1).astype(int)
    cols = tex[py, px].astype(np.float64)

    gp = to_game(pts, spec["forward"])
    lo = gp.min(0)
    pitch = (gp[:, 0].max() - lo[0]) / spec["length_voxels"]
    idx = np.minimum(np.floor((gp - lo) / pitch).astype(int), np.ceil((gp.max(0) - lo) / pitch).astype(int) - 1)
    dims = tuple(idx.max(0) + 1)
    acc = np.zeros(dims + (3,)); cnt = np.zeros(dims, np.int32)
    np.add.at(acc, tuple(idx.T), cols); np.add.at(cnt, tuple(idx.T), 1)
    surf = cnt > 0
    col = np.zeros_like(acc); col[surf] = acc[surf] / cnt[surf][:, None]
    # Solid inside: fill enclosed holes, then give inner voxels the nearest surface color.
    occ = ndimage.binary_fill_holes(ndimage.binary_closing(surf, iterations=1)) | surf
    _, near = ndimage.distance_transform_edt(~surf, return_indices=True)
    col = col[near[0], near[1], near[2]]
    # Keep a 2-voxel shell: the inside is never seen and only bloats the file.
    inner = ndimage.binary_erosion(occ, iterations=2)
    occ &= ~inner
    return occ, col, dims


def quantize(colors, k, seed=3):
    np.random.seed(seed)
    cent, lab = kmeans2(colors.astype(np.float64), k, minit="++", seed=seed)
    return np.clip(np.round(cent), 0, 255).astype(int), lab


def grade(pal, saturation, gain):
    """Tripo textures come out greyish under our sun: push saturation and brightness a little."""
    p = pal.astype(np.float64)
    grey = p.mean(1, keepdims=True)
    p = (grey + (p - grey) * saturation) * gain
    return np.clip(np.round(p), 0, 255).astype(int)


def build(name, path):
    spec = MODELS[name]
    occ, col, dims = voxelize(spec, path)
    xs, ys, zs = np.nonzero(occ)
    c = col[xs, ys, zs]
    crystal = (c[:, 2] > 190) & (c[:, 0] < 170) & (c[:, 2] - c[:, 0] > 70)
    part = spec["parts"](xs, ys, zs, crystal, dims)

    # Colors: k-means over the body, a few separate ones for crystals.
    pal_body, lab_body = quantize(c[~crystal], spec["colors"])
    pal_body = grade(pal_body, spec.get("saturation", 1.0), spec.get("gain", 1.0))
    labels = np.zeros(len(c), int)
    labels[~crystal] = lab_body
    palette = [tuple(p) for p in pal_body]
    if crystal.any():
        pal_cry, lab_cry = quantize(c[crystal], 4)
        # Deeper cyan: the glow material adds the brightness.
        pal_cry = np.clip(pal_cry * np.array([0.35, 0.8, 1.0]) + np.array([0, 10, 20]), 0, 255).astype(int)
        labels[crystal] = lab_cry + len(palette)
        palette += [tuple(p) for p in pal_cry]

    cy = (dims[1] - 1) / 2.0
    ox, oy, oz = spec["origin"]
    origin = (ox, cy if oy is None else oy, oz)
    lines = ["CMVOX 1", "origin %g %g %g" % origin, "colors %d" % len(palette)]
    lines += ["%d %d %d" % p for p in palette]

    def emit(pname, parent, pivot, glow, mask):
        lines.append("part %s %s %g %g %g %d %d" % (pname, parent, pivot[0], pivot[1], pivot[2], glow, mask.sum()))
        for X, Y, Z, L in zip(xs[mask], ys[mask], zs[mask], labels[mask]):
            lines.append("%d %d %d %d" % (X, Y, Z, L))

    for pname, (parent, jx, jy, jz) in spec["joints"].items():
        mask = part == pname
        if jy == "L" or jy == "R":
            sel = ys[mask]
            jy = float(sel.mean()) if len(sel) else (cy - 6 if jy == "L" else cy + 6)
        elif jy is None:
            jy = cy
        emit(pname, parent, (jx, jy, jz), 0, mask)

    # Crystal clusters: connected groups, each with its own part on the shell.
    cm = part == "Crystal"
    if cm.any():
        grid = np.zeros(dims, bool); grid[xs[cm], ys[cm], zs[cm]] = True
        lab, n = ndimage.label(grid, structure=np.ones((3, 3, 3)))
        sizes = ndimage.sum(grid, lab, range(1, n + 1))
        keep = [i + 1 for i in np.argsort(-sizes) if sizes[i] >= 6]
        for k, li in enumerate(keep):
            m = cm & (lab[xs, ys, zs] == li)
            base = (xs[m].mean(), ys[m].mean(), zs[m].min())
            emit("Crystal%d" % k, "Shell", base, 1, m)
        stray = cm & ~np.isin(lab[xs, ys, zs], keep)
        part[stray] = "Shell"

    os.makedirs(os.path.join(ROOT, "Content", "Models"), exist_ok=True)
    out = os.path.join(ROOT, "Content", "Models", spec["out"] + ".cmvox")
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    counts = {p: int((part == p).sum()) for p in sorted(set(part))}
    print("dims", dims, "voxels", len(xs), "colors", len(palette))
    print(counts)
    print("wrote", out)


if __name__ == "__main__":
    build(sys.argv[1], sys.argv[2])
