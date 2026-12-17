"""Writes the deer's starter cm-anim v1 clips to Content/Anim/Deer (rig "Deer").

    python Tools/deer/make_deer_clips.py [Clip ...]

Clips: Idle, Walk, Run, GrazeDown, Graze, GrazeUp, Alert, LieDown, Rest, GetUp. The rig is
described in Tools/deer/gen_deer.py and exported as Tools/deer/DeerRig.cmmodel.json.

Signs (degrees, relative to the rest pose): pitch + swings a leg forward, lifts the chest (Body),
the neck and the nose, and lays an ear or the tail back. Shin pitch - folds the hoof back and up.
Roll + tips the top of a part toward -Y (the deer's left), so LegFL roll + splays the left leg
out. x/y/z are cm on the 100 % rig.

The poses were checked with Tools/deer/render_deer.py: hooves stay on the ground (within 2 cm)
and the nose reaches the grass when grazing. LieDown, Rest and GetUp key _root z from the rig
itself (grounded()), so the lowest voxel always rests on the ground.
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Content', 'Anim', 'Deer')

LEGS = ('LegFL', 'LegFR', 'LegBL', 'LegBR')

# Grazing: the neck swings down past horizontal, the head turns so the nose points at the grass
# (antlers forward, clear of the ground), the chest dips a little and the front legs splay out
# so the muzzle reaches the ground.
GRAZE = {
    '_root': {'z': -4.0},
    'Body': {'pitch': -10.0},
    'Neck': {'pitch': -130.0},
    'Head': {'pitch': 40.0},
    'LegFL': {'pitch': 10.0, 'roll': 32.0}, 'LegFR': {'pitch': 10.0, 'roll': -32.0},
    'LegBL': {'pitch': 10.0}, 'LegBR': {'pitch': 10.0},
    'EarL': {'pitch': 14.0}, 'EarR': {'pitch': 14.0},
    'Tail': {'pitch': 10.0},
}
# On alert: head high, ears pricked forward, the white tail flag up.
ALERT = {
    'Neck': {'pitch': 10.0},
    'Head': {'pitch': -6.0, 'yaw': 0.0},
    'EarL': {'pitch': -18.0, 'roll': -10.0}, 'EarR': {'pitch': -18.0, 'roll': 10.0},
    'Tail': {'pitch': 70.0},
    'Body': {'pitch': 3.0},
}
# Lying down: legs folded under the barrel, neck up, head relaxed.
LIE = {
    '_root': {'z': -42.0},
    'Body': {'pitch': 0.0},
    'LegFL': {'pitch': 82.0, 'roll': 6.0}, 'LegFR': {'pitch': 82.0, 'roll': -6.0},
    'ShinFL': {'pitch': -165.0}, 'ShinFR': {'pitch': -165.0},
    'LegBL': {'pitch': 88.0, 'roll': -14.0}, 'LegBR': {'pitch': 88.0, 'roll': 14.0},
    'ShinBL': {'pitch': -160.0}, 'ShinBR': {'pitch': -160.0},
    'Neck': {'pitch': -12.0},
    'Head': {'pitch': -4.0, 'yaw': 10.0},
    'EarL': {'pitch': 22.0, 'roll': 8.0}, 'EarR': {'pitch': 22.0, 'roll': -8.0},
    'Tail': {'pitch': 4.0},
}


def clip(name, dur, tracks, loop_=True, move_speed=0, blend_in=0.2, mask=None, events=None):
    return {
        'format': 'cm-anim', 'version': 1, 'rig': 'Deer', 'name': name, 'duration': dur, 'loop': loop_,
        'moveSpeed': move_speed, 'blendIn': blend_in, 'mask': mask, 'events': events or [], 'tracks': tracks,
    }


def rest_value(c):
    return 1.0 if c in ('sx', 'sy', 'sz', 'show') else 0.0


def hold(pose, dur):
    return {b: {c: [[0, v], [dur, v]] for c, v in ch.items()} for b, ch in pose.items()}


def blend_pose(a, b, dur, ease='smooth', t0=0.0):
    """Keys from pose a (held until t0) to pose b (at dur); the ease names the moving segment."""
    out = {}
    for bone in set(a) | set(b):
        for c in set(a.get(bone, {})) | set(b.get(bone, {})):
            va = a.get(bone, {}).get(c, rest_value(c))
            vb = b.get(bone, {}).get(c, rest_value(c))
            keys = [[0, va, 'linear']] if t0 > 0 else []
            keys.append([t0, va, ease])
            keys.append([dur, vb])
            out.setdefault(bone, {})[c] = keys
    return out


def cyc(dur, pts):
    """A looping channel from (fraction, value) points; the last key repeats the first."""
    keys = [[round(f * dur, 4), v] for f, v in pts]
    if keys[-1][0] < dur - 1e-6:
        keys.append([dur, keys[0][1]])
    return keys


def shift(dur, pts, phase):
    """cyc() with the cycle started later by phase (0..1): for the other legs of a gait."""
    pts = sorted(((f + phase) % 1.0, v) for f, v in pts)
    if pts[0][0] > 1e-6:
        # Value at 0 by linear wrap between the last and first point.
        (f1, v1), (f0, v0) = pts[-1], pts[0]
        span = (1 - f1) + f0
        pts = [(0.0, round(v1 + (v0 - v1) * (1 - f1) / span, 3))] + pts
    return cyc(dur, pts)


def idle():
    d = 4.0
    t = {
        'Body': {'sz': cyc(d, [(0, 1.0), (0.5, 1.02)]), 'sy': cyc(d, [(0, 1.0), (0.5, 1.012)])},
        'Neck': {'pitch': cyc(d, [(0, 0), (0.5, 1.5)]),
                 'yaw': cyc(d, [(0, 0), (0.35, 0), (0.45, 14), (0.7, 14), (0.8, 0)])},
        'Head': {'pitch': cyc(d, [(0, 0), (0.5, -2)]),
                 'roll': cyc(d, [(0, 0), (0.4, 0), (0.48, -6), (0.7, -6), (0.78, 0)])},
        'EarL': {'roll': cyc(d, [(0, 0), (0.2, 0), (0.22, 22), (0.25, 0), (0.27, 16), (0.3, 0)])},
        'EarR': {'pitch': cyc(d, [(0, 0), (0.6, 0), (0.64, -14), (0.85, -14), (0.9, 0)])},
        'Tail': {'pitch': cyc(d, [(0, 6), (0.12, 6), (0.14, 34), (0.17, 8), (0.19, 26), (0.23, 6)])},
        'Eyes': {'sz': cyc(d, [(0, 1.0), (0.55, 1.0), (0.565, 0.1), (0.585, 1.0)])},
    }
    return clip('Idle', d, t, blend_in=0.3)


def walk():
    # A four-beat walk: left hind, left fore, right hind, right fore, a quarter cycle apart.
    d = 1.1
    sw = 22.0
    # A leg's cycle from the moment its hoof lands in front: stance (0 to 0.62), then swing.
    leg = [(0, sw), (0.62, -sw), (0.82, 0), (1.0, sw)]
    shin_f = [(0, 0), (0.6, 0), (0.75, -55), (0.92, -8)]
    shin_b = [(0, 0), (0.6, -6), (0.74, -48), (0.9, -6)]
    phase = {'LegBL': 0.0, 'LegFL': 0.25, 'LegBR': 0.5, 'LegFR': 0.75}
    t = {}
    for bone, ph in phase.items():
        t[bone] = {'pitch': shift(d, leg[:-1], ph)}
        sh = 'Shin' + bone[3:]
        t[sh] = {'pitch': shift(d, shin_f if bone[3] == 'F' else shin_b, ph)}
    t['_root'] = {'z': cyc(d, [(0, 0), (0.125, 0.8), (0.25, 0), (0.375, 0.8), (0.5, 0), (0.625, 0.8), (0.75, 0),
                               (0.875, 0.8)])}
    t['Body'] = {'roll': cyc(d, [(0, -1.5), (0.5, 1.5)]), 'pitch': cyc(d, [(0, 0.5), (0.25, -0.5), (0.5, 0.5),
                                                                          (0.75, -0.5)])}
    t['Neck'] = {'pitch': cyc(d, [(0, 2), (0.25, -2), (0.5, 2), (0.75, -2)])}
    t['Head'] = {'pitch': cyc(d, [(0, -2), (0.25, 2), (0.5, -2), (0.75, 2)])}
    t['Tail'] = {'pitch': cyc(d, [(0, 8), (0.5, 12)])}
    events = [{'t': round(f * d, 3), 'name': n} for f, n in
              ((0.0, 'HoofBL'), (0.25, 'HoofFL'), (0.5, 'HoofBR'), (0.75, 'HoofFR'))]
    return clip('Walk', d, t, move_speed=110, blend_in=0.25, events=events)


def run():
    # A bounding gallop: hind legs push off together, the body stretches, the forelegs reach.
    d = 0.56
    front = [(0, 40), (0.4, -38), (0.6, -20), (0.8, 30)]
    back = [(0, -36), (0.25, -20), (0.55, 42), (0.8, 10)]
    shin_f = [(0, -10), (0.35, 0), (0.55, -95), (0.75, -60)]
    shin_b = [(0, -10), (0.2, -60), (0.45, -80), (0.65, -20)]
    t = {
        'LegFL': {'pitch': cyc(d, front)}, 'LegFR': {'pitch': shift(d, front, 0.06)},
        'LegBL': {'pitch': cyc(d, back)}, 'LegBR': {'pitch': shift(d, back, 0.06)},
        'ShinFL': {'pitch': cyc(d, shin_f)}, 'ShinFR': {'pitch': shift(d, shin_f, 0.06)},
        'ShinBL': {'pitch': cyc(d, shin_b)}, 'ShinBR': {'pitch': shift(d, shin_b, 0.06)},
        '_root': {'z': cyc(d, [(0, 2), (0.3, 14), (0.6, 2), (0.8, 0)])},
        'Body': {'pitch': cyc(d, [(0, 7), (0.5, -8)])},
        'Neck': {'pitch': cyc(d, [(0, -22), (0.5, -14)])},
        'Head': {'pitch': cyc(d, [(0, 10), (0.5, 4)])},
        'EarL': {'pitch': cyc(d, [(0, 34), (0.5, 28)])}, 'EarR': {'pitch': cyc(d, [(0, 34), (0.5, 28)])},
        'Tail': {'pitch': cyc(d, [(0, 70), (0.5, 78)])},
    }
    events = [{'t': round(0.0, 3), 'name': 'HoofFront'}, {'t': round(0.6 * d, 3), 'name': 'HoofBack'}]
    return clip('Run', d, t, move_speed=420, blend_in=0.15, events=events)


def graze_down():
    d = 1.2
    t = blend_pose({}, GRAZE, d, ease='smooth', t0=0.1)
    # The neck leads and the head follows a moment later.
    t['Head']['pitch'] = [[0, 0, 'linear'], [0.35, -6, 'smooth'], [d, GRAZE['Head']['pitch']]]
    return clip('GrazeDown', d, t, loop_=False, blend_in=0.2)


def graze():
    d = 2.6
    t = hold(GRAZE, d)
    # Chewing and small tugs at the grass; a tail flick and an ear turning to listen.
    t['Jaw'] = {'pitch': cyc(d, [(0, 0), (0.08, -9), (0.16, 0), (0.24, -9), (0.32, 0), (0.4, -9), (0.48, 0)])}
    t['Head']['pitch'] = cyc(d, [(0, 40), (0.6, 40), (0.66, 33), (0.72, 41), (0.8, 40)])
    t['Neck']['pitch'] = cyc(d, [(0, -130), (0.6, -130), (0.66, -126), (0.74, -130)])
    t['Neck']['yaw'] = cyc(d, [(0, 0), (0.85, 0), (0.92, 6), (1.0, 0)])
    t['Tail']['pitch'] = cyc(d, [(0, 10), (0.3, 10), (0.33, 36), (0.37, 10)])
    t['EarR']['pitch'] = cyc(d, [(0, 14), (0.5, 14), (0.55, -10), (0.8, -10), (0.86, 14)])
    events = [{'t': round(f * d, 3), 'name': 'Chew'} for f in (0.08, 0.24, 0.4)] + [{'t': round(0.66 * d, 3), 'name': 'Tug'}]
    return clip('Graze', d, t, blend_in=0.2, events=events)


def graze_up():
    d = 0.8
    t = blend_pose(GRAZE, {}, d, ease='out')
    return clip('GrazeUp', d, t, loop_=False, blend_in=0.1)


def alert():
    d = 1.6
    t = blend_pose({}, ALERT, 0.25, ease='out')
    for bone, ch in t.items():
        for c, ks in ch.items():
            ks.append([d, ks[-1][1]])
    # The head snaps up, looks about, then a sharp stomp with the right fore.
    t['Neck']['yaw'] = [[0, 0, 'smooth'], [0.5, 0, 'smooth'], [0.75, -16, 'smooth'], [1.05, 10, 'smooth'], [1.3, 0]]
    t['LegFR'] = {'pitch': [[0, 0], [0.9, 0, 'out'], [1.12, 24, 'in'], [1.24, 0], [d, 0]]}
    t['ShinFR'] = {'pitch': [[0, 0], [0.9, 0, 'out'], [1.12, -50, 'in'], [1.24, 0], [d, 0]]}
    t['_root'] = {'z': [[0, 0], [1.24, 0], [1.28, -1.2], [1.36, 0], [d, 0]]}
    return clip('Alert', d, t, loop_=False, blend_in=0.08, events=[{'t': 1.24, 'name': 'Stomp'}])


def lie_down():
    d = 1.6
    t = blend_pose({}, LIE, d, ease='smooth', t0=0.0)
    # Front knees fold first and the chest drops, then the hind end settles.
    t['ShinFL']['pitch'] = [[0, 0, 'smooth'], [0.6, -120, 'smooth'], [d, LIE['ShinFL']['pitch']]]
    t['ShinFR']['pitch'] = [[0, 0, 'smooth'], [0.6, -120, 'smooth'], [d, LIE['ShinFR']['pitch']]]
    t['Body']['pitch'] = [[0, 0, 'smooth'], [0.7, -14, 'smooth'], [d, 0]]
    t['_root']['z'] = [[0, 0, 'smooth'], [0.7, -20, 'smooth'], [d, LIE['_root']['z']]]
    return grounded(clip('LieDown', d, t, loop_=False, blend_in=0.2))


def rest():
    d = 4.4
    t = hold(LIE, d)
    t['Body']['sz'] = cyc(d, [(0, 1.0), (0.45, 1.035)])
    t['Body']['sy'] = cyc(d, [(0, 1.0), (0.45, 1.02)])
    t['Neck']['pitch'] = cyc(d, [(0, -12), (0.45, -10.5)])
    t['Eyes'] = {'sz': cyc(d, [(0, 1.0), (0.3, 1.0), (0.32, 0.1), (0.35, 1.0)])}
    t['EarL']['roll'] = cyc(d, [(0, 8), (0.7, 8), (0.72, 26), (0.75, 8)])
    return grounded(clip('Rest', d, t, blend_in=0.4), step=d / 4)


def get_up():
    d = 1.2
    t = blend_pose(LIE, {}, d, ease='smooth')
    # Hind end up first (as deer do), then the front.
    for b in ('LegBL', 'LegBR', 'ShinBL', 'ShinBR'):
        for c, ks in t[b].items():
            ks[:] = [[0, ks[0][1], 'smooth'], [0.6, 0]] + [[d, 0]]
    t['Body']['pitch'] = [[0, 0, 'smooth'], [0.55, -18, 'smooth'], [d, 0]]
    t['_root']['z'] = [[0, LIE['_root']['z'], 'smooth'], [0.6, -22, 'smooth'], [d, 0]]
    return grounded(clip('GetUp', d, t, loop_=False, blend_in=0.15))


def grounded(c, step=0.1):
    """Re-keys _root z so the lowest voxel of the deer touches the ground at every sample: the
    hooves while standing, the folded legs and belly while lying. Used for the lie-down moves."""
    import render_deer
    d = c['duration']
    c['tracks'].pop('_root', None)
    n = max(2, int(round(d / step)))
    keys = []
    for i in range(n + 1):
        t = d * i / n
        low = min(w[:, 2].min() for w, *_ in render_deer.world_voxels(render_deer.pose_at(c, t)))
        keys.append([round(t, 4), round(-float(low), 2)])
    c['tracks']['_root'] = {'z': keys}
    return c


ALL = (idle, walk, run, graze_down, graze, graze_up, alert, lie_down, rest, get_up)


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    for f in ALL:
        c = f()
        if only and c['name'] not in only:
            continue
        p = os.path.join(OUT, c['name'] + '.cmanim.json')
        with open(p, 'w', encoding='utf-8', newline='\n') as fh:
            json.dump(c, fh, indent=1)
        print('wrote', os.path.normpath(p))


if __name__ == '__main__':
    main()
