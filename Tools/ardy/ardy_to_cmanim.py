"""Turns NVIDIA ARDY motion (.npz from ARDY's scripts/generate.py) into a cm-anim v1 clip for the hero.

    python Tools/ardy/ardy_to_cmanim.py outputs/jump.npz --name Jump
    python Tools/ardy/ardy_to_cmanim.py outputs/walk.npz --name WalkArdy --loop --preview walk.png

The clip lands in Content/Anim/Hero/<Name>.cmanim.json, so a running development build picks it up
with no rebuild (see anim-studio CLIP_FORMAT.md). Polish it in the Animation Studio from there:
ARDY moves like a real adult, the hero is chibi, so most clips want some exaggeration.

How the retarget works
- ARDY gives world joint positions (metres, Y up) on its Core (27 joint) or SOMA (77 joint) skeleton.
- Every hero limb part (ArmL, ForearmL, HandL, LegL, ShinL, FootL, the right side, Torso) is aimed
  along the matching ARDY bone, with its twist taken from the elbow or knee bend (or the thumb for
  hands). Aiming by direction means the two skeletons' rest poses and proportions never have to
  agree: the hero rests with arms down, ARDY's skeletons don't.
- The head has no face joints on the Core skeleton, so it uses ARDY's own head rotation relative to
  the chest instead.
- _root gets the hips' travel (scaled from ARDY's leg length to the hero's), their height change, and
  the facing turn (yaw). A looping clip is made in place: its travel becomes moveSpeed instead.
- Foot events (FootL, FootR) come from ARDY's foot contacts.

Rotations are written as Unreal FRotator(pitch, yaw, roll) in the parent part's space, the same
convention as the C++ clip player (pitch + swings an arm or leg forward, ArmL roll + raises it out
to the side).
"""
import argparse
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
HERO_RIG = os.path.join(REPO, 'Tools', 'hero', 'HeroRig.cmmodel.json')
OUT_DIR = os.path.join(REPO, 'Content', 'Anim', 'Hero')

# ARDY joint names per skeleton, for the joints the retarget reads.
SKELETONS = {
    'core': {
        'count': 27,
        'names': ['Hips', 'Spine', 'Spine1', 'Spine2', 'Spine3', 'Neck', 'Head',
                  'RightShoulder', 'RightArm', 'RightForeArm', 'RightHand', 'RightHandEnd', 'RightHandThumb1',
                  'LeftShoulder', 'LeftArm', 'LeftForeArm', 'LeftHand', 'LeftHandEnd', 'LeftHandThumb1',
                  'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase',
                  'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase'],
        'map': {'hips': 'Hips', 'chest': 'Spine3', 'neck': 'Neck', 'head': 'Head',
                'arm': 'Arm', 'forearm': 'ForeArm', 'hand': 'Hand', 'handEnd': 'HandEnd', 'thumb': 'HandThumb1',
                'thigh': 'UpLeg', 'shin': 'Leg', 'foot': 'Foot', 'toe': 'ToeBase'},
    },
    'soma': {
        'count': 77,
        'names': None,  # read from the file when present; otherwise the order below
        'map': {'hips': 'Hips', 'chest': 'Chest', 'neck': 'Neck1', 'head': 'Head',
                'arm': 'Arm', 'forearm': 'ForeArm', 'hand': 'Hand', 'handEnd': 'HandMiddle1', 'thumb': 'HandThumb1',
                'thigh': 'Leg', 'shin': 'Shin', 'foot': 'Foot', 'toe': 'ToeBase'},
    },
}


def soma77_names():
    """somaskel77 joint order (ardy/skeleton/definitions.py, SOMASkeleton77)."""
    names = ['Hips', 'Spine1', 'Spine2', 'Chest', 'Neck1', 'Neck2', 'Head', 'HeadEnd', 'Jaw', 'LeftEye', 'RightEye']
    for side in ('Left', 'Right'):
        names += [side + 'Shoulder', side + 'Arm', side + 'ForeArm', side + 'Hand']
        names += [side + 'HandThumb1', side + 'HandThumb2', side + 'HandThumb3', side + 'HandThumbEnd']
        for finger in ('Index', 'Middle', 'Ring', 'Pinky'):
            names += [side + 'Hand' + finger + s for s in ('1', '2', '3', '4', 'End')]
    for side in ('Left', 'Right'):
        names += [side + 'Leg', side + 'Shin', side + 'Foot', side + 'ToeBase', side + 'ToeEnd']
    return names


SKELETONS['soma']['names'] = soma77_names()


# ---------------------------------------------------------------- Unreal rotation helpers
# Matrices here use Unreal's row convention: row i is where local axis i points in the parent's space,
# and a vector maps as v_parent = v_local @ M. Componentwise cross products are fine in Unreal's
# left-handed space as long as frames are built as Z = X x Y.

def rotator_to_matrix(p, y, r):
    """FRotationMatrix(FRotator(p, y, r)) as a 3x3 array of rows X, Y, Z."""
    sp, cp = math.sin(math.radians(p)), math.cos(math.radians(p))
    sy, cy = math.sin(math.radians(y)), math.cos(math.radians(y))
    sr, cr = math.sin(math.radians(r)), math.cos(math.radians(r))
    return np.array([
        [cp * cy, cp * sy, sp],
        [sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp],
        [-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp],
    ])


def matrix_to_rotator(m):
    """FMatrix::Rotator(): (pitch, yaw, roll) in degrees."""
    x = m[0]
    pitch = math.degrees(math.atan2(x[2], math.sqrt(x[0] ** 2 + x[1] ** 2)))
    yaw = math.degrees(math.atan2(x[1], x[0]))
    sy_axis = rotator_to_matrix(pitch, yaw, 0.0)[1]
    roll = math.degrees(math.atan2(float(np.dot(m[2], sy_axis)), float(np.dot(m[1], sy_axis))))
    return pitch, yaw, roll


def normalize(v, eps=1e-9):
    n = np.linalg.norm(v)
    return v / n if n > eps else v * 0.0


def frame(primary, secondary):
    """Orthonormal rows (e1 = primary, e2 = secondary made perpendicular, e3 = e1 x e2)."""
    e1 = normalize(primary)
    e2 = normalize(secondary - np.dot(secondary, e1) * e1)
    if np.linalg.norm(e2) < 0.5:  # secondary parallel to primary: pick anything perpendicular
        alt = np.array([0.0, 1.0, 0.0]) if abs(e1[1]) < 0.9 else np.array([1.0, 0.0, 0.0])
        e2 = normalize(alt - np.dot(alt, e1) * e1)
    return np.array([e1, e2, np.cross(e1, e2)])


def aim(rest_primary, rest_secondary, primary, secondary):
    """Rotation (row convention) taking the rest frame onto the target frame; also the part's
    global axes, since every hero body part rests at rotation 0."""
    return frame(rest_primary, rest_secondary).T @ frame(primary, secondary)


# ---------------------------------------------------------------- hero rig

def load_hero(path=HERO_RIG):
    with open(path, encoding='utf-8') as f:
        rig = json.load(f)
    vox = float(rig.get('voxelSize', 3))
    parts = {p['name']: p for p in rig['parts']}

    def offset(name):
        return np.array(parts[name]['offset'], dtype=float) * vox

    hero = {
        'parts': parts,
        'voxel': vox,
        'offset': offset,
        'parent': {n: p.get('parent') for n, p in parts.items()},
    }
    # Leg length (hip pivot to ankle pivot) and hip height, in cm at 100%.
    legs = []
    for s in 'LR':
        legs.append(np.linalg.norm(offset('Shin' + s)) + np.linalg.norm(offset('Foot' + s)))
    hero['leg'] = float(np.mean(legs))
    hero['hip_height'] = float(np.mean([offset('Leg' + s)[2] for s in 'LR']))
    return hero


def hinge_axis(upper, lower, fallback, sign):
    """Hinge (elbow or knee) axis from the bend; leans on fallback when the limb is nearly straight.
    sign: +1 for knees (shin swings back), -1 for elbows (forearm swings forward)."""
    return sign * np.cross(normalize(upper), normalize(lower)) + 0.25 * fallback


def rest_dirs(hero, foot_slope=0.0):
    """Rest aim directions (cm space, x forward, y right, z up) for each driven part.
    foot_slope: degrees the source skeleton's ankle-to-toe line points down when the foot is flat."""
    o = hero['offset']
    y = np.array([0.0, 1.0, 0.0])
    d = {'Torso': (np.array([0.0, 0.0, 1.0]), y)}
    fs = math.radians(foot_slope)
    for s in 'LR':
        arm, fore = normalize(o('Forearm' + s)), normalize(o('Hand' + s))
        leg, shin = normalize(o('Shin' + s)), normalize(o('Foot' + s))
        elbow = hinge_axis(arm, fore, y, -1.0)
        knee = hinge_axis(leg, shin, y, 1.0)
        d['Arm' + s] = (arm, elbow)
        d['Forearm' + s] = (fore, elbow)
        d['Hand' + s] = (fore, np.array([1.0, 0.0, 0.0]))  # thumb forward, palm in
        d['Leg' + s] = (leg, knee)
        d['Shin' + s] = (shin, knee)
        d['Foot' + s] = (np.array([math.cos(fs), 0.0, -math.sin(fs)]), knee)
    return d


# ---------------------------------------------------------------- ARDY input

def load_ardy(path):
    data = np.load(path, allow_pickle=False)
    pos = np.asarray(data['posed_joints'], dtype=float)
    if pos.ndim == 4:  # batched file: take the first sample
        pos = pos[0]
    nj = pos.shape[1]
    kind = next((k for k, s in SKELETONS.items() if s['count'] == nj), None)
    if kind is None:
        raise SystemExit(f'{path}: {nj} joints; expected the Core (27) or SOMA (77) skeleton. '
                         'The G1 robot skeleton is not supported.')
    rots = None
    if 'global_rot_mats' in data.files:
        rots = np.asarray(data['global_rot_mats'], dtype=float)
        if rots.ndim == 5:
            rots = rots[0]
    contacts = None
    if 'foot_contacts' in data.files:
        contacts = np.asarray(data['foot_contacts']).astype(float)
        if contacts.ndim == 3:
            contacts = contacts[0]
    fps = float(data['fps']) if 'fps' in data.files else 20.0
    text = str(data['text']) if 'text' in data.files else ''
    names = SKELETONS[kind]['names']
    return {'pos': pos, 'rots': rots, 'contacts': contacts, 'fps': fps, 'text': text, 'kind': kind,
            'index': {n: i for i, n in enumerate(names)}, 'map': SKELETONS[kind]['map']}


def joint(ardy, role, side=''):
    name = ardy['map'][role]
    if side:
        name = ('Left' if side == 'L' else 'Right') + name
    return ardy['index'][name]


def ardy_basis(ardy):
    """3x3 C with hero = C @ ardy for vectors (x forward, y right, z up), and the axis ARDY's rest pose
    faces. ARDY is Y up; which horizontal axis is 'right' is read off the motion itself (hips line and
    which way the toes point), so a handedness mix-up can't mirror the clip."""
    p = ardy['pos']
    up = np.array([0.0, 1.0, 0.0])
    right = p[:, joint(ardy, 'thigh', 'R')] - p[:, joint(ardy, 'thigh', 'L')]
    right[:, 1] = 0.0
    toes = (p[:, joint(ardy, 'toe', 'L')] - p[:, joint(ardy, 'foot', 'L')]) + \
           (p[:, joint(ardy, 'toe', 'R')] - p[:, joint(ardy, 'foot', 'R')])
    fwd_guess = np.cross(np.broadcast_to(up, right.shape), right)
    s = 1.0 if np.sum(fwd_guess * toes) >= 0 else -1.0
    # forward = s * (up x right). Hero axes in ARDY components: forward = +Z, right = (-s, 0, 0), up = +Y.
    C = np.array([[0.0, 0.0, 1.0], [-s, 0.0, 0.0], [0.0, 1.0, 0.0]])
    return C


# ---------------------------------------------------------------- retarget

def smooth(x, window):
    """Centred moving average along axis 0."""
    if window <= 1 or len(x) < 3:
        return x
    k = int(window) | 1
    pad = k // 2
    pad = min(pad, len(x) - 1)
    k = 2 * pad + 1
    # Odd reflection at the ends keeps a steady trend (a turn) going instead of flattening it.
    xp = np.concatenate([2 * x[:1] - x[pad:0:-1], x, 2 * x[-1:] - x[-2:-pad - 2:-1]])
    ker = np.ones(k) / k
    if x.ndim == 1:
        return np.convolve(xp, ker, mode='valid')
    return np.stack([np.convolve(xp[:, i], ker, mode='valid') for i in range(x.shape[1])], axis=1)


def retarget(ardy, hero, loop=False, in_place=None):
    """Per-frame channels: {track: {channel: np.array(T)}}, plus root speed and events."""
    C = ardy_basis(ardy)
    P = ardy['pos'] @ C.T * 100.0  # hero axes, cm (ARDY scale for now)
    T = P.shape[0]
    fps = ardy['fps']

    def J(role, side=''):
        return P[:, joint(ardy, role, side)]

    dirs = rest_dirs(hero, foot_slope=flat_foot_slope(J))

    # Scale: hero leg length over ARDY's.
    ardy_leg = np.median(np.concatenate([
        np.linalg.norm(J('shin', s) - J('thigh', s), axis=1) + np.linalg.norm(J('foot', s) - J('shin', s), axis=1)
        for s in 'LR']))
    scale = hero['leg'] / max(ardy_leg, 1e-6)

    # Facing (yaw) from the hips line, smoothed so the pelvis swing of a stride stays in the legs.
    right = J('thigh', 'R') - J('thigh', 'L')
    yaw = np.unwrap(np.arctan2(-right[:, 0], right[:, 1]))
    yaw = smooth(yaw, round(fps * 0.4))
    yaw_rel = yaw - yaw[0]

    hips = J('hips')
    travel = hips[:, :2] - hips[0, :2]
    c0, s0 = math.cos(-yaw[0]), math.sin(-yaw[0])
    travel = travel @ np.array([[c0, s0], [-s0, c0]])  # into the start facing's frame
    travel *= scale

    # Height: hip height above the standing hip height (leg length + ankle height).
    feet_z = np.minimum(J('foot', 'L')[:, 2], J('foot', 'R')[:, 2])
    ankle = np.percentile(feet_z, 10)
    hip_line = 0.5 * (J('thigh', 'L')[:, 2] + J('thigh', 'R')[:, 2])
    root_z = (hip_line - (ardy_leg + ankle)) * scale

    if in_place is None:
        in_place = loop
    move_speed = 0.0
    dur = (T - 1) / fps if loop else T / fps
    if in_place:
        dist = np.linalg.norm(travel[-1] - travel[0])
        move_speed = dist / max((T - 1) / fps, 1e-6)
        # Remove the steady travel and turn; keep the sway around it.
        lin = np.linspace(0.0, 1.0, T)[:, None]
        travel = travel - travel[0] - lin * (travel[-1] - travel[0])
        yaw_rel = yaw_rel - np.linspace(0.0, 1.0, T) * (yaw_rel[-1] - yaw_rel[0])

    out = {'_root': {'x': travel[:, 0], 'y': travel[:, 1], 'z': root_z,
                     'yaw': np.degrees(yaw_rel)}}
    for track in ['Torso', 'Head'] + [p + s for s in 'LR' for p in ('Arm', 'Forearm', 'Hand', 'Leg', 'Shin', 'Foot')]:
        out[track] = {'pitch': np.zeros(T), 'yaw': np.zeros(T), 'roll': np.zeros(T)}

    head_rel = head_relative_rotations(ardy, C)

    for t in range(T):
        cy, sy = math.cos(yaw[t]), math.sin(yaw[t])
        # Heading frame rows: forward, right, up (Unreal row convention); world -> body: v @ H.T
        H = np.array([[cy, sy, 0.0], [-sy, cy, 0.0], [0.0, 0.0, 1.0]])

        def b(v):
            return H @ v

        G = {'Root': np.eye(3)}
        # Torso
        up = b(J('neck')[t] - J('hips')[t])
        shoulders = b(J('arm', 'R')[t] - J('arm', 'L')[t])
        G['Torso'] = aim(*dirs['Torso'], up, shoulders)
        for s in 'LR':
            # Arm chain. The elbow's hinge axis comes from the bend; nearly straight, it leans on the
            # torso's right axis so the twist stays steady.
            ua = b(J('forearm', s)[t] - J('arm', s)[t])
            fa = b(J('hand', s)[t] - J('forearm', s)[t])
            hinge = hinge_axis(ua, fa, G['Torso'][1], -1.0)
            G['Arm' + s] = aim(*dirs['Arm' + s], ua, hinge)
            G['Forearm' + s] = aim(*dirs['Forearm' + s], fa, hinge)
            hd = b(J('handEnd', s)[t] - J('hand', s)[t])
            th = b(J('thumb', s)[t] - J('hand', s)[t])
            G['Hand' + s] = aim(*dirs['Hand' + s], hd, th)
            # Leg chain; knee hinge leans on the body's right axis when straight.
            th_v = b(J('shin', s)[t] - J('thigh', s)[t])
            sh_v = b(J('foot', s)[t] - J('shin', s)[t])
            knee = hinge_axis(th_v, sh_v, np.array([0.0, 1.0, 0.0]), 1.0)
            G['Leg' + s] = aim(*dirs['Leg' + s], th_v, knee)
            G['Shin' + s] = aim(*dirs['Shin' + s], sh_v, knee)
            ft = b(J('toe', s)[t] - J('foot', s)[t])
            G['Foot' + s] = aim(*dirs['Foot' + s], ft, G['Shin' + s][1])
        # Head: aimed when the skeleton has face joints (SOMA), else ARDY's own neck+head rotation
        # relative to the chest, on top of our torso.
        if 'HeadEnd' in ardy['index']:
            ix = ardy['index']
            G['Head'] = aim(np.array([0.0, 0.0, 1.0]), np.array([0.0, 1.0, 0.0]),
                            b(P[t, ix['HeadEnd']] - P[t, ix['Head']]), b(P[t, ix['RightEye']] - P[t, ix['LeftEye']]))
        elif head_rel is not None:
            G['Head'] = head_rel[t] @ G['Torso']
        else:
            G['Head'] = G['Torso']

        for track in out:
            if track == '_root':
                continue
            parent = hero['parent'][track]
            local = G[track] @ G[parent].T
            p_, y_, r_ = matrix_to_rotator(local)
            out[track]['pitch'][t], out[track]['yaw'][t], out[track]['roll'][t] = p_, y_, r_

    # Unwrap angles so keys never jump across +/-180.
    for track, chans in out.items():
        for ch in ('pitch', 'yaw', 'roll'):
            if ch in chans:
                chans[ch] = np.degrees(np.unwrap(np.radians(chans[ch])))

    events = foot_events(ardy, T)
    return out, {'scale': scale, 'moveSpeed': move_speed, 'duration': dur, 'events': events, 'frames': T}


def flat_foot_slope(J):
    """Degrees the ankle-to-toe line points down on frames where that foot is lowest (planted, so flat)."""
    slopes = []
    for s in 'LR':
        v = J('toe', s) - J('foot', s)
        h = J('toe', s)[:, 2]
        planted = h <= np.min(h) + 3.0  # cm
        ang = np.degrees(np.arctan2(-v[:, 2], np.linalg.norm(v[:, :2], axis=1)))
        slopes.append(ang[planted])
    return float(np.median(np.concatenate(slopes)))


def head_relative_rotations(ardy, C):
    """Per-frame head rotation relative to the chest, as Unreal row matrices in hero axes, or None.
    ARDY's local rotations are identity at its rest pose, whose joint frames line up with the world;
    the rest pose faces whichever way the hips' rotation says, checked against the measured facing."""
    R = ardy['rots']
    if R is None:
        return None
    ch, hd, hips = joint(ardy, 'chest'), joint(ardy, 'head'), joint(ardy, 'hips')
    # Which way does the rest pose face? Rotate +Z by the hips' rotation and compare with the toes.
    p = ardy['pos']
    toes = (p[:, joint(ardy, 'toe', 'L')] - p[:, joint(ardy, 'foot', 'L')]) + \
           (p[:, joint(ardy, 'toe', 'R')] - p[:, joint(ardy, 'foot', 'R')])
    rest_fwd = np.einsum('tij,j->ti', R[:, hips], np.array([0.0, 0.0, 1.0]))
    flip = np.sum(rest_fwd * toes) < 0
    Cr = C.copy()
    if flip:  # rest pose faces -Z: turn the basis 180 degrees about up
        Cr = np.diag([-1.0, -1.0, 1.0]) @ C
    out = np.zeros((R.shape[0], 3, 3))
    for t in range(R.shape[0]):
        rel = R[t, ch].T @ R[t, hd]          # column convention, ARDY axes
        rh = Cr @ rel @ Cr.T                 # column convention, hero axes
        out[t] = rh.T                        # Unreal row convention
    return out


def foot_events(ardy, T):
    c = ardy['contacts']
    if c is None or c.shape[-1] < 4:
        return []
    fps = ardy['fps']
    ev = []
    # Core: [L heel, L toe, R heel, R toe]. SOMA 77: [L heel, L toe, L toe end, R heel, R toe, R toe end].
    pairs = (('FootL', (0, 1)), ('FootR', (3, 4))) if c.shape[-1] >= 6 else (('FootL', (0, 1)), ('FootR', (2, 3)))
    for name, cols in pairs:
        on = (c[:, cols[0]] > 0.5) | (c[:, cols[1]] > 0.5)
        for t in range(1, T):
            if on[t] and not on[t - 1]:
                ev.append({'t': round(t / fps, 3), 'name': name})
    return sorted(ev, key=lambda e: e['t'])


# ---------------------------------------------------------------- keys

def reduce_keys(times, values, tol):
    """Ramer-Douglas-Peucker on (t, v): keep the fewest keys that stay within tol of the samples."""
    n = len(values)
    if n <= 2:
        return list(range(n))
    keep = np.zeros(n, dtype=bool)
    keep[0] = keep[-1] = True
    stack = [(0, n - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        ta, tb, va, vb = times[a], times[b], values[a], values[b]
        seg = times[a + 1:b]
        interp = va + (vb - va) * (seg - ta) / (tb - ta)
        err = np.abs(values[a + 1:b] - interp)
        i = int(np.argmax(err))
        if err[i] > tol:
            m = a + 1 + i
            keep[m] = True
            stack += [(a, m), (m, b)]
    return list(np.nonzero(keep)[0])


def build_clip(channels, info, name, loop, fps, text, rot_tol=0.75, loc_tol=0.3):
    T = info['frames']
    times = np.arange(T) / fps
    tracks = {}
    for track, chans in channels.items():
        tr = {}
        for ch, vals in chans.items():
            vals = np.asarray(vals, dtype=float)
            tol = loc_tol if ch in ('x', 'y', 'z') else rot_tol
            if np.max(np.abs(vals)) < tol:
                continue  # stays at rest
            idx = reduce_keys(times, vals, tol)
            tr[ch] = [[round(float(times[i]), 3), round(float(vals[i]), 2)] for i in idx]
        if tr:
            tracks[track] = tr
    clip = {
        'format': 'cm-anim', 'version': 1, 'rig': 'Hero', 'name': name,
        'duration': round(info['duration'], 3), 'loop': bool(loop),
        'moveSpeed': round(info['moveSpeed'], 1), 'blendIn': 0.15, 'mask': None,
        'events': info['events'],
        'source': {'tool': 'NVIDIA ARDY', 'prompt': text, 'fps': fps, 'retargetScale': round(info['scale'], 3)},
        'tracks': tracks,
    }
    return clip


# ---------------------------------------------------------------- hero forward kinematics (checks and preview)

def hero_fk(clip_channels, hero, t):
    """World (BodyRoot) positions of the hero's part pivots at frame t, from per-frame channels."""
    o = hero['offset']
    order = ['Root', 'Torso', 'Head', 'ArmL', 'ForearmL', 'HandL', 'ArmR', 'ForearmR', 'HandR',
             'LegL', 'ShinL', 'FootL', 'LegR', 'ShinR', 'FootR']
    G, W = {}, {}
    for n in order:
        ch = clip_channels.get(n if n != 'Root' else '_root', {})

        def v(c):
            a = ch.get(c)
            return float(a[t]) if a is not None else 0.0
        local = rotator_to_matrix(v('pitch'), v('yaw'), v('roll'))
        par = hero['parent'][n]
        if par is None:
            G[n] = local
            W[n] = np.array([v('x'), v('y'), v('z')])
        else:
            G[n] = local @ G[par]
            W[n] = W[par] + o(n) @ G[par]
    return W, G


def render_preview(channels, hero, fps, path, frames=8):
    """Contact sheet of the hero's part pivots (side and front views) at evenly spaced frames."""
    from PIL import Image, ImageDraw
    T = len(next(iter(channels['Torso'].values())))
    picks = np.linspace(0, T - 1, frames).round().astype(int)
    cell, pad = 220, 10
    img = Image.new('RGB', (cell * frames, cell * 2 + 20), (250, 250, 247))
    d = ImageDraw.Draw(img)
    # Hip bar, spine (hips to neck), shoulder bar, limbs.
    bones = [('LegL', 'LegR'), ('Torso', 'Head'), ('ArmL', 'ArmR'), ('ArmL', 'ForearmL'), ('ForearmL', 'HandL'),
             ('ArmR', 'ForearmR'), ('ForearmR', 'HandR'), ('LegL', 'ShinL'), ('ShinL', 'FootL'),
             ('LegR', 'ShinR'), ('ShinR', 'FootR')]
    k = (cell - 2 * pad) / 260.0
    for i, t in enumerate(picks):
        W, G = hero_fk(channels, hero, int(t))
        head_top = W['Head'] + np.array([0.0, 0.0, 70.0]) @ G['Head']
        hand_tip = {s: W['Hand' + s] + np.array([0.0, 0.0, -22.0]) @ G['Hand' + s] for s in 'LR'}
        toe = {s: W['Foot' + s] + np.array([25.0, 0.0, 0.0]) @ G['Foot' + s] for s in 'LR'}
        segs = [(W[a], W[b], b) for a, b in bones] + [(W['Head'], head_top, 'Head')]
        segs += [(W['Hand' + s], hand_tip[s], 'Hand' + s) for s in 'LR'] + [(W['Foot' + s], toe[s], 'Foot' + s) for s in 'LR']
        for row, (ax, sign) in enumerate(((0, 1), (1, 1))):  # side view: x right; front view: y right
            ox, oy = i * cell + cell / 2, row * cell + cell - pad
            for a, bb, nm in segs:
                col = (200, 70, 60) if nm.endswith('L') else (60, 90, 200) if nm.endswith('R') else (40, 40, 40)
                d.line([(ox + sign * a[ax] * k, oy - a[2] * k), (ox + sign * bb[ax] * k, oy - bb[2] * k)], fill=col, width=3)
            d.line([(i * cell + pad, oy), ((i + 1) * cell - pad, oy)], fill=(180, 180, 180))
        d.text((i * cell + pad, cell * 2 + 4), f'{t / fps:.2f}s', fill=(60, 60, 60))
    d.text((4, 4), 'side', fill=(120, 120, 120))
    d.text((4, cell + 4), 'front (L red, R blue)', fill=(120, 120, 120))
    img.save(path)


# ---------------------------------------------------------------- main

def convert(npz, name, loop=False, in_place=None, hero_rig=HERO_RIG):
    ardy = load_ardy(npz)
    hero = load_hero(hero_rig)
    channels, info = retarget(ardy, hero, loop=loop, in_place=in_place)
    clip = build_clip(channels, info, name, loop, ardy['fps'], ardy['text'])
    return clip, channels, hero, ardy


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('npz', help='ARDY output (.npz from scripts/generate.py)')
    ap.add_argument('--name', help='clip name (default: the file name)')
    ap.add_argument('--loop', action='store_true', help='looping clip: made in place, travel becomes moveSpeed')
    ap.add_argument('--root-motion', action='store_true', help='keep the travel in _root even for a loop')
    ap.add_argument('--in-place', action='store_true', help='remove travel even for a once clip')
    ap.add_argument('--out', help='output file (default Content/Anim/Hero/<name>.cmanim.json)')
    ap.add_argument('--preview', help='also write a contact-sheet PNG of the retargeted hero')
    args = ap.parse_args(argv)

    name = args.name or os.path.splitext(os.path.basename(args.npz))[0]
    in_place = True if args.in_place else (False if args.root_motion else None)
    clip, channels, hero, ardy = convert(args.npz, name, loop=args.loop, in_place=in_place)
    out = args.out or os.path.join(OUT_DIR, name + '.cmanim.json')
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'w', encoding='utf-8') as f:
        json.dump(clip, f, indent=1)
    keys = sum(len(v) for tr in clip['tracks'].values() for v in tr.values())
    print(f'{out}: {clip["duration"]}s, {len(clip["tracks"])} tracks, {keys} keys, '
          f'{ardy["kind"]} skeleton, scale {clip["source"]["retargetScale"]} cm/cm, moveSpeed {clip["moveSpeed"]}')
    if args.preview:
        render_preview(channels, hero, ardy['fps'], args.preview)
        print(f'preview: {args.preview}')


if __name__ == '__main__':
    main()
