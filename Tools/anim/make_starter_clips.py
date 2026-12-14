"""Writes the hero's starter cm-anim v1 clips (Idle, Walk, Run, ChargeUp, ChargeHold) to Content/Anim/Hero.

Angles are degrees relative to the rest pose (pitch + swings a leg or arm forward; a shin's
negative pitch bends the knee; a foot's positive pitch lifts the toes; the torso's negative pitch
leans forward; positive yaw turns the right shoulder back). x/y/z are cm on the 100% rig.
These are starting points to iterate on with the Animation Studio and CMAnimPreview.
"""
import json
import os
import sys

OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'Content', 'Anim', 'Hero')


def shift(keys, dt, dur):
    """The same channel offset by dt (for the other leg), as a loop: rewrapped and twinned."""
    pts = sorted(((t + dt) % dur, v) for t, v in keys if t < dur - 1e-6)
    first = min(pts, key=lambda p: p[0])
    # Make sure the loop has twin keys at 0 and dur.
    if pts[0][0] > 1e-6:
        # Interpolate linearly between the last and the first point across the seam.
        (t1, v1), (t0, v0) = pts[-1], pts[0]
        span = (dur - t1) + t0
        v = v1 + (v0 - v1) * ((dur - t1) / span) if span > 0 else v0
        pts = [(0.0, v)] + pts
    pts.append((dur, pts[0][1]))
    return [[round(t, 4), round(v, 3)] for t, v in pts]


def loop(keys, dur):
    keys = [list(k) for k in keys]
    if keys[-1][0] < dur - 1e-6:
        keys.append([dur, keys[0][1]])
    return keys


def clip(name, dur, tracks, loop_=True, move_speed=0, blend_in=0.15, mask=None, events=None):
    return {
        'format': 'cm-anim', 'version': 1, 'rig': 'Hero', 'name': name, 'duration': dur, 'loop': loop_,
        'moveSpeed': move_speed, 'blendIn': blend_in, 'mask': mask, 'events': events or [], 'tracks': tracks,
    }


def legs(dur, leg, shin, foot):
    """Left-leg channels as given; the right leg is the same half a cycle later."""
    t = {}
    t['LegL'] = {'pitch': loop(leg, dur)}
    t['ShinL'] = {'pitch': loop(shin, dur)}
    t['FootL'] = {'pitch': loop(foot, dur)}
    t['LegR'] = {'pitch': shift(leg, dur / 2, dur)}
    t['ShinR'] = {'pitch': shift(shin, dur / 2, dur)}
    t['FootR'] = {'pitch': shift(foot, dur / 2, dur)}
    return t


def walk():
    d = 1.0
    t = legs(d,
             # stance from heel strike (forward) back to toe-off, then the swing forward
             leg=[[0, 24], [0.5, -20], [0.75, 6], [1.0, 24]],
             shin=[[0, -3], [0.12, -16], [0.28, -6], [0.45, -12], [0.56, -38], [0.7, -60], [0.86, -22], [1.0, -3]],
             foot=[[0, 14], [0.12, 0], [0.4, -4], [0.55, -22], [0.68, 6], [0.9, 14], [1.0, 14]])
    t['_root'] = {'z': [[0, -1], [0.12, -4], [0.37, 2], [0.5, -1], [0.62, -4], [0.87, 2], [1.0, -1]]}
    t['Torso'] = {'pitch': [[0, -4], [0.12, -5], [0.37, -3], [0.5, -4], [0.62, -5], [0.87, -3], [1.0, -4]],
                  'yaw': [[0, -5], [0.5, 5], [1.0, -5]],
                  'roll': [[0, 0], [0.25, -2], [0.5, 0], [0.75, 2], [1.0, 0]]}
    t['Head'] = {'pitch': [[0, 3], [0.12, 4], [0.37, 2], [0.5, 3], [0.62, 4], [0.87, 2], [1.0, 3]],
                 'yaw': [[0, 4], [0.5, -4], [1.0, 4]]}
    # Arms swing against the legs: the right arm comes forward with the left leg.
    t['ArmR'] = {'pitch': [[0, 22], [0.5, -16], [1.0, 22]], 'roll': [[0, 6], [1.0, 6]]}
    t['ArmL'] = {'pitch': [[0, -16], [0.5, 22], [1.0, -16]], 'roll': [[0, -6], [1.0, -6]]}
    t['ForearmR'] = {'pitch': [[0, 32], [0.5, 12], [1.0, 32]]}
    t['ForearmL'] = {'pitch': [[0, 12], [0.5, 32], [1.0, 12]]}
    t['Hem'] = {'pitch': [[0, 2], [0.5, -2], [1.0, 2]]}
    ev = [{'t': 0.0, 'name': 'FootL'}, {'t': 0.5, 'name': 'FootR'}]
    return clip('Walk', d, t, move_speed=180, blend_in=0.2, events=ev)


def run():
    d = 0.62
    h = d / 2
    t = legs(d,
             leg=[[0, 38], [0.3, -34], [0.46, 12], [0.62, 38]],
             shin=[[0, -14], [0.08, -30], [0.24, -14], [0.34, -55], [0.45, -105], [0.55, -50], [0.62, -14]],
             foot=[[0, 10], [0.08, 0], [0.27, -26], [0.4, 6], [0.54, 16], [0.62, 10]])
    t['_root'] = {'z': [[0, -2], [0.07, -6], [0.2, 3], [h, -2], [h + 0.07, -6], [h + 0.2, 3], [d, -2]]}
    t['Torso'] = {'pitch': [[0, -12], [0.07, -14], [0.2, -10], [h, -12], [h + 0.07, -14], [h + 0.2, -10], [d, -12]],
                  'yaw': [[0, -9], [h, 9], [d, -9]],
                  'roll': [[0, 0], [h / 2, -3], [h, 0], [h * 1.5, 3], [d, 0]]}
    t['Head'] = {'pitch': [[0, 9], [h, 9], [d, 9]], 'yaw': [[0, 7], [h, -7], [d, 7]]}
    t['ArmR'] = {'pitch': [[0, 48], [h, -34], [d, 48]], 'roll': [[0, 10], [d, 10]]}
    t['ArmL'] = {'pitch': [[0, -34], [h, 48], [d, -34]], 'roll': [[0, -10], [d, -10]]}
    t['ForearmR'] = {'pitch': [[0, 95], [h, 62], [d, 95]]}
    t['ForearmL'] = {'pitch': [[0, 62], [h, 95], [d, 62]]}
    t['Hem'] = {'pitch': [[0, 5], [h, -3], [d, 5]]}
    ev = [{'t': 0.0, 'name': 'FootL'}, {'t': h, 'name': 'FootR'}]
    return clip('Run', d, t, move_speed=500, blend_in=0.15, events=ev)


def idle():
    d = 2.4
    m = d / 2
    t = {
        '_root': {'z': [[0, 0], [m, -0.8], [d, 0]]},
        'Torso': {'pitch': [[0, 0], [m, 1.2], [d, 0]], 'roll': [[0, -0.6], [m, 0.6], [d, -0.6]]},
        'Head': {'pitch': [[0, 0], [m, -1.5], [d, 0]]},
        'LegL': {'pitch': [[0, 2], [d, 2]], 'roll': [[0, -2], [d, -2]]},
        'LegR': {'pitch': [[0, 1], [d, 1]], 'roll': [[0, 2], [d, 2]]},
        'ShinL': {'pitch': [[0, -4], [m, -6], [d, -4]]},
        'ShinR': {'pitch': [[0, -3], [m, -5], [d, -3]]},
        'FootL': {'pitch': [[0, 2], [m, 3], [d, 2]], 'roll': [[0, 2], [d, 2]]},
        'FootR': {'pitch': [[0, 2], [m, 3], [d, 2]], 'roll': [[0, -2], [d, -2]]},
        'ArmL': {'pitch': [[0, 4], [m, 6], [d, 4]], 'roll': [[0, -6], [m, -7], [d, -6]]},
        'ArmR': {'pitch': [[0, 4], [m, 6], [d, 4]], 'roll': [[0, 6], [m, 7], [d, 6]]},
        'ForearmL': {'pitch': [[0, 16], [m, 19], [d, 16]]},
        'ForearmR': {'pitch': [[0, 14], [m, 17], [d, 14]]},
    }
    return clip('Idle', d, t, move_speed=0, blend_in=0.25)


def charge():
    # Upper body only (the legs keep walking or standing): coiled for the spin, the blade held
    # low and back at the right hip, the off hand forward, a slight tremble that the loop repeats.
    d = 0.5
    m = ['Torso', 'Head', 'ArmL', 'ForearmL', 'HandL', 'ArmR', 'ForearmR', 'HandR', 'Sword']
    t = {
        'Torso': {'pitch': [[0, -9], [d, -9]], 'yaw': [[0, 32], [0.25, 34], [d, 32]], 'roll': [[0, 4], [d, 4]]},
        'Head': {'pitch': [[0, 6], [d, 6]], 'yaw': [[0, -26], [d, -26]]},
        'ArmR': {'pitch': [[0, -38], [0.12, -40], [0.25, -38], [0.37, -40], [d, -38]], 'roll': [[0, 28], [d, 28]], 'yaw': [[0, 10], [d, 10]]},
        'ForearmR': {'pitch': [[0, 48], [d, 48]]},
        'HandR': {'pitch': [[0, -12], [d, -12]]},
        'ArmL': {'pitch': [[0, 58], [d, 58]], 'yaw': [[0, 24], [d, 24]], 'roll': [[0, -8], [d, -8]]},
        'ForearmL': {'pitch': [[0, 55], [d, 55]]},
        'Sword': {'pitch': [[0, 25], [0.25, 27], [d, 25]], 'yaw': [[0, 0], [d, 0]], 'show': [[0, 1, 'step'], [d, 1, 'step']]},
    }
    return clip('ChargeHold', d, t, move_speed=0, blend_in=0.08, mask=m)


def charge_up():
    # Played once when the charge starts: from the rest pose into ChargeHold's first frame.
    hold = charge()
    d = 0.3
    t = {}
    for bone, chans in hold['tracks'].items():
        t[bone] = {}
        for ch, keys in chans.items():
            if ch == 'show':
                t[bone][ch] = [[0, 1, 'step'], [d, 1, 'step']]
            else:
                t[bone][ch] = [[0, 0], [d, keys[0][1], 'out']]
    c = clip('ChargeUp', d, t, loop_=False, move_speed=0, blend_in=0.06, mask=hold['mask'])
    return c


def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    for c in (idle(), walk(), run(), charge_up(), charge()):
        if only and c['name'] not in only:
            continue
        p = os.path.join(OUT, c['name'] + '.cmanim.json')
        with open(p, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(c, f, indent=1)
        print('wrote', os.path.normpath(p))


if __name__ == '__main__':
    main()
