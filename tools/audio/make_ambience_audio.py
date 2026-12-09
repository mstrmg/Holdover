"""Builds the sounds of the woods for the ambience (Environment/HoldoverAmbience.cpp).

Two kinds of source:
  1. Real recordings (birds, insects, a dog, ...): CC0 Freesound recordings listed in RECORDINGS below, downloaded
     to <art>/audio_src/freesound/<id>.mp3 by fetch_freesound.py and decoded to 48 kHz WAV by decode_mp3_blender.py.
     Licences and authors: docs/ASSETS.md.
  2. Built here from noise and physics, for what is really just noise shaped in time: wind in the leaves, gusts, rain
     on leaves and on the roof, drips, thunder, a highway far off, a light plane, distant shots, creaking trunks.
     A recording listed for the same name replaces the built one.

Writes <art>/audio/ambience/<Set>/SW_<Name>_NN.wav (48 kHz, 16 bit; stereo for the beds that play around you, mono
for sounds placed in the world). Then tools/unreal/make_environment_assets.py imports them.

Run with any Python 3 that has numpy (Blender's bundled one works):
  python -I tools/audio/make_ambience_audio.py [only-these-names...]
"""
import json
import os
import sys
import wave

import numpy as np

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
SRC = os.path.join(ART, "audio_src", "freesound", "wav")
OUT = os.path.join(ART, "audio", "ambience")
rng = np.random.default_rng(1871)


# ============================================================================ basics
def write(set_name, name, idx, x):
    """Writes mono (1-D) or stereo (N x 2) float audio as 16-bit WAV."""
    d = os.path.join(OUT, set_name)
    os.makedirs(d, exist_ok=True)
    p = os.path.join(d, "SW_%s_%02d.wav" % (name, idx))
    x = limit(np.asarray(x, np.float64))
    ch = 1 if x.ndim == 1 else x.shape[1]
    y = (np.clip(x, -1, 1) * 32767).astype("<i2")
    with wave.open(p, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(y.tobytes())
    print("wrote %s (%.1f s, peak %.1f dB)" % (p, len(x) / SR, 20 * np.log10(np.max(np.abs(x)) + 1e-12)))


def read(p):
    with wave.open(p, "rb") as w:
        ch, bits, sr, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if bits == 2:
        x = np.frombuffer(raw, "<i2") / 32768.0
    elif bits == 4:
        x = np.frombuffer(raw, "<f4").astype(np.float64)  # decode_mp3_blender writes float
    else:
        raise ValueError("unsupported %d-byte samples in %s" % (bits, p))
    return x.reshape(-1, ch).mean(1), sr


def read_float_wav(p):
    """Float WAVs (format 3) are not understood by the wave module: minimal RIFF reader."""
    import struct
    with open(p, "rb") as f:
        d = f.read()
    i, fmt, data = 12, None, None
    while i < len(d):
        cid = d[i:i + 4]
        sz = struct.unpack("<I", d[i + 4:i + 8])[0]
        body = d[i + 8:i + 8 + sz]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif cid == b"data":
            data = body
        i += 8 + sz + (sz & 1)
    tag, ch, sr, _, _, bits = fmt
    if tag == 3:
        x = np.frombuffer(data, "<f4").astype(np.float64)
    elif bits == 16:
        x = np.frombuffer(data, "<i2") / 32768.0
    elif bits == 24:
        b = np.frombuffer(data, np.uint8).reshape(-1, 3)
        x = ((b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)) << 8 >> 8) / 8388608.0
    else:
        raise ValueError(fmt)
    return x.reshape(-1, ch).mean(1), sr


def secs(t):
    return int(round(t * SR))


def noise(n, stereo=False):
    return rng.standard_normal((n, 2) if stereo else n)


def shape(x, gain_fn):
    """Filters along time with a gain curve over frequency (FFT; the result wraps, so a looped sound stays seamless)."""
    if x.ndim == 2:
        return np.stack([shape(x[:, c], gain_fn) for c in range(x.shape[1])], 1)
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(X * gain_fn(np.maximum(f, 1e-3)), len(x))


def lp(fc, order=2):
    return lambda f: 1 / np.sqrt(1 + (f / fc) ** (2 * order))


def hp(fc, order=2):
    return lambda f: 1 / np.sqrt(1 + (fc / f) ** (2 * order))


def bp(lo, hi, order=2):
    return lambda f: lp(hi, order)(f) * hp(lo, order)(f)


def pink(f):
    return 1 / np.sqrt(f / 100.0 + 1e-3)


def mul(*fns):
    return lambda f: np.prod([fn(f) for fn in fns], axis=0)


def slow_curve(n, rate_hz, lo=0.0, hi=1.0, smooth=3, wrap=True):
    """A smooth random curve between lo and hi, about rate_hz changes per second (wraps: loops seamlessly)."""
    k = max(4, int(n / SR * rate_hz))
    pts = rng.random(k)
    for _ in range(smooth):
        pts = (pts + np.roll(pts, 1) + np.roll(pts, -1)) / 3 if wrap else pts
    pts = (pts - pts.min()) / max(pts.max() - pts.min(), 1e-9)
    xp = np.linspace(0, k, n, endpoint=False)
    i0 = np.floor(xp).astype(int) % k
    i1 = (i0 + 1) % k
    t = xp - np.floor(xp)
    t = t * t * (3 - 2 * t)
    c = pts[i0] * (1 - t) + pts[i1] * t
    return lo + (hi - lo) * c


def loopify(x, xfade=2.0):
    """Makes a sound loop without a seam: the extra tail is crossfaded (equal power) into the start."""
    m = secs(xfade)
    body = x[:-m].copy()
    t = np.linspace(0, np.pi / 2, m)
    fi, fo = np.sin(t), np.cos(t)
    if x.ndim == 2:
        fi, fo = fi[:, None], fo[:, None]
    body[:m] = body[:m] * fi + x[-m:] * fo
    return body


def norm_rms(x, db):
    r = np.sqrt(np.mean(x ** 2)) + 1e-12
    return x * (10 ** (db / 20) / r)


def norm_peak(x, db):
    return x * (10 ** (db / 20) / (np.max(np.abs(x)) + 1e-12))


def limit(x, ceiling_db=-1.5):
    """Soft limiter: peaks round off below the ceiling instead of clipping."""
    c = 10 ** (ceiling_db / 20)
    return c * np.tanh(x / c)


def fade(x, a=0.01, b=0.05):
    x = x.copy()
    na, nb = min(len(x), secs(a)), min(len(x), secs(b))
    w = np.linspace(0, 1, na)
    x[:na] *= w if x.ndim == 1 else w[:, None]
    w = np.linspace(1, 0, nb) ** 2
    x[len(x) - nb:] *= w if x.ndim == 1 else w[:, None]
    return x


def decorrelate(mono_fn, n):
    """Two different takes of the same process, for a wide stereo bed."""
    return np.stack([mono_fn(n), mono_fn(n)], 1)


def resonant_hits(n, times, amps, freqs, decays, groups_max=96):
    """Sum of short ringing hits (decaying sines), grouped by pitch so it stays fast (many groups: no audible tones)."""
    out = np.zeros(n)
    order = np.argsort(freqs)
    groups = np.array_split(order, max(1, min(groups_max, len(order) // 20 + 1)))
    for g in groups:
        if len(g) == 0:
            continue
        f0 = float(np.median(freqs[g]))
        d0 = float(np.median(decays[g]))
        imp = np.zeros(n)
        np.add.at(imp, np.clip(times[g], 0, n - 1), amps[g])
        L = min(n, secs(d0 * 6))
        t = np.arange(L) / SR
        k = np.sin(2 * np.pi * f0 * t) * np.exp(-t / d0)
        K = np.fft.rfft(k, n)
        out += np.fft.irfft(np.fft.rfft(imp) * K, n)   # circular: hits near the end wrap to the start
    return out


# ============================================================================ wind
def leaves_rustle(n, density, bright=1.0):
    """Leaves ticking against each other: many tiny clicks, thickening into a hiss in stronger wind."""
    rate = slow_curve(n, 0.4, 0.25, 1.0) ** 1.5 * density          # clicks per sample, varying with the gust
    clicks = (rng.random(n) < rate).astype(float) * rng.random(n) ** 2
    crackle = shape(clicks, mul(bp(1500 * bright, 9000), lambda f: 1 + 0.6 * np.exp(-((f - 3500) / 1500) ** 2)))
    hiss = shape(noise(n), mul(bp(700, 7000), pink)) * (rate / max(density, 1e-9)) ** 0.8
    return crackle * 0.8 + norm_rms(hiss, -1) * np.sqrt(np.mean(crackle ** 2)) * 1.4


def wind_body(n, strength):
    """The low roar of air through a whole forest, rising and falling."""
    env = slow_curve(n, 0.12, 0.2, 1.0) ** 2
    return shape(noise(n), mul(bp(60, 500 + 900 * strength, 1), pink)) * env


def make_wind():
    n = secs(62)
    for i in range(2):
        st = decorrelate(lambda m: norm_rms(leaves_rustle(m, 0.002), -30) + norm_rms(wind_body(m, 0.2), -38), n)
        write("Wind", "Wind_Leaves", i + 1, loopify(norm_rms(st, -26)))
    for i in range(2):
        st = decorrelate(lambda m: norm_rms(leaves_rustle(m, 0.02, 0.8), -24) + norm_rms(wind_body(m, 1.0), -22), n)
        write("Wind", "Wind_Strong", i + 1, loopify(norm_rms(st, -20)))
    # One tree's crown, close by (placed in the world, mono).
    for i in range(4):
        m = secs(32)
        x = norm_rms(leaves_rustle(m, 0.006 + 0.002 * i, 0.9 + 0.1 * i), -24)
        write("Wind", "Wind_Rustle", i + 1, loopify(x))
    # A gust coming through: swell, a long roar with the leaves rising, and dying away.
    for i in range(5):
        L = rng.uniform(5.5, 9.0)
        m = secs(L)
        t = np.linspace(0, 1, m)
        peak = rng.uniform(0.35, 0.55)
        env = np.where(t < peak, (t / peak) ** 2, np.exp(-((t - peak) / (1 - peak)) * 3.2)) * (0.85 + 0.15 * slow_curve(m, 2.0))
        body = shape(noise(m), mul(bp(80, 1400, 1), pink))
        leafy = leaves_rustle(m, 0.03, 1.0)
        x = (norm_rms(body, -20) + norm_rms(leafy, -22) * env ** 0.5) * env
        write("Wind", "Wind_Gust", i + 1, fade(norm_peak(x, -3), 0.05, 0.6))
    make_creaks()


def make_creaks():
    """A trunk or limb rubbing in the wind: stick-slip friction, a ragged train of tiny slips through the wood's ring."""
    for i in range(5):
        L = rng.uniform(1.2, 3.0)
        m = secs(L)
        t = np.arange(m) / SR
        f0 = rng.uniform(25, 70)
        glide = f0 * (1 + rng.uniform(-0.5, 0.8) * np.sin(np.pi * t / L) + 0.15 * slow_curve(m, 8))
        phase = np.cumsum(glide / SR)
        slips = (np.diff(np.floor(phase), prepend=0) > 0).astype(float) * (0.5 + rng.random(m))
        hits = np.nonzero(slips)[0]
        wood = np.zeros(m)
        for fr, a, dec in ((rng.uniform(250, 380), 1.0, 0.02), (rng.uniform(600, 900), 0.6, 0.012), (rng.uniform(1300, 1900), 0.3, 0.006)):
            wood += a * resonant_hits(m, hits, slips[hits], np.full(len(hits), fr) * rng.uniform(0.97, 1.03, len(hits)),
                                      np.full(len(hits), dec), groups_max=6)
        wood = shape(wood, lp(2500, 2))
        env = np.sin(np.pi * np.clip(t / L, 0, 1)) ** 0.7
        write("Wind", "Tree_Creak", i + 1, fade(norm_peak(wood * env, -4), 0.03, 0.2))


# ============================================================================ rain
def rain_on_leaves(n, rate_per_s, near=1.0):
    count = int(rate_per_s * n / SR)
    times = rng.integers(0, n, count)
    freqs = rng.uniform(1200, 7000, count) * (rng.random(count) ** 0.3)
    freqs = np.maximum(freqs, 600)
    amps = rng.random(count) ** 3 * rng.choice([-1, 1], count)
    decays = rng.uniform(0.0006, 0.0025, count)
    ticks = resonant_hits(n, times, amps, freqs, decays)
    hiss = shape(noise(n), mul(bp(400, 12000, 1), pink))
    return norm_rms(ticks, -24) * near + norm_rms(hiss, -26 - 6 * near)


def make_rain():
    n = secs(46)
    for i in range(2):
        st = decorrelate(lambda m: rain_on_leaves(m, 700, 1.0) + norm_rms(shape(noise(m), lp(400)), -40), n)
        write("Rain", "Rain_Light", i + 1, loopify(norm_rms(st, -24)))
    for i in range(2):
        def heavy(m):
            x = rain_on_leaves(m, 6000, 0.6)
            roar = shape(noise(m), mul(bp(150, 6000, 1), pink)) * slow_curve(m, 0.2, 0.75, 1.0)
            return x + norm_rms(roar, -24)
        st = decorrelate(heavy, n)
        write("Rain", "Rain_Heavy", i + 1, loopify(norm_rms(st, -19)))
    # Drumming on the shelter's boards and shingles: lower, woodier knocks, plus runs of water off the edge.
    for i in range(2):
        m = secs(40)
        count = int(2500 * m / SR)
        times = rng.integers(0, m, count)
        freqs = rng.choice([rng.uniform(180, 320), rng.uniform(420, 700), rng.uniform(900, 1500), rng.uniform(2000, 3500)], count) * rng.uniform(0.9, 1.1, count)
        amps = rng.random(count) ** 2.5 * rng.choice([-1, 1], count)
        decays = 1.0 / (freqs * rng.uniform(0.15, 0.35, count))
        knocks = resonant_hits(m, times, amps, freqs, np.minimum(decays, 0.02))
        patter = shape(noise(m), mul(bp(300, 5000, 1), pink)) * slow_curve(m, 0.3, 0.7, 1.0)
        run = shape(noise(m), bp(1500, 5000, 2)) * slow_curve(m, 0.5, 0.0, 1.0) ** 3
        x = norm_rms(knocks, -20) + norm_rms(patter, -27) + norm_rms(run, -34)
        write("Rain", "Rain_Roof", i + 1, loopify(norm_rms(x, -18)))
    # Single drops off leaves and the roof: a tick, then the little bubble that rises in pitch.
    for i in range(10):
        m = secs(0.25)
        t = np.arange(m) / SR
        f0 = rng.uniform(900, 2400)
        d0 = secs(0.003)
        tb = np.maximum(t - 0.004, 0)
        bubble = np.sin(2 * np.pi * np.cumsum(f0 * (1 + 0.7 * np.minimum(tb, 0.02) / 0.02)) / SR) * np.exp(-tb / rng.uniform(0.008, 0.02)) * (t > 0.004)
        imp = np.zeros(m)
        imp[d0] = 1.0
        tick = shape(imp, bp(2000, 9000, 1))
        tick = tick / (np.max(np.abs(tick)) + 1e-12)
        x = tick * rng.uniform(0.4, 1.0) + bubble * 0.7 * (rng.random() < 0.7)
        write("Rain", "Drip", i + 1, fade(norm_peak(x, -6), 0.0005, 0.08))


# ============================================================================ thunder
def thunder(close):
    """A strike: (close) a ripping crack of many sub-flashes, then the long roll of the echoes off hills and clouds."""
    L = rng.uniform(9, 16) if close else rng.uniform(10, 18)
    m = secs(L)
    t = np.arange(m) / SR
    x = np.zeros(m)
    if close:
        # The crack: a burst of rips over half a second, rich in highs.
        rips = np.zeros(m)
        for _ in range(rng.integers(6, 14)):
            a = secs(rng.uniform(0.0, 0.5))
            b = a + secs(rng.uniform(0.02, 0.15))
            seg = noise(b - a) * np.exp(-np.linspace(0, 4, b - a))
            rips[a:b] += seg * rng.uniform(0.4, 1.0)
        crack = shape(rips, mul(hp(60, 1), lambda f: 1 / (1 + (f / 4000) ** 1.5)))
        x += norm_peak(crack, -2)
    # The roll: low rumbling noise with a ragged envelope of overlapping echoes.
    env = np.zeros(m)
    start = 0.15 if close else 0.0
    for _ in range(rng.integers(5, 10)):
        c = rng.uniform(start, L * 0.6)
        w = rng.uniform(0.6, 3.0)
        env += rng.uniform(0.3, 1.0) * np.exp(-0.5 * ((t - c) / w) ** 2)
    env *= np.minimum(1, t / 0.3) * np.exp(-t / (L * 0.45))
    env /= env.max() + 1e-9
    rumble = shape(noise(m), mul(hp(18, 2), lp(160 if close else 90, 2), pink))
    grit = shape(noise(m), bp(200, 900 if close else 400, 1)) * 0.15
    x += norm_peak((rumble + grit) * env * slow_curve(m, 6, 0.5, 1.0), -2 if not close else -5)
    # Round off the crack's tallest peaks (a soft limiter driven ~5 dB) so the strike is as loud but peaks ~3 dB lower
    # in the game mix over the storm's rain.
    x = norm_peak(limit(norm_peak(x, 0) * 1.8, -4), -3.5)
    return fade(x, 0.002 if close else 0.3, 1.5)


def make_thunder():
    for i in range(5):
        write("Rain", "Thunder_Close", i + 1, thunder(True))
    for i in range(5):
        write("Rain", "Thunder_Far", i + 1, thunder(False))


# ============================================================================ distance
def make_distant():
    n = secs(64)

    def highway(m):
        # Tyres and engines blurred together a few kilometres away: low, with the odd truck surfacing.
        bed = shape(noise(m), mul(bp(40, 700, 1), pink)) * slow_curve(m, 0.08, 0.6, 1.0)
        trucks = np.zeros(m)
        for _ in range(int(m / SR / 9)):
            c = rng.integers(0, m)
            w = secs(rng.uniform(3, 8))
            idx = (np.arange(-2 * w, 2 * w) + c) % m
            trucks[idx] += np.exp(-0.5 * (np.arange(-2 * w, 2 * w) / w) ** 2) * rng.uniform(0.3, 1.0)
        truck_noise = shape(noise(m), mul(bp(50, 300, 2), pink)) * trucks
        return norm_rms(bed, -30) + norm_rms(truck_noise, -36)
    write("Distant", "Traffic", 1, loopify(norm_rms(decorrelate(highway, n), -32)))
    # The air of a quiet wood: the faint everything-at-once of leaves, far water and distance.
    air = decorrelate(lambda m: shape(noise(m), mul(bp(30, 2500, 1), pink, lambda f: 1 / (1 + (f / 400) ** 1.0))), n)
    write("Distant", "Forest_Air", 1, loopify(norm_rms(air, -40)))

    # A light plane crossing: a piston engine's drone (fundamental from the prop and cylinders), with the prop beat.
    for i in range(3):
        m = secs(40)
        t = np.arange(m) / SR
        f0 = rng.uniform(78, 105)
        wob = 1 + 0.01 * slow_curve(m, 0.5, -1, 1)
        ph = 2 * np.pi * np.cumsum(f0 * wob) / SR
        tone = sum(np.sin(ph * h + rng.random() * 6) / h ** 0.9 for h in range(1, 18))
        tone *= 1 + 0.25 * np.sin(ph / 2)                                      # prop beat
        buzz = shape(noise(m), bp(150, 1500, 1)) * (1 + np.sin(ph * 3)) * 0.2
        x = shape(norm_rms(tone, -20) + norm_rms(buzz, -30), lp(1200, 1))
        env = np.sin(np.pi * t / t[-1]) ** 0.8
        write("Distant", "Plane", i + 1, fade(norm_peak(x * env, -3), 2, 3))

    # Another range's shots a few kilometres off: a dull thud and the long echo off the woods.
    for i in range(6):
        m = secs(rng.uniform(2.5, 4.0))
        t = np.arange(m) / SR
        thump = shape(np.r_[np.zeros(secs(0.02)), noise(secs(0.02)), np.zeros(m - secs(0.04))], mul(bp(60, 700, 2), pink))
        tail = shape(noise(m), mul(bp(80, 500, 1), pink)) * np.exp(-t / rng.uniform(0.5, 1.0)) * np.minimum(1, t / 0.08)
        x = norm_peak(thump, -3) + norm_peak(tail, -14)
        write("Distant", "Gunfire", i + 1, fade(norm_peak(x, -2), 0.001, 0.4))


# ============================================================================ insects
def chirp_train(n, carrier, pulse_hz, pulses, gap_s, jitter=0.1, width=0.5, start=None, wobble=0.0):
    """Insect song: groups of pulses of a pure-ish carrier, repeating every gap_s seconds.
    jitter drifts the beat (it adds up); wobble moves each chirp off a steady beat without adding up."""
    t = np.arange(n) / SR
    out = np.zeros(n)
    start = rng.uniform(0, gap_s) if start is None else start
    while start < t[-1]:
        off = rng.uniform(-wobble, wobble)
        for p in range(pulses):
            a = start + off + p / pulse_hz
            if a < 0:
                continue
            L = width / pulse_hz
            s0, s1 = secs(a), min(n, secs(a + L))
            if s0 >= n:
                break
            tt = np.arange(s1 - s0) / SR
            out[s0:s1] += np.sin(np.pi * tt / L) ** 2 * np.sin(2 * np.pi * carrier * tt + rng.random() * 6)
        start += gap_s * (1 + rng.uniform(-jitter, jitter))
    return out


def make_insects():
    n = secs(48)
    beat0 = rng.uniform(0, 0.4)   # the tree crickets' shared beat, the same in both ears

    def night(m):
        x = np.zeros(m)
        # Snowy tree crickets: a slow, steady, chorus-synchronised "treet" about 2.5 times a second (at ~24 C).
        # They all keep the chorus's one beat, but each chirp lands a little early or late (a few tens of ms),
        # so the pulse is clear yet never ticks like a machine.
        s0 = beat0
        for _ in range(14):
            x += chirp_train(m, rng.uniform(2700, 2900), rng.uniform(50, 60), rng.integers(7, 10), 0.4, 0.0,
                             start=s0 + rng.uniform(0, 0.03), wobble=0.025) * rng.uniform(0.05, 0.4)
        # Common true katydids: "ka-ty-did" rasps (2-4 pulses), loud and near.
        for _ in range(6):
            x += chirp_train(m, rng.uniform(4200, 5200), 9, rng.integers(2, 5), rng.uniform(0.9, 1.4), 0.15, 0.6) * rng.uniform(0.2, 1.0)
        # Ground crickets: continuous high trills.
        for _ in range(5):
            x += chirp_train(m, rng.uniform(6500, 8000), 30, 30, 1.0, 0.0, 0.6) * rng.uniform(0.02, 0.08)
        return shape(x, hp(1500, 2))
    write("Insects", "Insects_Night", 1, loopify(norm_rms(decorrelate(night, n), -28)))

    def cicadas(m):
        # Dog-day cicadas: a buzz (fast drumming ~ 200 Hz on a ~5 kHz resonance) that swells and fades over 15 s.
        t = np.arange(m) / SR
        x = np.zeros(m)
        for _ in range(7):
            f = rng.uniform(4300, 5600)
            drum = 0.5 + 0.5 * np.sign(np.sin(2 * np.pi * rng.uniform(160, 240) * t))
            buzz = shape(noise(m) * drum, bp(f * 0.9, f * 1.1, 3))
            c = rng.uniform(0, t[-1])
            L = rng.uniform(10, 18)
            env = np.clip(1 - np.abs(((t - c + t[-1] / 2) % t[-1] - t[-1] / 2) / (L / 2)), 0, 1) ** 1.5
            x += norm_rms(buzz, -20) * env * rng.uniform(0.3, 1.0)
        # Annual cicadas' steady background drone, far off.
        x += norm_rms(shape(noise(m), bp(4500, 6500, 2)), -38) * slow_curve(m, 0.05, 0.6, 1.0)
        return shape(x, lp(7500, 3))
    write("Insects", "Insects_Cicada", 1, loopify(norm_rms(decorrelate(cicadas, n), -27)))

    # A fly zipping past, a mosquito at the ear (the game moves them past you, so these are steady buzzes).
    for name, f0, band, count in (("Fly_Pass", 190, (150, 3000), 4), ("Mosquito", 560, (400, 6000), 3)):
        for i in range(count):
            m = secs(rng.uniform(2.0, 3.2))
            fr = f0 * rng.uniform(0.85, 1.15) * (1 + 0.03 * slow_curve(m, 4, -1, 1))
            ph = 2 * np.pi * np.cumsum(fr) / SR
            x = sum(np.sin(ph * h) / h ** 0.7 for h in range(1, 14))
            x = shape(x + 0.1 * noise(m), bp(*band, 1))
            env = slow_curve(m, 3, 0.5, 1.0)
            write("Insects", name, i + 1, fade(norm_peak(x * env, -4), 0.2, 0.4))


# ============================================================================ small life and wings
def leaf_steps(m, hops, spread):
    """Something small moving through dry leaf litter: crunchy bursts."""
    x = np.zeros(m)
    for _ in range(hops):
        c = rng.integers(0, max(1, m - secs(0.2)))
        L = secs(rng.uniform(0.04, 0.12))
        burst = (rng.random(L) < 0.08) * rng.standard_normal(L)
        x[c:c + L] += burst[:len(x[c:c + L])] * rng.uniform(0.3, 1.0)
    return shape(x, mul(bp(700, 9000, 1), lambda f: 1 + 0.5 * np.exp(-((f - 3000) / 1500) ** 2)))


def make_life():
    for i in range(5):
        m = secs(rng.uniform(1.5, 3.0))
        write("Life", "Critter", i + 1, fade(norm_peak(leaf_steps(m, rng.integers(5, 14), 1), -6), 0.01, 0.1))
    # Wings: a startled bird bursting off a branch (fast wingbeats, ~15 Hz, getting softer as it goes).
    for i in range(5):
        m = secs(rng.uniform(1.2, 2.0))
        t = np.arange(m) / SR
        rate = rng.uniform(12, 18) * (1 + 0.15 * slow_curve(m, 6, -1, 1))
        beats = np.maximum(0, np.sin(2 * np.pi * np.cumsum(rate) / SR)) ** 4 * np.exp(-t / rng.uniform(0.5, 0.9))
        x = shape(noise(m) * beats, mul(bp(200, 4000, 1), pink, lp(6000, 2)))
        write("Birds", "Bird_Flush", i + 1, fade(norm_peak(x, -4), 0.002, 0.2))


# ============================================================================ recordings
# Filled in from CC0 Freesound recordings (fetched on the PC; see docs/ASSETS.md). Each entry:
#   (set, name, freesound id, mode, options)
#   mode "loop":  a bed cut from [start, end] seconds and looped seamlessly.
#   mode "calls": separate calls/songs found automatically in [start, end] (or the whole file), up to "max".
RECORDINGS = []
MANIFEST = os.path.join(HERE, "ambience_recordings.json")
if os.path.isfile(MANIFEST):
    with open(MANIFEST) as f:
        RECORDINGS = [tuple(r) for r in json.load(f)["recordings"]]


def load_rec(sid):
    p = os.path.join(SRC, "%s.wav" % sid)
    x, sr = read_float_wav(p)
    if sr != SR:
        x = np.interp(np.arange(int(len(x) * SR / sr)) * sr / SR, np.arange(len(x)), x)
    return x - np.mean(x)


def env_db(x, hop=480, win=960):
    n = max(1, (len(x) - win) // hop + 1)
    idx = np.arange(n)[:, None] * hop + np.arange(win)[None, :]
    return 10 * np.log10(np.mean(x[idx] ** 2, 1) + 1e-12)


def find_calls(x, rise_db=12, min_len=0.12, gap=0.35, pad=0.08, max_len=6.0):
    """Stretches clearly above the background (the calls), merged when closer than `gap`."""
    hop = 480
    e = env_db(x, hop)
    floor = np.percentile(e, 20)
    on = e > floor + rise_db
    runs, i = [], 0
    while i < len(on):
        if on[i]:
            j = i
            while j < len(on) and on[j]:
                j += 1
            runs.append([i, j])
            i = j
        else:
            i += 1
    merged = []
    for a, b in runs:
        if merged and (a - merged[-1][1]) * hop / SR < gap:
            merged[-1][1] = b
        else:
            merged.append([a, b])
    out = []
    for a, b in merged:
        s, t = a * hop / SR - pad, b * hop / SR + pad * 2
        if t - s >= min_len and t - s <= max_len:
            out.append((max(0, s), min(len(x) / SR, t)))
    return out


def make_recordings(only):
    done = set()
    counters = {}
    for entry in RECORDINGS:
        set_name, name, sid, mode, opt = entry
        if only and name not in only:
            continue
        p = os.path.join(SRC, "%s.wav" % sid)
        if not os.path.isfile(p):
            print("missing recording %s for %s" % (p, name))
            continue
        x = load_rec(sid)
        a, b = secs(opt.get("start", 0)), secs(opt.get("end", len(x) / SR))
        x = x[a:b]
        if opt.get("highpass"):
            x = shape(x, hp(opt["highpass"], 2))
        if opt.get("lowpass"):
            x = shape(x, lp(opt["lowpass"], 2))
        idx = counters.get(name, 0)
        if mode == "loop":
            idx += 1
            write(set_name, name, idx, loopify(norm_rms(x, opt.get("rms", -26)), opt.get("xfade", 2.0)))
        else:
            calls = find_calls(x, opt.get("rise", 12), opt.get("min_len", 0.12), opt.get("gap", 0.35), max_len=opt.get("max_len", 6.0))
            for s, t in calls[:opt.get("max", 8)]:
                idx += 1
                y = x[secs(s):secs(t)]
                write(set_name, name, idx, fade(norm_peak(y, opt.get("peak", -3)), 0.02, 0.08))
        counters[name] = idx
        done.add(name)
    return done


# ============================================================================
BUILT = {
    "wind": make_wind, "rain": make_rain, "thunder": make_thunder, "distant": make_distant,
    "insects": make_insects, "life": make_life,
}


def main():
    only = set(sys.argv[1:])
    for key, make in BUILT.items():
        if not only or key in only:
            make()
    # Recordings replace the built sound of the same name: clear the built files first.
    have = {(r[0], r[1]) for r in RECORDINGS if os.path.isfile(os.path.join(SRC, "%s.wav" % r[2]))}
    for set_name, name in have:
        if only and name not in only:
            continue
        d = os.path.join(OUT, set_name)
        for f in os.listdir(d) if os.path.isdir(d) else []:
            if f.startswith("SW_%s_" % name) and f[len(name) + 4:-4].isdigit():
                os.remove(os.path.join(d, f))
    replaced = make_recordings(only)
    if replaced:
        print("recordings used for: %s" % ", ".join(sorted(replaced)))


if __name__ == "__main__":
    main()
