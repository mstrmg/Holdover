"""Builds the bullet impact sounds: what a round sounds like when it hits steel, dirt, leaves, wood, bark, rock, gravel
or paper, and the whine of a ricochet.

Every sound is synthesised from the physics of the hit (a plate's ringing modes, a log's knock, soil and leaves thrown
up and pattering back down, stone chips scattering, a tumbling bullet whining away). When the CC0 Freesound recordings
from fetch_impact_sounds.py are there (decoded to <art>/audio_src/freesound/wav/<id>.wav), short real hits cut from
them are layered on top, which gives the grit and texture that pure synthesis lacks.

Writes <art>/audio/Impacts/SW_Impact_<Set>_NN.wav and SW_Ricochet_NN.wav (48 kHz, 16-bit mono), which
tools/unreal/import_impacts.py imports to /Game/Audio/Impacts. The game picks a variant at random, plays it at the
point of impact, delayed by the distance (sound travels 343 m/s) and pitched by the plate's size.

Run with any Python 3 that has numpy (Blender's bundled one works):
  python -I make_impact_audio.py [--synth-only] [--preview]
--preview also writes waveform/spectrum pictures of every file to <art>/audio/Impacts/preview/.
"""
import glob
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from impact_sources import SOURCES  # noqa: E402
from sndlib import read_wav, write_wav16, env_db, png  # noqa: E402

SR = 48000
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
SRC = os.path.join(ART, "audio_src", "freesound")
OUT = os.path.join(ART, "audio", "Impacts")
rng = np.random.default_rng(4471)


# ---------------------------------------------------------------- tools
def n_of(sec):
    return max(1, int(sec * SR))


def t_axis(sec):
    return np.arange(n_of(sec)) / SR


def fft_filter(x, gain):
    n = len(x)
    size = 1 << int(math.ceil(math.log2(max(2, n) * 2)))
    X = np.fft.rfft(x, size)
    f = np.fft.rfftfreq(size, 1 / SR)
    return np.fft.irfft(X * gain(f), size)[:n]


def lowpass(x, fc, order=2):
    return fft_filter(x, lambda f: 1 / np.sqrt(1 + (f / fc) ** (2 * order)))


def highpass(x, fc, order=2):
    return fft_filter(x, lambda f: 1 / np.sqrt(1 + (fc / np.maximum(f, 1e-3)) ** (2 * order)))


def bandpass(x, lo, hi, order=2):
    return highpass(lowpass(x, hi, order), lo, order)


def noise(sec):
    return rng.standard_normal(n_of(sec))


def env(sec, attack, decay, hold=0.0):
    """Fast rise, exponential fall (decay = time to drop 60 dB)."""
    t = t_axis(sec)
    a = np.clip(t / max(attack, 1e-5), 0, 1)
    d = np.where(t < attack + hold, 1.0, np.exp(-6.9 * (t - attack - hold) / max(decay, 1e-4)))
    return a * d


def place(dst, src, at, gain=1.0):
    i = int(at * SR)
    if i >= len(dst):
        return dst
    m = min(len(src), len(dst) - i)
    dst[i:i + m] += src[:m] * gain
    return dst


def mix(*xs):
    """Adds sounds of different lengths (all start together)."""
    y = np.zeros(max(len(x) for x in xs))
    for x in xs:
        y[:len(x)] += x
    return y


def norm(x, peak_db):
    return x * (10 ** (peak_db / 20) / (np.max(np.abs(x)) + 1e-12))


def fade(x, fin=0.0005, fout=0.03):
    x = x.copy()
    a = min(len(x), n_of(fin)); x[:a] *= np.linspace(0, 1, a)
    b = min(len(x), n_of(fout)); x[len(x) - b:] *= np.linspace(1, 0, b) ** 2
    return x


def trim(x, rel_db=-60.0):
    """Cuts the silent end (below rel_db of the peak), keeping a short fade."""
    e = np.abs(x); pk = e.max() + 1e-12
    on = np.nonzero(e > pk * 10 ** (rel_db / 20))[0]
    if len(on) == 0:
        return x
    return fade(x[:min(len(x), on[-1] + n_of(0.02))])


def modes(sec, freqs, decays, amps, phase_rand=True):
    """A struck body ringing: a sum of decaying sine modes."""
    t = t_axis(sec)
    y = np.zeros_like(t)
    for f, d, a in zip(freqs, decays, amps):
        if f >= SR * 0.45:
            continue
        ph = rng.uniform(0, 2 * np.pi) if phase_rand else 0.0
        y += a * np.sin(2 * np.pi * f * t + ph) * np.exp(-6.9 * t / d)
    return y


def click(dur, lo, hi, decay=None):
    """A sharp broadband tick (contact, crack)."""
    d = decay or dur * 0.4
    return bandpass(noise(dur), lo, hi) * env(dur, 0.00005, d)


def grains(sec, count, t0, t1, make, spread_pow=1.0, gain_fall=1.0):
    """Many small sounds scattered in time: falling soil, pebbles, leaves. Later ones get quieter."""
    y = np.zeros(n_of(sec))
    for _ in range(count):
        u = rng.uniform(0, 1) ** spread_pow
        at = t0 + (t1 - t0) * u
        g = rng.uniform(0.3, 1.0) * (1.0 - 0.8 * u) ** gain_fall
        place(y, make(), at, g)
    return y


# ---------------------------------------------------------------- synthesis per surface
def steel(i, rifle):
    """A painted steel plate (30 x 45 cm, 10 mm, hung on chains) struck by a bullet: a hard splat of lead, then the
    plate ringing in its bending modes (bright ping over a rounder 'bong'), the chains clinking and the stand knocking."""
    sec = 2.4 if rifle else 1.9
    # Bending modes of a free rectangular plate: f ~ (m/a)^2 + (n/b)^2, lowest about 450-520 Hz for this size.
    a, b = 0.30, 0.45
    base = rng.uniform(440, 520) / ((1 / a) ** 2 + (1 / b) ** 2)
    fs, ds, amps = [], [], []
    # Where the bullet hits decides which modes it excites (nodes stay quiet).
    hx, hy = rng.uniform(0.25, 0.75), rng.uniform(0.25, 0.75)
    for m in range(1, 9):
        for n in range(1, 9):
            f = base * ((m / a) ** 2 + (n / b) ** 2) * rng.uniform(0.985, 1.015)
            if f > 14000:
                continue
            shape = abs(math.sin(m * math.pi * hx) * math.sin(n * math.pi * hy))
            # A bullet is a very short knock: it drives the high modes nearly as hard as the low ones.
            drive = (f / 600.0) ** (0.15 if rifle else -0.05)
            fs.append(f)
            ds.append(rng.uniform(0.9, 1.5) * (1100.0 / f) ** 0.55 * (1.6 if rifle else 1.3))
            amps.append(shape * drive * rng.uniform(0.6, 1.0))
    ring = modes(sec, fs, ds, amps)
    ring = highpass(ring, 250)
    # The splat: lead flattening on the face, a few milliseconds of hard broadband noise.
    splat = click(0.012 if rifle else 0.008, 900, 16000, 0.006 if rifle else 0.0035)
    crack = click(0.002, 3000, 20000, 0.0008)
    # The plate swinging back on its chains: a dull knock and two or three chain clinks.
    knock = lowpass(noise(0.08), 260) * env(0.08, 0.002, 0.05)
    y = np.zeros(n_of(sec))
    place(y, ring, 0.0, 1.0)
    place(y, splat, 0.0, 2.6 * np.max(np.abs(ring)) / (np.max(np.abs(splat)) + 1e-9) * (1.2 if rifle else 0.9))
    place(y, crack, 0.0, 0.8 * np.max(np.abs(ring)) / (np.max(np.abs(crack)) + 1e-9))
    place(y, knock, rng.uniform(0.004, 0.01), 0.25 * np.max(np.abs(ring)) / (np.max(np.abs(knock)) + 1e-9))
    for _ in range(rng.integers(2, 4)):
        c = modes(0.15, [rng.uniform(2800, 5200), rng.uniform(6000, 9000)], [0.05, 0.03], [1, 0.6]) * env(0.15, 0.0002, 0.06)
        place(y, c, rng.uniform(0.12, 0.45), rng.uniform(0.03, 0.07) * np.max(np.abs(ring)) / (np.max(np.abs(c)) + 1e-9))
    return y


def wood(i, bark):
    """A bullet into wood: a sharp crack of fibres, the knock of the post or trunk (short-lived wooden modes; a living
    trunk is so heavy and damp that it only thuds), splinters and bark chips pattering down."""
    sec = 0.7
    if bark:
        f0 = rng.uniform(150, 230)
        body = lowpass(noise(0.2), 420) * env(0.2, 0.0008, rng.uniform(0.07, 0.1))
        ringing = modes(0.25, [f0 * 2.1, f0 * 4.3, f0 * 7.9], [0.05, 0.03, 0.02], [0.5, 0.3, 0.15])
        crunch = bandpass(noise(0.03), 900, 5000) * env(0.03, 0.0002, 0.018)
        crack = click(0.004, 1500, 12000, 0.0015)
        layers = [(body, 1.0), (ringing, 0.45), (crunch, 0.6), (crack, 0.5)]
    else:
        # A 4x4 post or target leg: beam modes 1 : 2.76 : 5.40 : 8.93, damped quickly.
        f0 = rng.uniform(330, 460)
        ringing = modes(0.3, [f0, f0 * 2.76, f0 * 5.40, f0 * 8.93, f0 * 13.3],
                        [0.11, 0.07, 0.045, 0.03, 0.02], [1.0, 0.7, 0.45, 0.3, 0.2])
        body = lowpass(noise(0.08), 700) * env(0.08, 0.0005, 0.035)
        crack = click(0.005, 1800, 14000, 0.0018)
        layers = [(ringing, 1.0), (body, 0.6), (crack, 0.9)]
    y = np.zeros(n_of(sec))
    for s, g in layers:
        place(y, s, 0.0, g / (np.max(np.abs(s)) + 1e-9))
    # Splinters and chips landing: small dry ticks.
    tick = lambda: click(rng.uniform(0.003, 0.008), 1500, 7000)
    place(y, grains(0.6, int(rng.integers(4, 9)), 0.08, 0.55, tick, 0.8), 0.0, 0.07)
    return y


def dirt(i):
    """A bullet into soil: a short hard 'phut' as the round punches in, the low thump of the earth taking the blow,
    then soil and grit thrown up pattering back down for half a second."""
    sec = 1.0
    thump = lowpass(noise(0.15), rng.uniform(180, 260), 3) * env(0.15, 0.0015, rng.uniform(0.05, 0.08))
    phut = bandpass(noise(0.03), 500, 3500) * env(0.03, 0.0003, 0.012)
    snap = click(0.002, 2000, 12000, 0.0007)
    y = np.zeros(n_of(sec))
    place(y, thump, 0.0, 1.0 / (np.max(np.abs(thump)) + 1e-9))
    place(y, phut, 0.0, 0.7 / (np.max(np.abs(phut)) + 1e-9))
    place(y, snap, 0.0, 0.35 / (np.max(np.abs(snap)) + 1e-9))
    crumb = lambda: lowpass(click(rng.uniform(0.004, 0.012), 300, 4000), 3000)
    fall = grains(sec, int(rng.integers(30, 60)), 0.12, 0.75, crumb, 1.4)
    place(y, fall, 0.0, 0.08 / (np.max(np.abs(fall)) + 1e-9))
    hiss = lowpass(noise(0.5), 2500) * env(0.5, 0.05, 0.4) * 0.025
    place(y, hiss, 0.08)
    return y


def litter(i):
    """A bullet into the forest floor's dry leaves over soil: the soil thump under a bright crunch of leaves, then
    leaves and bits rustling down."""
    y = dirt(i) * 0.8
    sec = len(y) / SR
    def crackle():
        d = rng.uniform(0.002, 0.006)
        return bandpass(noise(d), 1800, 9000) * env(d, 0.0002, d * 0.5)
    burst = grains(0.12, 70, 0.0, 0.1, crackle, 1.8)
    place(y, burst, 0.0, 0.9 / (np.max(np.abs(burst)) + 1e-9))
    rustle = grains(sec, 140, 0.1, 0.7, crackle, 1.6)
    place(y, rustle, 0.0, 0.12 / (np.max(np.abs(rustle)) + 1e-9))
    return y


def rock(i):
    """A bullet on rock: a hard crack and a short stony ring, chips skittering away."""
    sec = 0.8
    crack = click(0.006, 1200, 18000, 0.0022)
    f0 = rng.uniform(1800, 2800)
    ringing = modes(0.12, [f0, f0 * 1.63, f0 * 2.41, f0 * 3.1], [0.035, 0.025, 0.018, 0.012], [1, 0.7, 0.5, 0.35])
    thud = lowpass(noise(0.06), 400) * env(0.06, 0.0005, 0.025)
    y = np.zeros(n_of(sec))
    place(y, crack, 0.0, 1.0 / (np.max(np.abs(crack)) + 1e-9))
    place(y, ringing, 0.0, 0.5 / (np.max(np.abs(ringing)) + 1e-9))
    place(y, thud, 0.0, 0.4 / (np.max(np.abs(thud)) + 1e-9))
    chip = lambda: mix(modes(0.02, [rng.uniform(3000, 7000)], [0.012], [1]), click(0.003, 2000, 12000))
    place(y, grains(sec, int(rng.integers(5, 10)), 0.05, 0.6, chip, 1.2), 0.0, 0.06)
    return y


def gravel(i):
    """A bullet into gravel: a crack and a spray of pebbles clattering on each other."""
    y = rock(i) * 0.8
    sec = len(y) / SR
    pebble = lambda: mix(modes(0.015, [rng.uniform(2500, 6000), rng.uniform(6000, 10000)], [0.008, 0.005], [1, 0.5]),
                         click(0.002, 1500, 10000))
    spray = grains(sec, int(rng.integers(40, 70)), 0.01, 0.6, pebble, 1.6)
    place(y, spray, 0.0, 0.16 / (np.max(np.abs(spray)) + 1e-9))
    return y


def paper(i):
    """A bullet through a paper target on cardboard: a crisp 'pap' of the paper bursting, the cardboard's short
    hollow knock and the sheet fluttering for a moment."""
    sec = 0.35
    pap = highpass(noise(0.004), 900) * env(0.004, 0.00005, 0.0018)
    # Cardboard is a dead, damped board: the knock is gone in a few hundredths of a second, not a ring.
    knock = modes(0.04, [rng.uniform(180, 260), rng.uniform(420, 560), rng.uniform(900, 1200)],
                  [0.009, 0.006, 0.004], [1, 0.5, 0.2]) * (1 + 0.6 * lowpass(noise(0.04), 900))
    rattle_t = t_axis(0.12)
    rattle = bandpass(noise(0.12), 1500, 7000) * env(0.12, 0.002, 0.08) * (0.6 + 0.4 * np.sin(2 * np.pi * rng.uniform(25, 45) * rattle_t))
    y = np.zeros(n_of(sec))
    place(y, pap, 0.0, 1.0 / (np.max(np.abs(pap)) + 1e-9))
    place(y, knock, 0.0005, 0.12 / (np.max(np.abs(knock)) + 1e-9))
    place(y, rattle, 0.004, 0.12 / (np.max(np.abs(rattle)) + 1e-9))
    return y


def ricochet(i):
    """A bullet glancing off and whining away: the deformed, tumbling slug sings a falling tone (it slows and moves
    away), warbling at its tumble rate, with air hiss, after the click of the glance."""
    sec = rng.uniform(0.55, 0.95)
    t = t_axis(sec)
    f_start = rng.uniform(2600, 4400)
    f_end = f_start * rng.uniform(0.45, 0.65)
    curve = rng.uniform(1.2, 2.2)
    f = f_end + (f_start - f_end) * (1 - t / sec) ** curve
    # The tumble slows as the slug loses speed, so the warble drifts rather than beating like a siren.
    tumble = rng.uniform(35, 80) * (1 - 0.4 * t / sec)
    tphase = 2 * np.pi * np.cumsum(tumble) / SR + rng.uniform(0, 6)
    f = f * (1 + 0.012 * np.sin(tphase))
    ph = 2 * np.pi * np.cumsum(f) / SR
    tone = np.sin(ph) + 0.35 * np.sin(2 * ph + 0.7) + 0.12 * np.sin(3 * ph + 1.9)
    am = 0.78 + 0.22 * np.sin(tphase) * (0.6 + 0.4 * rng.standard_normal(len(t)).cumsum() / np.sqrt(len(t)))
    shape = np.clip(t / 0.02, 0, 1) * np.exp(-4.2 * t / sec)
    hiss = bandpass(noise(sec), 1500, 9000) * 0.25
    y = (tone * am + hiss * am) * shape
    y = lowpass(y, 9000)
    place(y, click(0.003, 2000, 16000, 0.001), 0.0, 1.2 * np.max(np.abs(y)) / 1.0)
    return y


# ---------------------------------------------------------------- recordings
def load_rec(sid):
    p = os.path.join(SRC, "wav", "%d.wav" % sid)
    if not os.path.exists(p):
        return None
    x, sr = read_wav(p)
    if sr != SR:
        x = np.interp(np.arange(int(len(x) * SR / sr)) * sr / SR, np.arange(len(x)), x)
    return x - np.mean(x)


def hits_in(x, maxlen, rel=-30.0, gap=0.12, minlen=0.02):
    """Separate hits in a take: each starts at a sharp rise and runs until quiet; the strongest first."""
    hop = 96
    e = env_db(x, hop, hop * 2)
    if len(e) < 4:
        return []
    pk = e.max()
    loud = e > pk + rel
    out = []
    i = 0
    while i < len(e):
        if loud[i]:
            j = i; q = 0
            while j < len(e) and q * hop / SR < gap:
                q = 0 if loud[j] else q + 1
                j += 1
            s, t = i * hop, (j - q) * hop + hop * 2
            if (t - s) / SR >= minlen:
                seg = x[max(0, s - n_of(0.002)):min(len(x), s + n_of(maxlen))].copy()
                out.append((float(e[i:j].max()), seg))
            i = j
        else:
            i += 1
    out.sort(key=lambda p: -p[0])
    return [fade(s, 0.0008, min(0.08, len(s) / SR * 0.3)) for _, s in out[:12]]


REC_CLIP = {"Steel": 1.2, "Dirt": 0.6, "Litter": 0.7, "Wood": 0.5, "Rock": 0.5, "Gravel": 0.6, "Paper": 0.3,
            "Ricochet": 1.0}
# How much of the result is the real recording (the rest synthesis).
REC_MIX = {"Steel": 0.45, "Dirt": 0.55, "Litter": 0.6, "Wood": 0.5, "Rock": 0.5, "Gravel": 0.55, "Paper": 0.35,
           "Ricochet": 0.4}
# After its first 15 ms each recorded hit dies away with this time constant (seconds), so a take that carries on
# (footsteps in leaves, a rattle, the next hit) can't hold the sound up at full level. None = left as recorded.
REC_DECAY = {"Steel": None, "Dirt": 0.16, "Litter": 0.14, "Wood": 0.25, "Rock": 0.22, "Gravel": 0.2, "Paper": 0.05,
             "Ricochet": 0.3}


def decay_tail(x, tau):
    if tau is None:
        return x
    e = np.abs(x)
    on = int(np.argmax(e > e.max() * 0.25))
    t = np.maximum(0.0, (np.arange(len(x)) - on - n_of(0.015)) / SR)
    return x * np.exp(-t / tau)


def recorded_hits(key):
    clips = []
    for sid in SOURCES.get(key, []):
        x = load_rec(sid)
        if x is None:
            continue
        for c in hits_in(x, REC_CLIP[key]):
            clips.append((sid, decay_tail(highpass(c, 60), REC_DECAY[key])))
    return clips


def layer(synth, rec, mix):
    """Synthesis and a recorded hit lined up on their first transient, mixed by loudness."""
    def onset(x):
        e = np.abs(x); return int(np.argmax(e > e.max() * 0.25))
    a, b = onset(synth), onset(rec)
    rec = rec[max(0, b - a):]
    n = max(len(synth), len(rec))
    s = np.pad(synth, (0, n - len(synth))); r = np.pad(rec, (0, n - len(rec)))
    rs = np.sqrt(np.mean(s[:n_of(0.15)] ** 2)) + 1e-9
    rr = np.sqrt(np.mean(r[:n_of(0.15)] ** 2)) + 1e-9
    return (1 - mix) * s / rs + mix * r / rr


# ---------------------------------------------------------------- sets
SETS = [
    # file prefix, recordings key, maker, count, peak dB
    ("Impact_Steel", "Steel", lambda i: steel(i, False), 8, -1.0),
    ("Impact_SteelRifle", "Steel", lambda i: steel(i, True), 6, -0.5),
    ("Impact_Wood", "Wood", lambda i: wood(i, False), 6, -2.0),
    ("Impact_Bark", "Wood", lambda i: wood(i, True), 6, -3.0),
    ("Impact_Dirt", "Dirt", dirt, 8, -3.0),
    ("Impact_Litter", "Litter", litter, 8, -3.0),
    ("Impact_Rock", "Rock", rock, 6, -2.0),
    ("Impact_Gravel", "Gravel", gravel, 6, -3.0),
    ("Impact_Paper", "Paper", paper, 6, -6.0),
    ("Ricochet", "Ricochet", ricochet, 8, -2.0),
]


def preview(path, x):
    """A picture of the sound: waveform (dB) on top, spectrogram (0-16 kHz, log) below."""
    W, H1, H2 = 900, 90, 160
    img = np.full((H1 + H2, W, 3), 255, np.uint8)
    cols = np.linspace(0, len(x), W + 1).astype(int)
    for c in range(W):
        seg = x[cols[c]:max(cols[c] + 1, cols[c + 1])]
        a = np.clip((20 * np.log10(np.max(np.abs(seg)) + 1e-9) + 60) / 60, 0, 1)
        h = int(a * (H1 - 6) / 2)
        img[H1 // 2 - h:H1 // 2 + h + 1, c] = (40, 40, 40)
    win = 1024
    hopn = max(1, (len(x) - win) // W)
    spec = np.zeros((H2, W))
    fbins = np.fft.rfftfreq(win, 1 / SR)
    edges = np.geomspace(60, 16000, H2 + 1)
    for c in range(W):
        s = x[c * hopn:c * hopn + win]
        if len(s) < win:
            s = np.pad(s, (0, win - len(s)))
        m = np.abs(np.fft.rfft(s * np.hanning(win)))
        for r in range(H2):
            sel = (fbins >= edges[r]) & (fbins < edges[r + 1])
            spec[H2 - 1 - r, c] = m[sel].max() if sel.any() else m[np.argmin(np.abs(fbins - edges[r]))]
    sdb = 20 * np.log10(spec + 1e-9)
    sdb = np.clip((sdb - (sdb.max() - 70)) / 70, 0, 1)
    img[H1:, :, 0] = (sdb * 255).astype(np.uint8)
    img[H1:, :, 1] = (sdb ** 2 * 230).astype(np.uint8)
    img[H1:, :, 2] = (sdb ** 4 * 120 + 30).astype(np.uint8)
    for k in range(int(len(x) / SR * 10) + 1):
        c = int(k * 0.1 * SR / len(x) * W)
        if c < W:
            img[0:8 if k % 10 else 16, c] = (0, 0, 220)
    png(path, img)


def main():
    synth_only = "--synth-only" in sys.argv
    want_preview = "--preview" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    if want_preview:
        os.makedirs(os.path.join(OUT, "preview"), exist_ok=True)
    used = set()
    rec_cache = {}
    for prefix, key, make, count, peak in SETS:
        for old in glob.glob(os.path.join(OUT, "SW_%s_[0-9][0-9].wav" % prefix)):
            os.remove(old)
        if key not in rec_cache:
            rec_cache[key] = [] if synth_only else recorded_hits(key)
        recs = rec_cache[key]
        for i in range(count):
            y = make(i)
            if recs:
                sid, r = recs[(i * 3 + (1 if "Rifle" in prefix or "Bark" in prefix or "Litter" in prefix else 0)) % len(recs)]
                if "Rifle" in prefix:
                    r = r * 1.0 + 0.4 * highpass(r, 3000)
                if "Bark" in prefix:
                    r = lowpass(r, 2800)
                y = layer(y, r, REC_MIX[key])
                used.add(sid)
            y = highpass(y, 35)
            y = trim(norm(y, peak))
            y = fade(y, 0.0005, min(0.1, len(y) / SR * 0.25))  # a long last fade: no click where the take is cut
            y = norm(y, peak + rng.uniform(-1.0, 0.0))
            name = "SW_%s_%02d" % (prefix, i + 1)
            write_wav16(os.path.join(OUT, name + ".wav"), y)
            if want_preview and i < 2:
                preview(os.path.join(OUT, "preview", name + ".png"), y)
        print("%-20s %d files%s" % (prefix, count, (" (+%d real hits)" % len(recs)) if recs else " (synthesis only)"))

    manifest = os.path.join(SRC, "impacts_manifest.json")
    if used and os.path.exists(manifest):
        with open(manifest, encoding="utf-8") as f:
            info = json.load(f)
        print("\ndocs/ASSETS.md rows (recordings actually used):")
        for sid in sorted(used):
            m = info.get(str(sid))
            if m:
                print("| %s by %s (Freesound %d) | %s | %s | Bullet impacts (layered by `tools/audio/make_impact_audio.py`) |"
                      % (m["title"], m["author"], sid, m["page"], m["licence"]))


if __name__ == "__main__":
    main()
