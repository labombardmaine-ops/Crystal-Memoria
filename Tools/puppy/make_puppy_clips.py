"""Writes the puppy's starter cm-anim v1 clips to Content/Anim/Puppy (rig "Puppy").

    python Tools/puppy/make_puppy_clips.py [Clip ...]

Clips: Idle, Sit, Walk, Run, Scratch, LieDown, Sleep, GetUp, Bark. The rig is described in
Tools/puppy/gen_puppy.py and exported as Tools/puppy/PuppyRig.cmmodel.json.

Signs (degrees, relative to the rest pose): pitch + swings a leg forward, lifts the body's front
(about the hip) and the head's nose, and lays an ear or the tail back. Roll + tips the top of a
part toward -Y (the puppy's left). x/y/z are cm on the 100 % rig (the game scales by 0.85).
The game adds a tail wag, springy ears and a head turn toward the hero on top of these.
"""
import json
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Content', 'Anim', 'Puppy')

LEGS = ('LegFL', 'LegFR', 'LegBL', 'LegBR')

# The sitting pose, worked out from the rig: the body tips up 24 degrees about the hip and drops
# 11 cm so the rump rests on the ground, the front legs stand straight and the hind legs fold.
SIT = {
    '_root': {'z': -11.0},
    'Body': {'pitch': 24.0},
    'LegFL': {'pitch': -24.0}, 'LegFR': {'pitch': -24.0},
    'LegBL': {'pitch': 58.0, 'roll': -6.0}, 'LegBR': {'pitch': 58.0, 'roll': 6.0},
    'Head': {'pitch': -16.0},
    'Tail': {'pitch': 62.0},
}
# Lying down: the belly on the ground, front paws stretched out ahead, hind legs tucked and
# splayed, the chin resting low, ears relaxed back, the tail flat behind.
LIE = {
    '_root': {'z': -15.0},
    'Body': {'pitch': 0.0},
    'LegFL': {'pitch': 82.0, 'roll': 4.0}, 'LegFR': {'pitch': 82.0, 'roll': -4.0},
    'LegBL': {'pitch': 72.0, 'roll': -28.0}, 'LegBR': {'pitch': 72.0, 'roll': 28.0},
    'Head': {'pitch': -10.0, 'z': -6.0, 'yaw': 8.0},
    'EarL': {'pitch': 28.0, 'roll': 10.0}, 'EarR': {'pitch': 28.0, 'roll': -10.0},
    'Tail': {'pitch': 92.0},
}


def clip(name, dur, tracks, loop_=True, move_speed=0, blend_in=0.2, mask=None, events=None):
    return {
        'format': 'cm-anim', 'version': 1, 'rig': 'Puppy', 'name': name, 'duration': dur, 'loop': loop_,
        'moveSpeed': move_speed, 'blendIn': blend_in, 'mask': mask, 'events': events or [], 'tracks': tracks,
    }


def hold(pose, dur):
    """A pose held for the whole clip (two keys per channel)."""
    return {b: {c: [[0, v], [dur, v]] for c, v in ch.items()} for b, ch in pose.items()}


def merge(*dicts):
    out = {}
    for d in dicts:
        for b, ch in d.items():
            out.setdefault(b, {}).update(ch)
    return out


def blend_pose(a, b, dur, ease='smooth', t0=0.0):
    """Keys from pose a (at t0) to pose b (at dur) for every channel either pose uses."""
    out = {}
    for bone in set(a) | set(b):
        for c in set(a.get(bone, {})) | set(b.get(bone, {})):
            va = a.get(bone, {}).get(c, 1.0 if c.startswith('s') and len(c) == 2 else 0.0)
            vb = b.get(bone, {}).get(c, 1.0 if c.startswith('s') and len(c) == 2 else 0.0)
            keys = [[0, va]]
            if t0 > 0:
                keys.append([t0, va])
            keys.append([dur, vb, ease])
            out.setdefault(bone, {})[c] = keys
    return out


def cyc(dur, pts):
    """A looping channel from (fraction, value) points; the last key repeats the first."""
    keys = [[round(f * dur, 4), v] for f, v in pts]
    if keys[-1][0] < dur - 1e-6:
        keys.append([dur, keys[0][1]])
    return keys


def idle():
    d = 2.2
    t = {
        '_root': {'z': cyc(d, [(0, 0), (0.5, -0.4)])},
        'Body': {'sz': cyc(d, [(0, 1.0), (0.5, 1.025)]), 'sy': cyc(d, [(0, 1.0), (0.5, 1.015)])},
        'Head': {'pitch': cyc(d, [(0, 0), (0.5, 2.5)]), 'roll': cyc(d, [(0, 0), (0.3, 0), (0.45, -5), (0.75, -5), (0.9, 0)])},
        'Tail': {'pitch': cyc(d, [(0, 14), (0.5, 14)])},
    }
    return clip('Idle', d, t, blend_in=0.25)


def sit():
    d = 2.6
    t = hold(SIT, d)
    t['Body']['sz'] = cyc(d, [(0, 1.0), (0.5, 1.03)])
    t['Head']['pitch'] = cyc(d, [(0, -16), (0.5, -13)])
    t['Head']['roll'] = cyc(d, [(0, 0), (0.55, 0), (0.65, 6), (0.9, 6), (0.97, 0)])
    return clip('Sit', d, t, blend_in=0.35)


def walk():
    d = 0.36
    sw = 34.0
    a = [(0, sw), (0.5, -sw)]
    b = [(0, -sw), (0.5, sw)]
    t = {
        # Diagonal pairs: front left with back right, front right with back left.
        'LegFL': {'pitch': cyc(d, a)}, 'LegBR': {'pitch': cyc(d, a)},
        'LegFR': {'pitch': cyc(d, b)}, 'LegBL': {'pitch': cyc(d, b)},
        '_root': {'z': cyc(d, [(0, 0), (0.25, 1.2), (0.5, 0), (0.75, 1.2)])},
        'Body': {'roll': cyc(d, [(0, -2), (0.5, 2)]), 'pitch': cyc(d, [(0, 0), (0.25, -1), (0.5, 0), (0.75, -1)])},
        'Head': {'pitch': cyc(d, [(0, 2), (0.25, 0), (0.5, 2), (0.75, 0)]), 'roll': cyc(d, [(0, 2), (0.5, -2)])},
        'EarL': {'pitch': cyc(d, [(0, 6), (0.25, 10), (0.5, 6), (0.75, 10)])},
        'EarR': {'pitch': cyc(d, [(0, 6), (0.25, 10), (0.5, 6), (0.75, 10)])},
        'Tail': {'pitch': cyc(d, [(0, 20), (0.5, 20)])},
    }
    return clip('Walk', d, t, move_speed=130, blend_in=0.2)


def run():
    d = 0.32
    front = [(0, 46), (0.45, -34)]
    back = [(0, -30), (0.5, 44)]
    t = {
        # A bounding gallop: the front pair reaches as the back pair pushes off.
        'LegFL': {'pitch': cyc(d, front)}, 'LegFR': {'pitch': cyc(d, [(0.06, 46), (0.51, -34), (1.06, 46)])},
        'LegBL': {'pitch': cyc(d, back)}, 'LegBR': {'pitch': cyc(d, [(0.06, -30), (0.56, 44), (1.06, -30)])},
        '_root': {'z': cyc(d, [(0, 0.5), (0.3, 4.5), (0.6, 0.5), (0.8, 0)])},
        'Body': {'pitch': cyc(d, [(0, 6), (0.5, -7)])},
        'Head': {'pitch': cyc(d, [(0, -6), (0.5, 5)])},
        'EarL': {'pitch': cyc(d, [(0, 30), (0.5, 22)]), 'roll': cyc(d, [(0, 8), (0.5, 8)])},
        'EarR': {'pitch': cyc(d, [(0, 30), (0.5, 22)]), 'roll': cyc(d, [(0, -8), (0.5, -8)])},
        'Tail': {'pitch': cyc(d, [(0, 34), (0.5, 40)])},
    }
    # The shifted right legs need their own twin keys at 0 and the end.
    for bone in ('LegFR', 'LegBR'):
        ks = t[bone]['pitch']
        ks = [[round(k[0] % d, 4), k[1]] for k in ks if k[0] < d + 1e-6]
        ks.sort()
        t[bone]['pitch'] = fix_loop(ks, d)
    return clip('Run', d, t, move_speed=300, blend_in=0.15)


def fix_loop(ks, d):
    """Rewraps shifted keys into [0, d] with matching keys at both ends (linear across the seam)."""
    ks = [k for i, k in enumerate(ks) if i == 0 or abs(k[0] - ks[i - 1][0]) > 1e-6]
    if ks[0][0] > 1e-6:
        (t1, v1), (t0, v0) = ks[-1], ks[0]
        span = (d - t1) + t0
        v = v1 + (v0 - v1) * ((d - t1) / span)
        ks = [[0.0, round(v, 3)]] + ks
    if ks[-1][0] < d - 1e-6:
        ks.append([d, ks[0][1]])
    else:
        ks[-1][1] = ks[0][1]
    return ks


def scratch():
    d = 0.36
    t = hold(SIT, d)
    # The right hind paw comes up by the ear and scratches fast; the head leans into it.
    t['LegBR'] = {'pitch': cyc(d, [(0, 96), (0.25, 122), (0.5, 96), (0.75, 122)]),
                  'roll': cyc(d, [(0, 30), (0.5, 30)]),
                  'z': cyc(d, [(0, 4), (0.5, 4)])}
    t['Body']['roll'] = cyc(d, [(0, -7), (0.5, -7)])
    t['Head'] = {'pitch': cyc(d, [(0, -10), (0.5, -10)]), 'roll': cyc(d, [(0, -20), (0.25, -23), (0.5, -20), (0.75, -23)]),
                 'yaw': cyc(d, [(0, 16), (0.5, 16)])}
    t['EarR'] = {'pitch': cyc(d, [(0, 10), (0.25, 34), (0.5, 10), (0.75, 34)])}
    t['EarL'] = {'roll': cyc(d, [(0, 8), (0.5, 8)])}
    t['Eyes'] = {'sz': cyc(d, [(0, 0.45), (0.5, 0.45)])}
    return clip('Scratch', d, t, blend_in=0.3)


def lie_down():
    d = 1.0
    t = blend_pose(SIT, LIE, d)
    # The front paws walk forward first, then the hips settle.
    t['LegFL']['pitch'] = [[0, -24], [0.45, 60, 'out'], [d, 82, 'smooth']]
    t['LegFR']['pitch'] = [[0, -24], [0.55, 60, 'out'], [d, 82, 'smooth']]
    t['_root']['z'] = [[0, -11], [0.5, -9], [d, -15, 'smooth']]
    return clip('LieDown', d, t, loop_=False, blend_in=0.3)


def sleep():
    d = 3.4
    t = hold(LIE, d)
    # Slow breathing: the body swells and settles; the eyes stay shut.
    t['Body']['sz'] = cyc(d, [(0, 1.0), (0.42, 1.06), (0.6, 1.05)])
    t['Body']['sy'] = cyc(d, [(0, 1.0), (0.42, 1.035), (0.6, 1.03)])
    t['_root']['z'] = cyc(d, [(0, -15), (0.42, -14.6), (0.6, -14.7)])
    t['Head']['pitch'] = cyc(d, [(0, -10), (0.42, -8.5), (0.6, -8.8)])
    t['Eyes'] = {'sz': [[0, 0.15], [d, 0.15]]}
    t['Tail']['roll'] = cyc(d, [(0, 0), (0.7, 0), (0.75, 10), (0.8, 0)])
    return clip('Sleep', d, t, blend_in=0.6)


def get_up():
    d = 0.75
    t = blend_pose(merge(LIE, {'Eyes': {'sz': 0.15}}), {'Eyes': {'sz': 1.0}}, d)
    t['Eyes']['sz'] = [[0, 0.15], [0.12, 1.0, 'out'], [d, 1.0]]
    # A big stretch on the way up: the front reaches out low first.
    t['LegFL']['pitch'] = [[0, 82], [0.3, 70], [d, 0, 'smooth']]
    t['LegFR']['pitch'] = [[0, 82], [0.3, 70], [d, 0, 'smooth']]
    t['Body']['pitch'] = [[0, 0], [0.3, -10, 'smooth'], [d, 0, 'smooth']]
    t['_root']['z'] = [[0, -15], [0.3, -10, 'smooth'], [d, 0, 'smooth']]
    t['Tail']['pitch'] = [[0, 92], [0.4, 30, 'out'], [d, 14, 'smooth']]
    return clip('GetUp', d, t, loop_=False, blend_in=0.15)


def bark():
    d = 0.42
    t = {
        'Head': {'pitch': [[0, 0], [0.07, 16, 'out'], [0.18, 4], [0.26, 10], [d, 0, 'smooth']]},
        'EarL': {'pitch': [[0, 0], [0.07, -12, 'out'], [d, 0, 'smooth']]},
        'EarR': {'pitch': [[0, 0], [0.07, -12, 'out'], [d, 0, 'smooth']]},
    }
    return clip('Bark', d, t, loop_=False, blend_in=0.05, mask=['Head', 'EarL', 'EarR'])


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    for c in (idle(), sit(), walk(), run(), scratch(), lie_down(), sleep(), get_up(), bark()):
        if only and c['name'] not in only:
            continue
        p = os.path.join(OUT, c['name'] + '.cmanim.json')
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(c, f, indent=1)
        print('wrote', os.path.normpath(p))


if __name__ == '__main__':
    main()
