"""Shaded voxel previews of the deer rig, at rest or in a clip pose.

    python Tools/deer/render_deer.py [out_dir]

Writes deer_hero.jpg, deer_turnaround.jpg (four views of the rest pose) and deer_poses.jpg (a frame from each
starter clip in Content/Anim/Deer). Uses the same clip rules as the game: rotation = rest (zero)
then FRotator(pitch, yaw, roll); location = rest + clip x/y/z (cm); scale multiplies.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_deer  # noqa: E402

ROOT = gen_deer.ROOT
V = gen_deer.V


def rot(pitch=0.0, yaw=0.0, roll=0.0):
    """FRotator in game axes (X forward, Y right, Z up): pitch + raises +X toward +Z, yaw + turns
    +X toward +Y, roll + tips +Z toward -Y. Applied roll, then pitch, then yaw."""
    p, y, r = (math.radians(a) for a in (pitch, yaw, roll))
    Rz = np.array([[math.cos(y), -math.sin(y), 0], [math.sin(y), math.cos(y), 0], [0, 0, 1]])
    Ry = np.array([[math.cos(p), 0, -math.sin(p)], [0, 1, 0], [math.sin(p), 0, math.cos(p)]])
    Rx = np.array([[1, 0, 0], [0, math.cos(r), math.sin(r)], [0, -math.sin(r), math.cos(r)]])
    return Rz @ Ry @ Rx


# --- clip sampling (cm-anim v1) ---------------------------------------------------------------

EASE = {
    'linear': lambda u: u, 'smooth': lambda u: u * u * (3 - 2 * u), 'in': lambda u: u * u,
    'out': lambda u: 1 - (1 - u) ** 2, 'step': lambda u: 0.0,
    'back': lambda u: 1 + 2.70158 * (u - 1) ** 3 + 1.70158 * (u - 1) ** 2,
}


def sample(keys, t, dur, loop):
    if len(keys) == 1:
        return keys[0][1]
    if loop:
        t = t % dur
    if t <= keys[0][0]:
        return keys[0][1]
    for i in range(len(keys) - 1):
        a, b = keys[i], keys[i + 1]
        if a[0] <= t <= b[0]:
            u = (t - a[0]) / max(b[0] - a[0], 1e-9)
            ease = a[2] if len(a) > 2 else 'auto'
            if ease == 'auto':
                # Catmull-Rom like the game (one-sided at the ends; good enough for a preview).
                p0 = keys[i - 1] if i > 0 else a
                p3 = keys[i + 2] if i + 2 < len(keys) else b
                m1 = (b[1] - p0[1]) / max(b[0] - p0[0], 1e-9) * (b[0] - a[0])
                m2 = (p3[1] - a[1]) / max(p3[0] - a[0], 1e-9) * (b[0] - a[0])
                u2, u3 = u * u, u * u * u
                return ((2 * u3 - 3 * u2 + 1) * a[1] + (u3 - 2 * u2 + u) * m1
                        + (-2 * u3 + 3 * u2) * b[1] + (u3 - u2) * m2)
            return a[1] + (b[1] - a[1]) * EASE[ease](u)
    return keys[-1][1]


def pose_at(clip, t):
    out = {}
    for bone, chans in clip['tracks'].items():
        out[bone] = {c: sample(k, t, clip['duration'], clip['loop']) for c, k in chans.items()}
    return out


# --- forward kinematics -----------------------------------------------------------------------

def world_voxels(pose=None):
    """[(8 corners (8x3) in cm, colour index, part name, cell, grid)] for every filled voxel."""
    pose = pose or {}
    ps = gen_deer.parts()
    by = {p[0]: p for p in ps}
    mats = {}
    rp = pose.get('_root', {})
    mats['Root'] = (np.eye(3), np.array([rp.get('x', 0), rp.get('y', 0), rp.get('z', 0)], float), np.eye(3))

    def get(name):
        if name in mats:
            return mats[name]
        _, parent, g, piv, at = by[name]
        PR, PT, _ = get(parent)
        parent_at = by[parent][4] if parent in by else np.zeros(3)
        ch = pose.get(name, {})
        local_t = (at - parent_at) + np.array([ch.get('x', 0), ch.get('y', 0), ch.get('z', 0)], float)
        R = rot(ch.get('pitch', 0), ch.get('yaw', 0), ch.get('roll', 0))
        S = np.diag([ch.get('sx', 1), ch.get('sy', 1), ch.get('sz', 1)])
        mats[name] = (PR @ R, PR @ local_t + PT, S)
        return mats[name]

    corners = np.array([[i, j, k] for i in (0, 1) for j in (0, 1) for k in (0, 1)], float)
    out = []
    for name, parent, g, piv, at in ps:
        if pose.get(name, {}).get('show', 1) < 0.5:
            continue
        R, T, S = get(name)
        for cell in np.argwhere(g > 0):
            local = ((cell + corners) - piv) * V
            w = (R @ (S @ local.T)).T + T
            out.append((w, int(g[tuple(cell)]), name, tuple(cell), g))
    return out


# Cube faces: (corner indices in drawing order, outward normal in grid space, neighbour offset).
FACES = [
    ((0, 1, 3, 2), (-1, 0, 0)), ((4, 6, 7, 5), (1, 0, 0)),
    ((0, 4, 5, 1), (0, -1, 0)), ((2, 3, 7, 6), (0, 1, 0)),
    ((0, 2, 6, 4), (0, 0, -1)), ((1, 5, 7, 3), (0, 0, 1)),
]


def render(pose, az_deg, elev_deg=24, size=(520, 620), scale=2.4, center=(0, 0, 80), bg=(246, 244, 240)):
    """Orthographic view. Drawn in a right-handed copy of the world (game Y flipped), so the deer
    is not mirrored. az_deg is where the camera stands: 0 in front of the deer, -90 at its right
    side, -45 front-right three-quarter."""
    vox = world_voxels(pose)
    F = np.array([1.0, -1.0, 1.0])
    a, e = math.radians(az_deg), math.radians(elev_deg)
    to_cam = np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
    fwd = -to_cam
    right = np.cross(fwd, [0, 0, 1.0]); right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    light = np.array([0.45, -0.35, 0.82]); light /= np.linalg.norm(light)
    c = np.array(center, float) * F
    polys = []
    for w, col, name, cell, g in vox:
        w = w * F
        cen = w.mean(0)
        sx, sy, sz = g.shape
        for idx, nrm in FACES:
            nb = (cell[0] + nrm[0], cell[1] + nrm[1], cell[2] + nrm[2])
            if 0 <= nb[0] < sx and 0 <= nb[1] < sy and 0 <= nb[2] < sz and g[nb] > 0:
                continue
            q = w[list(idx)]
            mid = q.mean(0)
            n = mid - cen
            n /= np.linalg.norm(n)
            if np.dot(n, fwd) >= -1e-6:
                continue
            depth = np.dot(mid - c, fwd)
            shade = 0.58 + 0.42 * max(0.0, float(np.dot(n, light)))
            rgb = tuple(min(255, int(ch * shade)) for ch in gen_deer.PALETTE[col])
            pts = [(size[0] / 2 + np.dot(p - c, right) * scale, size[1] / 2 - np.dot(p - c, up) * scale) for p in q]
            polys.append((depth, pts, rgb))
    polys.sort(key=lambda p: -p[0])
    img = Image.new('RGB', size, bg)
    d = ImageDraw.Draw(img)
    ground = [np.array([x, y, 0.0]) * F for x, y in ((-55, -30), (55, -30), (55, 30), (-55, 30))]
    gp = [(size[0] / 2 + np.dot(p - c, right) * scale, size[1] / 2 - np.dot(p - c, up) * scale) for p in ground]
    d.polygon(gp, fill=(232, 228, 220))
    for _, pts, rgb in polys:
        d.polygon(pts, fill=rgb, outline=tuple(max(0, int(ch * 0.85)) for ch in rgb))
    return img


def label(img, text):
    d = ImageDraw.Draw(img)
    d.text((12, 10), text, fill=(60, 50, 44))
    return img


def strip(imgs):
    w = sum(i.width for i in imgs)
    h = max(i.height for i in imgs)
    out = Image.new('RGB', (w, h), (246, 244, 240))
    x = 0
    for i in imgs:
        out.paste(i, (x, 0)); x += i.width
    return out


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else HERE
    os.makedirs(out_dir, exist_ok=True)
    hero = render({}, -40, size=(900, 1000), scale=4.2, center=(0, 0, 84))
    hero.save(os.path.join(out_dir, 'deer_hero.jpg'), quality=92)
    views = [(-40, 'three-quarter'), (-90, 'right side'), (0, 'front'), (-140, 'back three-quarter')]
    strip([label(render({}, a), t) for a, t in views]).save(os.path.join(out_dir, 'deer_turnaround.jpg'), quality=92)
    clip_dir = os.path.join(ROOT, 'Content', 'Anim', 'Deer')
    frames = []
    if os.path.isdir(clip_dir):
        picks = [('Idle', 0.0), ('Walk', 0.3), ('Run', 0.35), ('Graze', 0.1), ('Alert', 0.55), ('Rest', 0.0)]
        for name, frac in picks:
            p = os.path.join(clip_dir, name + '.cmanim.json')
            if not os.path.exists(p):
                continue
            clip = json.load(open(p))
            t = min(frac, 1.0) * clip['duration']
            frames.append(label(render(pose_at(clip, t), -70), f'{name} @ {t:.2f}s'))
    if frames:
        strip(frames).save(os.path.join(out_dir, 'deer_poses.jpg'), quality=92)
    print('previews in', out_dir)


if __name__ == '__main__':
    main()
