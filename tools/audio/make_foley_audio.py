"""Builds every gun sound except the shots (handling, brass, mags, rounds) from real recordings.

Sources: CC0 recordings from Freesound (ids and cuts below; licenses in docs/ASSETS.md), fetched by
fetch_freesound.py into <art>/audio_src/freesound/<id>.mp3 and decoded to 48 kHz mono WAV by decode_mp3_blender.py.
Writes the same file names the synthesized set used (tools/audio/gen_gun_audio.py), so nothing in the game changes:
  <art>/audio/Guns/<GunId>/SW_<GunId>_<Name>_NN.wav   (handling: racking, bolts, mags, safeties, dry fire, holster)
  <art>/audio/Brass/SW_<Brass_Pistol|Brass_Rifle|Mag|Round>_<Hard|Soft|Wood|Metal>_NN.wav
Shots, echo tails and the action noise inside a shot (Shot/Tail/Mech) stay synthesized.
Run with any Python that has numpy (Blender's bundled one works):
  python -I make_foley_audio.py
then import with tools/unreal/import_fx.py.
"""
import os, sys, glob, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sndlib import read_wav, write_wav16, onsets, env_db

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
SRC = os.path.join(ART, "audio_src", "freesound", "wav")
OUT = os.path.join(ART, "audio")
rng = np.random.default_rng(7)
_cache = {}


def src(sid):
    if sid not in _cache:
        x, sr = read_wav(os.path.join(SRC, "%d.wav" % sid))
        assert sr == SR, sr
        x = x - np.mean(x)
        _cache[sid] = x
    return _cache[sid]


def cut(sid, t0, t1):
    x = src(sid)
    return x[int(t0 * SR):int(t1 * SR)].copy()


def db(x):
    return 20 * np.log10(np.max(np.abs(x)) + 1e-12)


def highpass(x, fc):
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (fc / np.maximum(f, 1)) ** 4)
    return np.fft.irfft(X, len(x))


def lowpass(x, fc, order=4):
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (f / fc) ** (2 * order))
    return np.fft.irfft(X, len(x))


def pitch(x, ratio):
    """Plays the clip faster (ratio > 1: higher and shorter)."""
    if abs(ratio - 1) < 1e-4:
        return x
    n = int(len(x) / ratio)
    return np.interp(np.arange(n) * ratio, np.arange(len(x)), x)


def tidy(x, rel=-42.0, pre=0.004, maxlen=None, tail=0.06):
    """Trims silence before the first sound, fades in and out, cuts long room tails."""
    e = np.abs(x); pk = e.max() + 1e-12
    on = np.nonzero(e > pk * 10 ** (rel / 20))[0]
    if len(on) == 0:
        return x
    a = max(0, on[0] - int(pre * SR)); b = on[-1] + int(0.02 * SR)
    y = x[a:b].copy()
    if maxlen and len(y) > maxlen * SR:
        y = y[:int(maxlen * SR)]
    fi = min(len(y), int(0.002 * SR)); y[:fi] *= np.linspace(0, 1, fi)
    fo = min(len(y), int(tail * SR)); y[len(y) - fo:] *= np.linspace(1, 0, fo) ** 2
    return y


def norm(x, peak_db):
    return x * (10 ** (peak_db / 20) / (np.max(np.abs(x)) + 1e-12))


def biggest_onset(x, after=0.08):
    """Time of the strongest transient after `after` seconds (the slam of a slide or bolt going home)."""
    best = None
    for t, lvl in onsets(x, SR, jump=10, thresh_rel=-30):
        if t >= after and (best is None or lvl > best[1]):
            best = (t, lvl)
    if best is None:
        e = env_db(x, 48, 96); i = int(np.argmax(e[int(after * 1000):])) + int(after * 1000)
        return i * 48 / SR
    return best[0]


def split_rack(sid, t0, t1, after=0.1):
    """One rack (pull back, let go) -> (back stroke, forward slam, the stop hit at the rear)."""
    x = cut(sid, t0, t1)
    t = biggest_onset(x, after)
    k = int(max(0.0, t - 0.006) * SR)
    back, fwd = x[:k].copy(), x[k:].copy()
    stop = back[max(0, len(back) - int(0.14 * SR)):].copy()
    return back, fwd, stop, db(x)


def clusters(sid, t0=0.0, t1=None, gap=0.18, rel=-38.0, minlen=0.04):
    """Separate drops in a take: runs of sound split by at least `gap` seconds of quiet."""
    x = src(sid); x = x[int(t0 * SR):int((t1 or len(x) / SR) * SR)]
    hop = 96; e = env_db(x, hop, hop * 2); pk = e.max()
    loud = e > pk + rel
    out = []; i = 0; n = len(e)
    while i < n:
        if loud[i]:
            j = i; q = 0
            while j < n and q * hop / SR < gap:
                q = 0 if loud[j] else q + 1
                j += 1
            s, t = i * hop, (j - q) * hop + hop * 2
            if (t - s) / SR >= minlen:
                out.append(x[max(0, s - int(0.004 * SR)):t].copy())
            i = j
        else:
            i += 1
    return out


def variants(clips, n, peak_db, spread=0.04, maxlen=None, tail=0.06, refs=None):
    """n files from the clips: cycles through them, each copy a little higher or lower and louder or softer.
    Each clip is brought to peak_db, or, with refs (the peak in dB of the whole take each clip was cut from), the
    take's loudest moment is: a quiet part of a take (the slide's back stroke before the slam) stays that much quieter."""
    out = []
    for i in range(n):
        k = i % len(clips); c = clips[k]
        r = 1.0 if i < len(clips) else 1.0 + rng.uniform(-spread, spread)
        g = 0.0 if i < len(clips) else rng.uniform(-1.5, 0.0)
        y = tidy(pitch(highpass(c, 70), r), maxlen=maxlen, tail=tail)
        if refs is None:
            y = norm(y, peak_db + g)
        else:
            y = y * 10 ** ((peak_db + g - refs[k]) / 20)
            if db(y) > -0.5:
                y = norm(y, -0.5)
        out.append(y)
    return out


def save(folder, prefix, clips):
    os.makedirs(folder, exist_ok=True)
    for old in glob.glob(os.path.join(folder, "SW_%s_[0-9][0-9].wav" % prefix)):
        os.remove(old)
    for i, c in enumerate(clips):
        write_wav16(os.path.join(folder, "SW_%s_%02d.wav" % (prefix, i + 1)), c)
    print("%-34s %d files, %.2f-%.2f s" % (prefix, len(clips), min(len(c) for c in clips) / SR, max(len(c) for c in clips) / SR))


def surface_set(hard_clips, n, base_peak):
    """Hard (concrete, gravel) from the recordings; the other surfaces made from them."""
    hard = [tidy(highpass(c, 90), maxlen=0.9, tail=0.12) for c in hard_clips]
    first = lambda c: c[:int(0.09 * SR)] if len(c) > 0.09 * SR else c
    pad = lambda a, b: a + np.pad(b, (0, max(0, len(a) - len(b))))[:len(a)]
    sets = {
        # Dirt, grass and leaves: one dull thud, no bounces ringing on.
        "Soft": [tidy(lowpass(first(c), 900, 3) * np.linspace(1, 0.2, len(first(c))), tail=0.04) for c in hard],
        "Hard": hard,
        # Wood: duller, shorter ring, a hollow low knock under it.
        "Wood": [tidy(pad(lowpass(c, 3800, 2), 0.6 * lowpass(first(c), 600, 2)), maxlen=0.5, tail=0.1) for c in hard],
        # Steel or brass underfoot: brighter and ringing longer.
        "Metal": [tidy(pitch(c, 1.12) + 0.5 * highpass(pitch(c, 1.12), 3000), maxlen=0.9, tail=0.2) for c in hard],
    }
    lift = {"Soft": -7.0, "Hard": 0.0, "Wood": 0.0, "Metal": 0.0}
    return {k: variants(v, n, base_peak + lift[k]) for k, v in sets.items()}


def main():
    G = os.path.join(OUT, "Guns")
    # ---------------------------------------------------------------- pistols
    # Glock 19 slide cocking (393734, jackthemurray) and a Browning Hi-Power cocked 5x (674744, seroutonin).
    glock = [split_rack(393734, a, b) for a, b in [(0.0, 0.885), (3.42, 4.315), (6.855, 8.15), (10.28, 11.615), (20.565, 21.435)]]
    hipower = [split_rack(674744, a, b) for a, b in [(0.03, 0.635), (1.805, 2.44), (3.79, 4.44), (5.425, 5.86), (6.635, 7.055)]]
    mag_out = [cut(854460, a, b) for a, b in [(0.25, 0.55), (3.48, 3.72), (6.38, 6.62)]]
    mag_in = [cut(854460, a, b) for a, b in [(1.70, 2.20), (4.76, 5.05), (7.98, 8.32)]]
    mag_tap = [m[int(max(0, biggest_onset(m, 0.0) - 0.005) * SR):] for m in mag_in]
    safety = [cut(589843, a, b) for a, b in [(0.10, 0.60), (1.85, 2.28), (3.55, 4.09), (5.07, 5.49)]]
    dry_pistol = [cut(171211, 1.25, 1.50)]
    holster = cut(755986, 0.0, 7.76)
    draw = [holster[int(a * SR):int(b * SR)] for a, b in [(0.70, 1.45), (4.50, 5.50)]]
    holst = [holster[int(a * SR):int(b * SR)] for a, b in [(2.15, 3.40), (1.05, 1.60)]]
    pouch = [cut(736382, 0.0, 0.72)]

    for gun, racks, other in (("Pistol_M9", glock, hipower), ("Pistol_1911", hipower, glock), ("Pistol_G17", glock, glock)):
        d = os.path.join(G, gun)
        save(d, gun + "_SlideBack", variants([r[0] for r in racks], 4, -3.0, maxlen=0.6, refs=[r[3] for r in racks]))
        save(d, gun + "_SlideForward", variants([r[1] for r in racks], 4, -1.0, maxlen=0.55, tail=0.15))
        save(d, gun + "_SlideLock", variants([r[2] for r in racks], 4, -4.0, maxlen=0.2, tail=0.05, refs=[r[3] for r in racks]))
        save(d, gun + "_SlideSeat", variants([r[1] for r in other], 4, -2.0, maxlen=0.5, tail=0.15))
        save(d, gun + "_MagRelease", variants(mag_out, 4, -6.0, maxlen=0.35))
        save(d, gun + "_MagIn", variants(mag_in, 4, -4.0, maxlen=0.5))
        save(d, gun + "_MagTap", variants(mag_tap, 4, -5.0, maxlen=0.3))
        save(d, gun + "_MagBump", variants(mag_tap, 4, -9.0, maxlen=0.25))
        save(d, gun + "_SafetyClick", variants(safety, 4, -8.0, maxlen=0.25, tail=0.04))
        save(d, gun + "_DryFire", variants(dry_pistol, 4, -7.0, spread=0.05, maxlen=0.25))
        save(d, gun + "_MagPouch", variants(pouch, 4, -8.0, spread=0.06, maxlen=0.6))
        save(d, gun + "_Draw", variants(draw, 4, -8.0, maxlen=0.9))
        save(d, gun + "_Holster", variants(holst, 4, -8.0, maxlen=0.9))
        if gun == "Pistol_M9":
            save(d, gun + "_Decock", variants([pitch(c, 0.9) for c in dry_pistol], 4, -9.0, maxlen=0.3))

    # ---------------------------------------------------------------- rifles
    # AK-47 cocked 3x (675008), AK unloaded and reloaded (674742), an M16 cocked (133814, maurosama),
    # an M16 reloaded empty with the bolt released (725397), a rifle dry fired (725402).
    ak = [split_rack(675008, a, b, after=0.15) for a, b in [(0.085, 0.975), (2.165, 3.315), (4.39, 5.29)]]
    m16_take = cut(133814, 0.05, 2.3)
    m16 = [(cut(133814, 0.05, 0.98), cut(133814, 1.15, 2.3), cut(133814, 0.84, 0.98), db(m16_take))]
    m16_release = [cut(725397, 3.55, 4.05)]
    ak_out = [cut(674742, 0.0, 0.72)]
    ak_in = [cut(674742, 0.80, 1.55)]
    ar_out = [cut(725397, 0.10, 0.80)]
    ar_in = [cut(725397, 2.10, 2.75)]
    dry_rifle = [cut(725402, 0.0, 0.40)]
    for gun, slow in (("Rifle_AK", 1.0), ("Rifle_FAL", 0.9), ("Rifle_M16", 1.0), ("Carbine_AR", 1.03)):
        d = os.path.join(G, gun)
        is_ar = gun in ("Rifle_M16", "Carbine_AR")
        racks = m16 if is_ar else ak
        fwd = [r[1] for r in racks] + (m16_release if is_ar else [])
        out_, in_ = (ar_out, ar_in) if is_ar else (ak_out, ak_in)
        tap = [m[int(max(0, biggest_onset(m, 0.0) - 0.005) * SR):] for m in in_]
        p = lambda cl: [pitch(c, slow) for c in cl]
        save(d, gun + "_ChargeBack", variants(p([r[0] for r in racks]), 4, -3.0, maxlen=0.9, refs=[r[3] for r in racks]))
        save(d, gun + "_BoltForward", variants(p(fwd), 4, -1.0, maxlen=0.6, tail=0.15))
        save(d, gun + "_BoltLock", variants(p([r[2] for r in racks]), 4, -4.0, maxlen=0.2, tail=0.05, refs=[r[3] for r in racks]))
        save(d, gun + "_MagRelease", variants(p(out_), 4, -6.0, maxlen=0.5))
        save(d, gun + "_MagIn", variants(p(in_), 4, -4.0, maxlen=0.6))
        save(d, gun + "_MagTap", variants(p(tap), 4, -5.0, maxlen=0.35))
        save(d, gun + "_MagBump", variants(p(tap), 4, -9.0, maxlen=0.3))
        save(d, gun + "_SafetyClick", variants([pitch(c, 0.82) for c in safety], 4, -6.0, maxlen=0.25, tail=0.04))
        save(d, gun + "_DryFire", variants(p(dry_rifle), 4, -6.0, spread=0.05, maxlen=0.3))
        save(d, gun + "_MagPouch", variants(pouch, 4, -7.0, spread=0.06, maxlen=0.6))

    # ---------------------------------------------------------------- brass, rounds, magazines on the ground
    B = os.path.join(OUT, "Brass")
    pistol_brass = clusters(210102) + clusters(490309)
    rifle_brass = clusters(205126) + clusters(318964)
    rounds = clusters(460859)
    mags = clusters(677157, rel=-30) + clusters(171620)
    for name, clips, n, peak in (("Brass_Pistol", pistol_brass, 6, -3.0), ("Brass_Rifle", rifle_brass, 6, -3.0),
                                 ("Round", rounds, 4, -4.0), ("Mag", mags, 3, -2.0)):
        clips = sorted(clips, key=len)[-max(n, 4):] if len(clips) > n else clips
        print("%s: %d takes" % (name, len(clips)))
        for surf, out in surface_set(clips, n, peak).items():
            save(B, "%s_%s" % (name, surf), out)


if __name__ == "__main__":
    main()
