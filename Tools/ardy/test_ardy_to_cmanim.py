"""Checks for ardy_to_cmanim.py on synthetic ARDY motion (no GPU or ARDY install needed).

    python Tools/ardy/test_ardy_to_cmanim.py

Builds Core-skeleton poses with known answers (an arm forward, an arm out to the side, a bent knee,
a forward lean, a head nod, a quarter turn, a walk forward), writes them as ARDY-style .npz files in
both world handednesses, converts them, and checks the clip's angles against what the C++ player
expects (pitch + swings a limb forward, ArmL roll + raises it out, shin pitch - bends the knee).
"""
import math
import os
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ardy_to_cmanim as A  # noqa: E402

NAMES = A.SKELETONS['core']['names']
PARENT = {'Hips': None, 'Spine': 'Hips', 'Spine1': 'Spine', 'Spine2': 'Spine1', 'Spine3': 'Spine2', 'Neck': 'Spine3',
          'Head': 'Neck'}
for side in ('Left', 'Right'):
    PARENT.update({side + 'Shoulder': 'Spine3', side + 'Arm': side + 'Shoulder', side + 'ForeArm': side + 'Arm',
                   side + 'Hand': side + 'ForeArm', side + 'HandEnd': side + 'Hand', side + 'HandThumb1': side + 'Hand',
                   side + 'UpLeg': 'Hips', side + 'Leg': side + 'UpLeg', side + 'Foot': side + 'Leg',
                   side + 'ToeBase': side + 'Foot'})

# Rest offsets in hero axes (x forward, y right, z up), metres, arms hanging like the hero's.
hero = A.load_hero()
REST = {'Hips': np.array([0.0, 0.0, 0.95]), 'Spine': np.array([0.0, 0.0, 0.0]), 'Spine1': np.array([0.0, 0.0, 0.2]),
        'Spine2': np.array([0.0, 0.0, 0.1]), 'Spine3': np.array([0.0, 0.0, 0.12]), 'Neck': np.array([0.0, 0.0, 0.12]),
        'Head': np.array([0.0, 0.0, 0.1])}
for side, sy in (('Left', -1.0), ('Right', 1.0)):
    s = 'L' if side == 'Left' else 'R'
    arm = A.normalize(hero['offset']('Forearm' + s)) * 0.28
    fore = A.normalize(hero['offset']('Hand' + s)) * 0.26
    leg = A.normalize(hero['offset']('Shin' + s)) * 0.45
    shin = A.normalize(hero['offset']('Foot' + s)) * 0.43
    fd = A.normalize(fore)
    thumb = A.normalize(np.array([1.0, 0.0, 0.0]) - fd[0] * fd) * 0.04  # across the hand, forward
    REST.update({side + 'Shoulder': np.array([0.0, sy * 0.05, 0.0]), side + 'Arm': np.array([0.0, sy * 0.13, 0.0]),
                 side + 'ForeArm': arm, side + 'Hand': fore, side + 'HandEnd': A.normalize(fore) * 0.1,
                 side + 'HandThumb1': thumb,
                 side + 'UpLeg': np.array([0.0, sy * 0.1, -0.05]), side + 'Leg': leg, side + 'Foot': shin,
                 side + 'ToeBase': np.array([0.14, 0.0, -0.05])})


def pose(rot=None, root=(0.0, 0.0, 0.0), yaw=0.0):
    """Hero-axis positions and global row matrices for local rotators {joint: (p, y, r)}."""
    rot = rot or {}
    G, W = {}, {}
    for n in NAMES:
        local = A.rotator_to_matrix(*rot.get(n, (0.0, 0.0, 0.0)))
        par = PARENT[n]
        if par is None:
            G[n] = local @ A.rotator_to_matrix(0.0, yaw, 0.0)
            W[n] = REST[n] @ A.rotator_to_matrix(0.0, yaw, 0.0) + np.array(root)
        else:
            G[n] = local @ G[par]
            W[n] = W[par] + REST[n] @ G[par]
    return W, G


def write_npz(path, frames, s, fps=20.0):
    """Frames of (W, G) in hero axes -> ARDY axes (Y up, faces +Z, right = (-s, 0, 0))."""
    C = np.array([[0.0, 0.0, 1.0], [-s, 0.0, 0.0], [0.0, 1.0, 0.0]])  # hero = C @ ardy
    pos = np.array([[C.T @ W[n] for n in NAMES] for W, _ in frames])
    rots = np.array([[C.T @ G[n].T @ C for n in NAMES] for _, G in frames])  # column convention, ARDY axes
    contacts = np.zeros((len(frames), 4))
    np.savez(path, posed_joints=pos, global_rot_mats=rots, foot_contacts=contacts, fps=np.asarray(fps),
             text=np.asarray('synthetic'))


FAILS = []


def check(label, got, want, tol=3.0):
    ok = abs(got - want) <= tol
    print(f'  {"ok " if ok else "BAD"} {label}: {got:7.2f} (want {want:7.2f})')
    if not ok:
        FAILS.append(label)


def last(channels, track, ch):
    a = channels.get(track, {}).get(ch)
    return float(a[-1]) if a is not None else 0.0


LIMBS = {'ArmL': ('LeftArm', 'LeftForeArm'), 'ForearmL': ('LeftForeArm', 'LeftHand'),
         'ArmR': ('RightArm', 'RightForeArm'), 'ForearmR': ('RightForeArm', 'RightHand'),
         'LegL': ('LeftUpLeg', 'LeftLeg'), 'ShinL': ('LeftLeg', 'LeftFoot'),
         'LegR': ('RightUpLeg', 'RightLeg'), 'ShinR': ('RightLeg', 'RightFoot'),
         'Torso': ('Hips', 'Neck')}


def direction_errors(channels, W):
    """Degrees between each hero limb (by forward kinematics of the clip's last frame) and the source bone."""
    dirs = A.rest_dirs(hero)
    T = len(channels['Torso']['pitch'])
    _, G = A.hero_fk(channels, hero, T - 1)
    err = {}
    for part, (a, b) in LIMBS.items():
        got = A.normalize(A.normalize(dirs[part][0]) @ G[part])
        want = A.normalize(W[b] - W[a])
        err[part] = math.degrees(math.acos(max(-1.0, min(1.0, float(np.dot(got, want))))))
    return err


def run(case, rot=None, n=6, yaw_end=0.0, walk=0.0, s=1.0):
    frames = []
    for i in range(n):
        u = i / (n - 1)
        r = {k: tuple(c * u for c in v) for k, v in (rot or {}).items()}
        frames.append(pose(r, root=(walk * u, 0.0, 0.0), yaw=yaw_end * u))
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, case + '.npz')
        write_npz(p, frames, s)
        clip, channels, _, _ = A.convert(p, case)
    if yaw_end == 0.0:
        worst = max(direction_errors(channels, frames[-1][0]).items(), key=lambda kv: kv[1])
        check(f'{case}: worst limb direction error ({worst[0]})', worst[1], 0.0, 2.0)
    return clip, channels


def main():
    # Round trip of the rotator helpers.
    for p, y, r in ((10, 20, 30), (-50, 170, -80), (80, -30, 45)):
        q = A.matrix_to_rotator(A.rotator_to_matrix(p, y, r))
        assert np.allclose(q, (p, y, r), atol=1e-6), (p, y, r, q)

    for s in (1.0, -1.0):
        print(f'world handedness s = {s:+.0f}')
        clip, ch = run('rest', s=s)
        worst = max(abs(float(v[-1])) for t, c in ch.items() if t != '_root' for v in c.values())
        check('rest pose, largest angle', worst, 0.0, 3.0)

        _, ch = run('arm_fwd', {'LeftArm': (60, 0, 0)}, s=s)
        check('left arm forward: ArmL pitch', last(ch, 'ArmL', 'pitch'), 60)
        check('left arm forward: ArmR pitch', last(ch, 'ArmR', 'pitch'), 0)

        _, ch = run('arms_out', {'LeftArm': (0, 0, 60), 'RightArm': (0, 0, -60)}, s=s)
        check('arms out: ArmL roll', last(ch, 'ArmL', 'roll'), 60)
        check('arms out: ArmR roll', last(ch, 'ArmR', 'roll'), -60)

        _, ch = run('elbow', {'LeftForeArm': (70, 0, 0)}, s=s)
        check('elbow bend: ForearmL pitch (twist may differ, direction checked above)', last(ch, 'ForearmL', 'pitch'), 70, 8)

        _, ch = run('knee', {'LeftLeg': (-45, 0, 0)}, s=s)
        check('knee bend: ShinL pitch', last(ch, 'ShinL', 'pitch'), -45)
        check('knee bend: LegL pitch', last(ch, 'LegL', 'pitch'), 0, 4)

        _, ch = run('kick', {'RightUpLeg': (40, 0, 0)}, s=s)
        check('leg forward: LegR pitch', last(ch, 'LegR', 'pitch'), 40)

        _, ch = run('lean', {'Spine': (-20, 0, 0)}, s=s)
        check('forward lean: Torso pitch', last(ch, 'Torso', 'pitch'), -20)

        _, ch = run('nod', {'Head': (-30, 0, 0)}, s=s)
        check('head nod: Head pitch', last(ch, 'Head', 'pitch'), -30)
        _, ch = run('look', {'Neck': (0, 40, 0)}, s=s)
        check('look right: Head yaw', last(ch, 'Head', 'yaw'), 40)

        _, ch = run('turn', yaw_end=90.0, n=21, s=s)
        check('quarter turn right: _root yaw', last(ch, '_root', 'yaw'), 90, 6)

        clip, ch = run('walk', walk=1.0, n=21, s=s)
        want = 100.0 * clip['source']['retargetScale']
        check('walk 1 m forward: _root x (cm)', last(ch, '_root', 'x'), want, 2)
        check('walk 1 m forward: _root y (cm)', last(ch, '_root', 'y'), 0, 2)

    # SOMA 77 skeleton (aims the head from HeadEnd and the eyes).
    print('SOMA skeleton')
    soma = A.soma77_names()
    rename = {'Spine3': 'Chest', 'Neck': 'Neck1'}
    for side in ('Left', 'Right'):
        rename.update({side + 'UpLeg': side + 'Leg', side + 'Leg': side + 'Shin', side + 'HandEnd': side + 'HandMiddle1'})
    for case, rot, track, ch_, want in (('soma_nod', {'Head': (-30, 0, 0)}, 'Head', 'pitch', -30),
                                         ('soma_arm', {'LeftArm': (60, 0, 0)}, 'ArmL', 'pitch', 60),
                                         ('soma_knee', {'RightLeg': (-45, 0, 0)}, 'ShinR', 'pitch', -45)):
        frames = [pose({k: tuple(c * i / 5 for c in v) for k, v in rot.items()}) for i in range(6)]
        C = np.array([[0.0, 0.0, 1.0], [-1.0, 0.0, 0.0], [0.0, 1.0, 0.0]])
        pos = np.zeros((6, 77, 3))
        for f, (W, G) in enumerate(frames):
            Ws = {rename.get(n, n): W[n] for n in NAMES}
            Ws['HeadEnd'] = W['Head'] + np.array([0.0, 0.0, 0.15]) @ G['Head']
            Ws['LeftEye'] = W['Head'] + np.array([0.08, -0.03, 0.07]) @ G['Head']
            Ws['RightEye'] = W['Head'] + np.array([0.08, 0.03, 0.07]) @ G['Head']
            for j, n in enumerate(soma):
                pos[f, j] = C.T @ Ws.get(n, W['Hips'])
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, case + '.npz')
            np.savez(p, posed_joints=pos, foot_contacts=np.zeros((6, 6)), fps=np.asarray(30.0), text=np.asarray(case))
            clip, ch, _, ardy = A.convert(p, case)
        assert ardy['kind'] == 'soma'
        check(f'{case}: {track} {ch_}', last(ch, track, ch_), want)

    # A clip written to disk is valid cm-anim v1.
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'm.npz')
        write_npz(p, [pose({'LeftArm': (60 * i / 9, 0, 0)}) for i in range(10)], 1.0)
        clip, _, _, _ = A.convert(p, 'M')
        assert clip['format'] == 'cm-anim' and clip['version'] == 1 and clip['rig'] == 'Hero'
        for tr in clip['tracks'].values():
            for keys in tr.values():
                ts = [k[0] for k in keys]
                assert ts == sorted(ts) and all(len(k) == 2 for k in keys)

    print('\nALL PASSED' if not FAILS else f'\n{len(FAILS)} FAILED: {FAILS}')
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main())
