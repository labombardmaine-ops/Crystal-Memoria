"""Synthesizes Crystal Memoria's sound effects from scratch (no recordings, no samples).

Every sound is built from noise, sine/square/saw oscillators, filters and envelopes, so the set
is original and free to use. Writes 44.1 kHz mono 16-bit WAVs, one file per sound (variants get
_1, _2, ... suffixes), into the folder given on the command line.

    python Tools/gen_sfx.py <out_dir>
"""
import os, sys, wave
import numpy as np
from scipy import signal

SR = 44100
rng = np.random.default_rng(7)


def t(d):
    return np.arange(int(SR * d)) / SR


def env(n, a=0.005, d=None, curve=4.0):
    """Fast attack, exponential decay over the whole length."""
    x = np.arange(n) / SR
    A = np.clip(x / max(a, 1e-4), 0, 1)
    dur = n / SR if d is None else d
    D = np.exp(-curve * np.maximum(x - a, 0) / max(dur, 1e-3))
    return A * D


def adsr(n, a, d, s, r):
    out = np.ones(n) * s
    ia, idd, ir = int(a * SR), int(d * SR), int(r * SR)
    ia = min(ia, n); out[:ia] = np.linspace(0, 1, ia)
    idd = min(idd, n - ia); out[ia:ia + idd] = np.linspace(1, s, idd)
    if ir > 0 and ir < n: out[-ir:] *= np.linspace(1, 0, ir)
    return out


def noise(d):
    return rng.uniform(-1, 1, int(SR * d))


def bp(x, lo, hi, order=2):
    b, a = signal.butter(order, [lo / (SR / 2), min(hi, SR / 2 - 100) / (SR / 2)], 'band')
    return signal.lfilter(b, a, x)


def lp(x, f, order=2):
    b, a = signal.butter(order, min(f, SR / 2 - 100) / (SR / 2), 'low')
    return signal.lfilter(b, a, x)


def hp(x, f, order=2):
    b, a = signal.butter(order, f / (SR / 2), 'high')
    return signal.lfilter(b, a, x)


def sweep_noise(d, f0, f1, q=0.6):
    """Noise through a band-pass whose center glides from f0 to f1 (whooshes)."""
    n = noise(d)
    out = np.zeros_like(n)
    blocks = 48
    L = len(n) // blocks + 1
    zi = None
    for i in range(blocks):
        s = slice(i * L, min((i + 1) * L, len(n)))
        if s.start >= len(n): break
        f = f0 * (f1 / f0) ** (i / (blocks - 1))
        b, a = signal.butter(2, [max(30, f * (1 - q / 2)) / (SR / 2), min(SR / 2 - 200, f * (1 + q / 2)) / (SR / 2)], 'band')
        if zi is None or len(zi) != max(len(a), len(b)) - 1:
            zi = signal.lfilter_zi(b, a) * 0
        out[s], zi = signal.lfilter(b, a, n[s], zi=zi)
    return out


def osc(freq, d, kind='sine', phase=0.0):
    """freq can be a number or an array (glides)."""
    n = int(SR * d)
    f = np.broadcast_to(np.asarray(freq, dtype=float), (n,)) if np.ndim(freq) == 0 else np.asarray(freq)[:n]
    ph = 2 * np.pi * np.cumsum(f) / SR + phase
    if kind == 'sine': return np.sin(ph)
    if kind == 'square': return np.sign(np.sin(ph))
    if kind == 'saw': return 2 * ((ph / (2 * np.pi)) % 1) - 1
    if kind == 'tri': return 2 * np.abs(2 * ((ph / (2 * np.pi)) % 1) - 1) - 1
    raise ValueError(kind)


def glide(f0, f1, d, curve='exp'):
    n = int(SR * d)
    if curve == 'exp': return f0 * (f1 / f0) ** (np.arange(n) / max(n - 1, 1))
    return np.linspace(f0, f1, n)


def mix(*parts):
    n = max(len(p) for p in parts)
    out = np.zeros(n)
    for p in parts: out[:len(p)] += p
    return out


def at(x, delay):
    return np.concatenate([np.zeros(int(delay * SR)), x])


def bell(f, d, partials=((1, 1), (2.76, 0.4), (5.4, 0.2), (8.9, 0.1)), decay=5):
    return sum(a * osc(f * r, d) * env(int(SR * d), 0.002, d / (1 + r * 0.3), decay) for r, a in partials)


def reverb(x, amount=0.25, length=0.6):
    ir = noise(length) * np.exp(-6 * t(length) / length)
    ir = lp(ir, 5000)
    wet = signal.fftconvolve(x, ir)[:len(x) + int(SR * length)]
    wet /= (np.max(np.abs(wet)) + 1e-9)
    dry = np.concatenate([x, np.zeros(len(wet) - len(x))])
    return dry + amount * wet * np.max(np.abs(x))


def finish(x, peak=0.8, fade=0.004):
    x = np.asarray(x, dtype=float)
    x = x - np.mean(x)
    f = int(fade * SR)
    if f > 0 and len(x) > 2 * f:
        x[:f] *= np.linspace(0, 1, f); x[-f:] *= np.linspace(1, 0, f)
    m = np.max(np.abs(x)) + 1e-9
    return x / m * peak


# ------------------------------------------------------------------------------------------------
# Sounds
# ------------------------------------------------------------------------------------------------
def big_roar(d, strength=1.0):
    """An original giant-beast roar (synthesized, no recordings): a short growling inhale, an
    explosive bellow of layered sub rumble, rough mid growl and a shrieking formant-filtered top
    whose pitch climbs into the peak, breaks and falls, then a long rattling tail and an echo."""
    n = int(SR * d)
    x = t(d)
    u = x / d
    inhale = 0.4 / d
    # Loudness: a growling build, a hard onset, a long held bellow, a descending tail.
    loud = np.interp(u, [0, inhale * 0.9, inhale + 0.02, 0.55, 0.78, 1.0], [0.12, 0.35, 1.0, 0.9, 0.5, 0.0])
    # Pitch of the voice: low through the inhale, jumping up at the onset, climbing to a peak,
    # a little break, then sagging down through the tail.
    f = np.interp(u, [0, inhale, inhale + 0.05, 0.42, 0.44, 0.75, 1.0], [48, 58, 92, 118, 104, 78, 44])
    fry = 1 + 0.55 * np.sign(np.sin(2 * np.pi * np.interp(u, [0, 1], [32, 24]) * x)) * lp(rng.uniform(0, 1, n), 60) * 2.5
    wob = 1 + 0.08 * np.sin(2 * np.pi * 3.2 * x)
    sub = 0.9 * osc(np.clip(f * 0.5, 38, 90) * wob, d)
    chest = 0.7 * lp(osc(f * wob, d, 'saw'), 300) * fry
    growl = bp(osc(f * (1 + 0.025 * np.sin(2 * np.pi * 7 * x)), d, 'saw'), 120, 1100) * fry
    # The shriek: a sawtooth at a high multiple of the voice, vibrato, through two formants.
    top_gate = np.interp(u, [0, inhale, inhale + 0.06, 0.6, 0.8, 1], [0, 0, 1, 1, 0.25, 0])
    vib = 1 + 0.03 * np.sin(2 * np.pi * 6.5 * x)
    shriek_src = osc(f * 6.3 * vib, d, 'saw') + 0.6 * osc(f * 9.1 * vib, d, 'saw')
    shriek = 0.45 * (bp(shriek_src, 700, 1300) + 0.7 * bp(shriek_src, 2000, 3200)) * top_gate
    rasp = 0.4 * bp(noise(d), 1500, 5000) * top_gate * fry
    # The inhale: rising filtered noise and a throat rumble before the blast.
    ib = np.clip(1 - u / inhale, 0, 1) * (u < inhale)
    inh = 0.4 * sweep_noise(d, 300, 1400, 0.8) * ib * np.clip(u / inhale, 0, 1)
    # Tail rattle: the voice breaking into a slow guttural flutter as it fades.
    tail_gate = np.clip((u - 0.7) / 0.3, 0, 1)
    rattle = 0.5 * lp(osc(f * 0.9, d, 'saw'), 600) * (0.5 + 0.5 * np.sign(np.sin(2 * np.pi * 14 * x))) * tail_gate
    body = (mix(sub, chest, growl, shriek, rasp, rattle) * loud + inh) * strength
    body = np.tanh(body * 2.2) / np.tanh(2.2)  # saturation for bite
    return reverb(body, 0.5, 1.6)


S = {}


def step(surface, k):
    d = 0.11
    n = noise(d)
    if surface == 'grass':
        x = bp(n, 1800 + 300 * k, 7000) * env(len(n), 0.004, 0.06, 5) + 0.5 * bp(noise(d), 300, 900) * env(len(n), 0.002, 0.03, 6)
    elif surface == 'dirt':
        x = bp(n, 250 + 40 * k, 2200) * env(len(n), 0.002, 0.05, 6) + 0.25 * bp(noise(d), 2500, 6000) * env(len(n), 0.002, 0.02, 8)
    elif surface == 'wood':
        f = 180 + 25 * k
        x = (osc(f, d) + 0.5 * osc(f * 2.3, d)) * env(int(SR * d), 0.001, 0.05, 7) + 0.4 * bp(n, 600, 3000) * env(len(n), 0.001, 0.02, 9)
    elif surface == 'stone':
        x = bp(n, 1200 + 200 * k, 6000) * env(len(n), 0.001, 0.025, 9) + 0.6 * bp(noise(d), 200, 600) * env(len(n), 0.001, 0.02, 9)
    elif surface == 'water':
        d = 0.22
        x = bp(noise(d), 500, 4000) * env(int(SR * d), 0.01, 0.15, 4) + 0.4 * osc(glide(500 + 80 * k, 1400, d), d) * env(int(SR * d), 0.002, 0.06, 6)
    return finish(x, 0.6)


for surf in ['grass', 'dirt', 'wood', 'stone', 'water']:
    for k in range(3):
        S[f'Step{surf.capitalize()}_{k + 1}'] = step(surf, k)

# Sword swings: a quick band-passed whoosh, lighter and higher for the dagger.
for k in range(3):
    S[f'Swing_{k + 1}'] = finish(sweep_noise(0.24, 600 + 80 * k, 2600, 0.8) * adsr(int(SR * 0.24), 0.05, 0.06, 0.6, 0.12), 0.7)
    S[f'SwingLight_{k + 1}'] = finish(sweep_noise(0.17, 1300 + 120 * k, 4200, 0.7) * adsr(int(SR * 0.17), 0.03, 0.04, 0.5, 0.09), 0.55)

# A blade striking a creature: a meaty thump with a crunchy transient.
for k in range(3):
    d = 0.2
    body = osc(glide(170 + 20 * k, 60, d), d) * env(int(SR * d), 0.001, 0.09, 5)
    crunch = bp(noise(d), 900, 5000) * env(int(SR * d), 0.0005, 0.03, 8)
    S[f'Hit_{k + 1}'] = finish(body + 0.8 * crunch, 0.85)

# Shield block: metallic clang (inharmonic partials) over a wooden knock.
for k in range(2):
    d = 0.6
    f = 520 + 60 * k
    clang = bell(f, d, ((1, 1), (2.41, 0.6), (3.93, 0.4), (5.37, 0.25), (7.1, 0.15)), 7)
    knock = bp(noise(0.06), 300, 2500) * env(int(SR * 0.06), 0.0005, 0.03, 8)
    S[f'Block_{k + 1}'] = finish(mix(0.6 * clang, knock), 0.85)

# Charged slash wave release: rising shimmer + whoosh.
d = 0.7
S['ChargeRelease'] = finish(mix(sweep_noise(d, 400, 5000, 0.6) * adsr(int(SR * d), 0.02, 0.2, 0.6, 0.4),
                               0.5 * osc(glide(400, 1600, d), d, 'tri') * env(int(SR * d), 0.01, 0.5, 3),
                               0.3 * bell(1568, d, decay=4)), 0.8)
# Charge stage reached: a bright ping (pitch rises per stage in game).
S['ChargeStage'] = finish(reverb(bell(1046, 0.5, decay=6), 0.3, 0.4), 0.6)

# Bow: string twang release; arrow thunk.
d = 0.3
S['BowRelease'] = finish(mix(osc(glide(240, 180, d), d, 'saw') * env(int(SR * d), 0.001, 0.12, 6) * 0.4,
                             sweep_noise(0.18, 3000, 1200, 0.6) * env(int(SR * 0.18), 0.002, 0.1, 4)), 0.65)
S['ArrowHit'] = finish(mix(osc(glide(320, 120, 0.12), 0.12) * env(int(SR * 0.12), 0.0005, 0.06, 6),
                           bp(noise(0.08), 1500, 6000) * env(int(SR * 0.08), 0.0005, 0.015, 8)), 0.7)

# Fire spell: whoomp + crackle; fireball burst.
d = 0.6
crack = noise(d) * (rng.uniform(0, 1, int(SR * d)) > 0.995) * 3
S['FireCast'] = finish(mix(sweep_noise(d, 200, 1800, 1.0) * adsr(int(SR * d), 0.04, 0.15, 0.5, 0.35),
                           0.5 * lp(noise(d), 300) * env(int(SR * d), 0.02, 0.3, 4),
                           0.4 * bp(crack, 2000, 8000)), 0.75)
d = 0.7
S['FireBurst'] = finish(mix(lp(noise(d), 900) * env(int(SR * d), 0.002, 0.35, 5),
                            0.6 * bp(noise(d) * (rng.uniform(0, 1, int(SR * d)) > 0.99) * 3, 1500, 8000) * env(int(SR * d), 0.01, 0.6, 3)), 0.8)

# Potion: glug glug + sparkle.
glugs = mix(*[at(osc(glide(300 + 40 * i, 520 + 40 * i, 0.09), 0.09) * env(int(SR * 0.09), 0.005, 0.07, 4), 0.11 * i) for i in range(3)])
S['Potion'] = finish(mix(glugs, at(0.35 * bell(1760, 0.5, decay=5) + 0.25 * bell(2637, 0.5, decay=5), 0.33)), 0.65)

# Movement.
S['Jump'] = finish(mix(sweep_noise(0.16, 800, 2400, 0.8) * env(int(SR * 0.16), 0.01, 0.12, 4),
                       0.3 * osc(glide(220, 420, 0.12), 0.12, 'tri') * env(int(SR * 0.12), 0.002, 0.1, 4)), 0.45)
S['Land'] = finish(mix(lp(noise(0.14), 500) * env(int(SR * 0.14), 0.001, 0.06, 6),
                       0.5 * bp(noise(0.1), 1000, 4000) * env(int(SR * 0.1), 0.001, 0.03, 7)), 0.6)
S['Dodge'] = finish(sweep_noise(0.3, 2400, 500, 0.9) * adsr(int(SR * 0.3), 0.03, 0.08, 0.6, 0.15), 0.55)

# Hero hurt: a short "uh" (formant-ish buzz) + impact.
d = 0.22
v = osc(glide(210, 150, d), d, 'saw')
voice = bp(v, 400, 1100) + 0.6 * bp(v, 1800, 2600)
S['HeroHurt'] = finish(mix(voice * adsr(int(SR * d), 0.01, 0.05, 0.7, 0.1),
                           0.7 * lp(noise(0.1), 700) * env(int(SR * 0.1), 0.001, 0.05, 6)), 0.75)
d = 1.4
v = osc(glide(200, 90, d), d, 'saw')
S['HeroDeath'] = finish(mix(bp(v, 350, 1000) * adsr(int(SR * d), 0.02, 0.2, 0.6, 0.8),
                            0.5 * mix(*[at(bell(f, 1.0, decay=4), i * 0.18) for i, f in enumerate([523, 440, 349, 262])])), 0.7)
# Low HP heartbeat (two thumps).
hb = lambda: osc(glide(70, 45, 0.12), 0.12) * env(int(SR * 0.12), 0.003, 0.08, 5)
S['Heartbeat'] = finish(mix(hb(), at(0.7 * hb(), 0.2)), 0.6)

# Level up: rising arpeggio of bells.
notes = [523.25, 659.25, 783.99, 1046.5, 1318.5]
S['LevelUp'] = finish(reverb(mix(*[at(bell(f, 0.9, decay=4), 0.085 * i) for i, f in enumerate(notes)]), 0.35, 0.8), 0.7)

# Enemies -------------------------------------------------------------------------------------
for k in range(3):
    d = 0.25
    f = glide(260 + 40 * k, 110, d)
    wob = 1 + 0.25 * np.sin(2 * np.pi * 28 * t(d))
    S[f'SlimeHop_{k + 1}'] = finish(bp(osc(f * wob, d, 'saw'), 150, 1400) * env(int(SR * d), 0.01, 0.15, 4), 0.5)
d = 0.35
S['SlimeSplat'] = finish(mix(lp(noise(d), 1200) * env(int(SR * d), 0.002, 0.12, 5),
                             0.6 * bp(osc(glide(400, 90, d), d, 'saw'), 100, 900) * env(int(SR * d), 0.005, 0.2, 4)), 0.6)
S['SporePuff'] = finish(mix(bp(noise(0.4), 600, 3000) * adsr(int(SR * 0.4), 0.03, 0.1, 0.5, 0.25),
                            0.3 * osc(glide(500, 250, 0.15), 0.15, 'tri') * env(int(SR * 0.15), 0.003, 0.1, 4)), 0.5)
d = 0.5
S['BoarSnort'] = finish(mix(bp(noise(d), 200, 1200) * adsr(int(SR * d), 0.02, 0.1, 0.6, 0.25) * (0.6 + 0.4 * np.sin(2 * np.pi * 18 * t(d))),
                            0.5 * bp(osc(glide(130, 90, d), d, 'saw'), 100, 700) * adsr(int(SR * d), 0.02, 0.1, 0.6, 0.25)), 0.65)
d = 0.6
S['BoarCrash'] = finish(mix(osc(glide(90, 35, d), d) * env(int(SR * d), 0.001, 0.25, 4),
                            0.9 * lp(noise(d), 1500) * env(int(SR * d), 0.001, 0.15, 5),
                            0.3 * bp(noise(d), 2000, 7000) * env(int(SR * d), 0.001, 0.05, 6)), 0.9)
tweet = mix(*[at(osc(glide(2400, 3200, 0.08), 0.08) * env(int(SR * 0.08), 0.003, 0.06, 3), 0.14 * i) for i in range(4)])
S['Dizzy'] = finish(tweet, 0.35)
d = 0.4
S['ToadCroak'] = finish(bp(osc(glide(150, 120, d), d, 'square') * (0.5 + 0.5 * (np.sin(2 * np.pi * 35 * t(d)) > 0)), 200, 1400)
                        * adsr(int(SR * d), 0.02, 0.05, 0.8, 0.12), 0.55)
d = 0.3
S['ToadTongue'] = finish(mix(osc(glide(300, 1400, d), d, 'tri') * env(int(SR * d), 0.005, 0.2, 3) * 0.6,
                             bp(noise(d), 1500, 5000) * env(int(SR * d), 0.01, 0.15, 4)), 0.55)
d = 1.2
v = osc(glide(110, 70, d) * (1 + 0.04 * np.sin(2 * np.pi * 7 * t(d))), d, 'saw')
S['SnapperRoar'] = finish(mix(bp(v, 150, 900) + 0.5 * bp(v, 1200, 2400), 0.5 * bp(noise(d), 300, 2000)) * adsr(int(SR * d), 0.08, 0.2, 0.8, 0.5), 0.85)
S['SnapperRoarBig'] = finish(big_roar(3.5), 0.98)
S['SnapperRoarHalf'] = finish(big_roar(1.9, 0.8), 0.82)
d = 0.5
S['SnapperStep'] = finish(mix(osc(glide(75, 34, d), d) * env(int(SR * d), 0.002, 0.25, 5),
                              0.5 * lp(noise(d), 500) * env(int(SR * d), 0.001, 0.12, 6),
                              0.25 * bp(noise(d), 1500, 4000) * env(int(SR * d), 0.001, 0.03, 8)), 0.85)
d = 0.35
S['SnapperClack'] = finish(reverb(mix(bp(noise(d), 900, 3500) * env(int(SR * d), 0.0005, 0.04, 9),
                                      0.7 * osc(glide(420, 300, d), d, 'tri') * env(int(SR * d), 0.0005, 0.06, 8),
                                      0.4 * at(bp(noise(0.2), 1200, 3000) * env(int(SR * 0.2), 0.0005, 0.03, 9), 0.05)), 0.15, 0.3), 0.9)
d = 1.2
S['SnapperSlam'] = finish(reverb(mix(osc(glide(70, 28, d), d) * env(int(SR * d), 0.001, 0.6, 4),
                                     lp(noise(d), 800) * env(int(SR * d), 0.001, 0.3, 5),
                                     0.4 * bell(880, 0.8, ((1, 1), (2.7, 0.5), (4.1, 0.3)), 5)), 0.3, 0.9), 0.95)
d = 0.8
S['Shockwave'] = finish(sweep_noise(d, 300, 3000, 0.9) * adsr(int(SR * d), 0.02, 0.2, 0.6, 0.5), 0.6)
d = 1.0
shards = mix(*[at(bell(rng.uniform(1800, 4200), 0.5, decay=7) * 0.4, rng.uniform(0, 0.25)) for _ in range(10)])
S['CrystalShatter'] = finish(mix(shards, bp(noise(0.4), 2000, 9000) * env(int(SR * 0.4), 0.001, 0.2, 5)), 0.75)
for k in range(2):
    d = 0.45
    pops = mix(*[at(bp(noise(0.03), 600, 4000) * env(int(SR * 0.03), 0.0005, 0.02, 6), rng.uniform(0, 0.18)) for _ in range(12)])
    S[f'EnemyDeath_{k + 1}'] = finish(mix(osc(glide(300 + 60 * k, 70, d), d, 'square') * env(int(SR * d), 0.002, 0.2, 4) * 0.25,
                                         lp(noise(d), 1500) * env(int(SR * d), 0.001, 0.15, 5) * 0.6, pops), 0.75)
S['Skitter'] = finish(mix(*[at(bp(noise(0.02), 2000, 7000) * env(int(SR * 0.02), 0.0005, 0.01, 6), 0.035 * i) for i in range(7)]), 0.35)

# World ----------------------------------------------------------------------------------------
d = 0.9
creak = bp(osc(glide(140, 220, 0.45), 0.45, 'saw') * (1 + 0.5 * np.sin(2 * np.pi * 23 * t(0.45))), 400, 2200) * adsr(int(SR * 0.45), 0.05, 0.1, 0.6, 0.15)
S['ChestOpen'] = finish(mix(0.5 * creak, at(0.6 * mix(*[at(bell(f, 0.8, decay=4), 0.07 * i) for i, f in enumerate([784, 988, 1175, 1568])]), 0.38)), 0.7)
for k in range(3):
    S[f'Coin_{k + 1}'] = finish(mix(bell(1975 + 100 * k, 0.35, decay=6), at(0.8 * bell(2637 + 100 * k, 0.4, decay=6), 0.06)), 0.5)
S['Heart'] = finish(mix(bell(880, 0.4, decay=5), at(bell(1318.5, 0.5, decay=5), 0.08)), 0.5)
S['GrassCut'] = finish(mix(bp(noise(0.25), 2500, 9000) * env(int(SR * 0.25), 0.002, 0.12, 4),
                           0.5 * bp(noise(0.15), 600, 2000) * env(int(SR * 0.15), 0.002, 0.05, 6)), 0.5)
S['SignRead'] = finish(mix(bp(noise(0.12), 1500, 6000) * env(int(SR * 0.12), 0.01, 0.08, 4),
                           at(0.6 * bp(noise(0.1), 1200, 5000) * env(int(SR * 0.1), 0.01, 0.06, 4), 0.12)), 0.35)
S['Buy'] = finish(mix(lp(noise(0.06), 3000) * env(int(SR * 0.06), 0.001, 0.03, 6) * 0.5,
                      at(bell(1568, 0.6, decay=4), 0.05), at(0.8 * bell(2093, 0.7, decay=4), 0.13)), 0.6)
S['CrystalSave'] = finish(reverb(mix(*[at(bell(f, 1.6, decay=3), 0.12 * i) for i, f in enumerate([659.25, 987.77, 1318.5, 1975.5])]), 0.5, 1.4), 0.6)
S['Drown'] = finish(mix(*[at(osc(glide(rng.uniform(300, 600), rng.uniform(900, 1500), 0.06), 0.06) * env(int(SR * 0.06), 0.004, 0.04, 4), rng.uniform(0, 1.0)) for _ in range(16)])
                    , 0.55)
S['Drown'] = finish(mix(S['Drown'], lp(noise(1.2), 600) * 0.1 * env(int(SR * 1.2), 0.05, 1.0, 2)), 0.55)
S['Splash'] = finish(mix(bp(noise(0.5), 400, 6000) * env(int(SR * 0.5), 0.003, 0.25, 4),
                         0.4 * osc(glide(300, 1200, 0.1), 0.1) * env(int(SR * 0.1), 0.002, 0.06, 5)), 0.65)
d = 1.0
S['Wipe'] = finish(sweep_noise(d, 250, 4500, 0.7) * adsr(int(SR * d), 0.35, 0.2, 0.7, 0.4), 0.5)
d = 0.5
S['RoofFade'] = finish(sweep_noise(d, 1800, 900, 0.5) * adsr(int(SR * d), 0.15, 0.1, 0.6, 0.25), 0.25)
d = 0.35
S['DoorOpen'] = finish(bp(osc(glide(180, 260, d), d, 'saw') * (1 + 0.4 * np.sin(2 * np.pi * 31 * t(d))), 300, 1800) * adsr(int(SR * d), 0.03, 0.1, 0.6, 0.12), 0.4)


def loop(x, xfade=0.4):
    """Makes a seamless loop by crossfading the tail into the head."""
    f = int(xfade * SR)
    head, tail = x[:f], x[-f:]
    w = np.linspace(0, 1, f)
    body = x[f:-f].copy() if len(x) > 2 * f else x
    out = np.concatenate([tail * (1 - w) + head * w, body])
    return out


d = 6.0
river = lp(bp(noise(d), 200, 3000), 2500) * (0.8 + 0.2 * np.sin(2 * np.pi * 0.5 * t(d)))
bubbles = mix(*[at(osc(glide(rng.uniform(500, 900), rng.uniform(1200, 2000), 0.03), 0.03) * env(int(SR * 0.03), 0.002, 0.02, 4) * 0.25, rng.uniform(0, d - 0.1)) for _ in range(40)])
S['AmbWater'] = finish(loop(mix(river, bubbles)[:int(SR * d)], 0.5), 0.5, 0)
d = 4.0
cr = noise(d) * (rng.uniform(0, 1, int(SR * d)) > 0.9985) * 4
S['AmbFire'] = finish(loop(mix(0.3 * lp(noise(d), 400), bp(cr, 1500, 8000), 0.4 * bp(noise(d) * (rng.uniform(0, 1, int(SR * d)) > 0.999) * 4, 400, 1500))[:int(SR * d)], 0.3), 0.45, 0)

# UI -------------------------------------------------------------------------------------------
S['UIMove'] = finish(mix(osc(1400, 0.035, 'square') * env(int(SR * 0.035), 0.001, 0.02, 5) * 0.5, bp(noise(0.02), 3000, 8000) * 0.1), 0.25)
S['UIConfirm'] = finish(mix(osc(988, 0.07, 'square') * env(int(SR * 0.07), 0.001, 0.05, 4), at(osc(1319, 0.12, 'square') * env(int(SR * 0.12), 0.001, 0.08, 4), 0.06)) * 0.5, 0.3)
S['UIBack'] = finish(mix(osc(988, 0.07, 'square') * env(int(SR * 0.07), 0.001, 0.05, 4), at(osc(740, 0.12, 'square') * env(int(SR * 0.12), 0.001, 0.08, 4), 0.06)) * 0.5, 0.28)
S['UIError'] = finish(osc(140, 0.22, 'square') * adsr(int(SR * 0.22), 0.005, 0.02, 0.8, 0.05) * 0.4, 0.3)
S['UIOpen'] = finish(mix(*[at(osc(f, 0.08, 'tri') * env(int(SR * 0.08), 0.002, 0.06, 4), 0.045 * i) for i, f in enumerate([659, 880, 1175])]), 0.3)
S['UIClose'] = finish(mix(*[at(osc(f, 0.08, 'tri') * env(int(SR * 0.08), 0.002, 0.06, 4), 0.045 * i) for i, f in enumerate([1175, 880, 659])]), 0.3)
S['TextBlip'] = finish(osc(620, 0.03, 'square') * env(int(SR * 0.03), 0.001, 0.02, 5), 0.12)

# v0.6 ----------------------------------------------------------------------------------------
# (added after the others so the earlier sounds keep their random seeds)
d = 0.4
S['Gasp'] = finish(mix(bp(noise(d), 700, 3500) * adsr(int(SR * d), 0.04, 0.08, 0.5, 0.2),
                       0.25 * bp(osc(glide(320, 420, d), d, 'saw'), 300, 2000) * adsr(int(SR * d), 0.04, 0.08, 0.5, 0.2)), 0.45)
d = 0.25
S['Thud'] = finish(mix(osc(glide(140, 55, d), d) * env(int(SR * d), 0.001, 0.12, 5),
                       0.5 * lp(noise(d), 700) * env(int(SR * d), 0.001, 0.06, 6)), 0.75)
d = 0.45
S['Spin'] = finish(mix(sweep_noise(d, 500, 2600, 0.8) * adsr(int(SR * d), 0.05, 0.1, 0.8, 0.2),
                       0.3 * sweep_noise(d, 2600, 900, 0.5) * adsr(int(SR * d), 0.2, 0.05, 0.8, 0.15)), 0.75)
d = 0.18
S['ArrowThunk'] = finish(mix(lp(noise(d), 1800) * env(int(SR * d), 0.001, 0.04, 6),
                             0.6 * osc(glide(380, 300, d), d, 'tri') * env(int(SR * d), 0.001, 0.12, 4) * (1 + 0.6 * np.sin(2 * np.pi * 45 * t(d)))), 0.55)
for k in range(2):
    d = 0.5
    f = np.concatenate([glide(550 + 80 * k, 820 + 60 * k, d * 0.4), glide(820 + 60 * k, 480, d * 0.6)])
    S[f'Meow_{k + 1}'] = finish(bp(osc(f, d, 'saw'), 500, 3500) * adsr(int(SR * d), 0.04, 0.1, 0.7, 0.2) * (1 + 0.15 * np.sin(2 * np.pi * 6 * t(d))), 0.5)
for k in range(2):
    clk = mix(*[at(bp(osc(glide(700 + 40 * i, 520, 0.07), 0.07, 'square'), 400, 2500) * env(int(SR * 0.07), 0.003, 0.05, 4), 0.11 * i) for i in range(3 + k)])
    S[f'Cluck_{k + 1}'] = finish(clk, 0.45)
for k in range(2):
    d = 0.22
    S[f'Bark_{k + 1}'] = finish(mix(bp(osc(glide(420 + 50 * k, 260, d), d, 'saw'), 250, 2200) * env(int(SR * d), 0.005, 0.12, 4),
                                    0.5 * bp(noise(d), 500, 2500) * env(int(SR * d), 0.002, 0.06, 5)), 0.6)
d = 5.0
breath = np.sin(np.pi * np.clip(t(d) / 2.2, 0, 1)) ** 2 + 0.7 * np.sin(np.pi * np.clip((t(d) - 2.5) / 2.3, 0, 1)) ** 2
S['AmbSnore'] = finish(loop(mix(lp(noise(d), 260) * breath, 0.5 * osc(48 + 6 * breath, d, 'saw') * breath * 0.3), 0.3), 0.55, 0)
notes = [523.25, 659.25, 783.99, 1046.5]
fan = mix(*[at(bp(osc(f, 0.22, 'square'), 300, 5000) * adsr(int(SR * 0.22), 0.005, 0.05, 0.7, 0.08) * 0.5, 0.11 * i) for i, f in enumerate(notes)],
          at(mix(bp(osc(1046.5, 0.9, 'square'), 300, 5000), 0.6 * bp(osc(1318.5, 0.9, 'square'), 300, 5000), 0.5 * bp(osc(783.99, 0.9, 'square'), 300, 5000)) * adsr(int(SR * 0.9), 0.01, 0.1, 0.7, 0.4) * 0.45, 0.46))
S['Fanfare'] = finish(reverb(fan, 0.25, 0.8), 0.7)
d = 1.6
S['TimeSlow'] = finish(reverb(mix(osc(glide(220, 55, d), d, 'saw') * 0.15, sweep_noise(d, 3000, 200, 0.6) * 0.6) * adsr(int(SR * d), 0.05, 0.3, 0.6, 0.6), 0.4, 1.0), 0.6)
d = 2.4
sparkle = mix(*[at(bell(rng.uniform(1500, 3800), 0.4, decay=6) * 0.3, rng.uniform(0, d - 0.4)) for _ in range(30)])
S['MagicRing'] = finish(mix(sparkle, 0.5 * sweep_noise(d, 400, 2400, 0.4) * adsr(int(SR * d), 0.6, 0.3, 0.6, 0.8)), 0.6)
d = 1.4
S['FlashBoom'] = finish(reverb(mix(osc(glide(90, 40, d), d) * env(int(SR * d), 0.001, 0.5, 3), bp(noise(d), 1500, 9000) * env(int(SR * d), 0.001, 0.25, 4) * 0.6,
                                   0.5 * mix(*[at(bell(f, 1.2, decay=3), 0.02 * i) for i, f in enumerate([1046.5, 1568, 2093])])), 0.4, 1.0), 0.85)
d = 1.8
S['ChestBig'] = finish(reverb(mix(0.6 * bp(osc(glide(90, 160, 0.7), 0.7, 'saw') * (1 + 0.5 * np.sin(2 * np.pi * 17 * t(0.7))), 200, 1500) * adsr(int(SR * 0.7), 0.05, 0.1, 0.6, 0.2),
                                  at(mix(*[at(bell(f, 1.2, decay=3), 0.09 * i) for i, f in enumerate([523.25, 659.25, 783.99, 1046.5, 1318.5])]), 0.6)), 0.4, 1.2), 0.75)
S['StatueChime'] = finish(reverb(mix(*[at(bell(f, 2.2, decay=2.5), 0.18 * i) for i, f in enumerate([392, 587.33, 783.99, 1174.66, 1567.98])]), 0.6, 1.8), 0.6)
d = 0.5
flaps = mix(*[at(bp(noise(0.05), 300, 2000) * env(int(SR * 0.05), 0.005, 0.03, 4), 0.07 * i) for i in range(7)])
S['BirdFlap'] = finish(mix(flaps, at(0.4 * osc(glide(3200, 4200, 0.06), 0.06) * env(int(SR * 0.06), 0.002, 0.04, 3), 0.02)), 0.45)
d = 0.3
S['Locked'] = finish(mix(osc(glide(300, 260, d), d, 'square') * env(int(SR * d), 0.002, 0.05, 6) * 0.3, bp(noise(d), 1000, 5000) * env(int(SR * d), 0.001, 0.02, 7)), 0.4)
S['LevelChoice'] = finish(mix(*[at(bell(f, 0.6, decay=4), 0.06 * i) for i, f in enumerate([783.99, 987.77, 1174.66, 1567.98])]), 0.55)


# v0.8 the hero's puppy -----------------------------------------------------------------------
# (after the others so the earlier sounds keep their random seeds)
def pup_voice(f, d, bright=1.0, rough=0.0):
    """A small dog's voiced sound: a buzzy source with a pitch contour f (array), shaped by two
    mouth formants that open as the pitch rises, plus a little breath."""
    src = 0.6 * osc(f, d, 'saw') + 0.4 * osc(f * 2.0, d, 'tri')
    if rough > 0:
        src *= 1 + rough * lp(rng.uniform(-1, 1, len(src)), 90) * 4
    v = 0.9 * bp(src, 900 * bright, 2600 * bright) + 0.5 * bp(src, 2600 * bright, 5200 * bright) + 0.25 * lp(src, 900)
    return v + 0.12 * bp(noise(d), 1500, 6000) * np.linspace(1, 0.2, len(v))


for k, (f0, f1, f2, d) in enumerate([(820, 1350, 760, 0.13), (900, 1500, 900, 0.11), (760, 1250, 640, 0.15)]):
    # Yips: a quick rise and fall, very short, with a tiny click at the start.
    n = int(SR * d)
    f = np.interp(np.arange(n) / n, [0, 0.3, 1], [f0, f1, f2])
    y = pup_voice(f, d, 1.1) * adsr(n, 0.008, 0.03, 0.75, d * 0.55)
    y = mix(y, 0.25 * bp(noise(0.012), 2000, 7000) * env(int(SR * 0.012), 0.001, 0.008, 4))
    S[f'PupYip_{k + 1}'] = finish(reverb(y, 0.12, 0.25), 0.5)

# Panting: quick breathy in-out puffs with a faint voiced edge.
d = 1.1
pants = []
for i in range(6):
    dd = 0.085 if i % 2 == 0 else 0.11
    n = int(SR * dd)
    breath = lp(bp(noise(dd), 900 if i % 2 == 0 else 700, 3200), 2600) * np.sin(np.pi * np.arange(n) / n) ** 1.5
    voice = 0.18 * bp(osc(glide(520, 430, dd), dd, 'saw'), 600, 2500) * np.sin(np.pi * np.arange(n) / n) ** 2
    pants.append(at(breath * (1.0 if i % 2 == 0 else 0.75) + voice, 0.175 * i))
S['PupPant'] = finish(mix(*pants) * np.linspace(1, 0.7, len(mix(*pants))), 0.4)

# A sleepy whine: a soft rise into a wavering high note that sighs down at the end.
d = 0.95
n = int(SR * d)
f = np.interp(np.arange(n) / n, [0, 0.25, 0.6, 1], [620, 1050, 980, 560]) * (1 + 0.025 * np.sin(2 * np.pi * 6.5 * t(d)))
w = pup_voice(f, d, 0.9) * adsr(n, 0.12, 0.2, 0.7, 0.35)
sigh = at(0.35 * lp(noise(0.35), 1400) * adsr(int(SR * 0.35), 0.05, 0.05, 0.6, 0.25), 0.62)
S['PupWhine'] = finish(reverb(mix(w * 0.8, sigh), 0.15, 0.4), 0.45)


def write(path, x):
    x = np.clip(x, -1, 1)
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype('<i2').tobytes())


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, x in S.items():
        write(os.path.join(out, f'SFX_{name}.wav'), x)
    print(len(S), 'sounds written to', out)
