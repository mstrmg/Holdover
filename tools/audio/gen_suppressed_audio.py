"""Synthesises the suppressed shot sounds (no recordings, like gen_gun_audio.py, whose tools it reuses).

Run with any Python 3 that has numpy:
  python -I tools/audio/gen_suppressed_audio.py [out_dir]
Default output: <repo>/../art/audio/Guns/<GunId>/ next to the normal shots; tools/unreal/import_fx.py imports
every .wav in those folders, so run it again afterwards.

SW_<GunId>_ShotSup_NN.wav     the shot through a suppressor at the shooter's ears: the blast is trapped in the baffles,
                              what is left is the gas venting from the end ("a heavy book slapped on a table"), a short
                              ring of the can's tube and a soft low thump. About 30 dB down from the bare shot.
SW_<GunId>_ShotSupPop_NN.wav  the first shot after a break: the can is full of air, which burns with the powder gas:
                              louder, sharper, with a little flash bang inside it.
SW_<GunId>_Crack_NN.wav       the supersonic bullet's own crack, which no suppressor stops (played by the game only
                              when the load is faster than sound; none for the .45, which never is).
SW_<GunId>_TailSup_NN.wav     the forest answering back, much quieter and duller.
"""
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_gun_audio as G  # noqa: E402

SR = G.SR
rng = np.random.default_rng(4411)

# Per gun: venting time (s), vent colour (Hz), can ring (Hz), level of the vent (dBFS peak), crack level (dBFS),
# crack length (s: N-wave duration near the gun, longer for bigger bullets).
CANS = {
    "Pistol_M9":   dict(vent=0.012, colour=1100, ring=2300, level=-15.0, crack=-11.0, nwave=0.00018),
    "Pistol_1911": dict(vent=0.014, colour=850, ring=2050, level=-16.0, crack=None, nwave=0.0),
    "Rifle_AK":    dict(vent=0.020, colour=1300, ring=1750, level=-11.0, crack=-2.0, nwave=0.00030),
    "Rifle_FAL":   dict(vent=0.024, colour=1150, ring=1600, level=-10.0, crack=-1.5, nwave=0.00036),
    "Rifle_M16":   dict(vent=0.017, colour=1500, ring=1900, level=-11.5, crack=-1.5, nwave=0.00026),
    "Carbine_AR":  dict(vent=0.016, colour=1550, ring=1900, level=-11.0, crack=-1.5, nwave=0.00026),
}


def sup_shot(g, c, pop=False):
    dur = 0.45
    t = G.t_axis(dur)
    y = np.zeros_like(t)
    vent = c["vent"] * rng.uniform(0.85, 1.15)
    # Gas leaving the front of the can over tens of milliseconds: a dense, mid-heavy burst, not a sharp blast.
    att = 1 - np.exp(-t / 0.0004)
    n = G.noise(len(t)) * att * (np.exp(-t / vent) + 0.2 * np.exp(-t / (vent * 3.5)))
    y += 0.9 * G.bandpass(n, c["colour"] * rng.uniform(0.9, 1.1), 1.8) + 0.5 * G.lowpass(n, 700, 2)
    # What still gets out the moment the bullet leaves: a small, dulled version of the bare shot's crack.
    k = G.noise(len(t)) * np.exp(-t / 0.003)
    y += (0.9 if pop else 0.3) * G.bandpass(k, g["crack"] * rng.uniform(0.85, 1.05), 1.4)
    # The can's tube rings for a moment (a dry 'tink' under the thump).
    y += 0.12 * G.modal([c["ring"], c["ring"] * 1.63, c["ring"] * 2.41], [0.035, 0.022, 0.012], [1.0, 0.6, 0.35], dur, 0.03)
    # Soft low thump in the chest, much less than bare.
    f0 = g["boom"] * rng.uniform(1.0, 1.15)
    cyc = t < 1.2 / f0
    th = np.zeros_like(t)
    if cyc.sum() > 1:
        th[cyc] = np.sin(2 * math.pi * f0 * t[cyc]) * np.hanning(cyc.sum() * 2)[cyc.sum():]
    y += 0.5 * th
    if pop:
        # Air in the can burning: a short, rough low 'whump' a moment after the shot.
        b = G.noise(len(t)) * np.exp(-np.maximum(t - 0.002, 0) / 0.02) * (t > 0.002)
        y += 0.8 * G.lowpass(b, 900, 2)
    ref = G.lowpass(y.copy(), 2500)
    G.add_at(y, ref, rng.uniform(0.0045, 0.007), 0.35)
    y = G.soft_clip(y / np.max(np.abs(y)), 2.2 if pop else 1.6)
    y = G.highpass(y, 40, 2)
    y = G.fade_out(y, 0.2)
    return G.normalize(y, c["level"] + (6.0 if pop else 0.0))


def crack(c):
    """The bullet's N-wave right by the gun: a hard double snap, a little ground reflection, nothing else."""
    dur = 0.12
    t = G.t_axis(dur)
    y = np.zeros_like(t)
    L = max(3, int(c["nwave"] * rng.uniform(0.9, 1.1) * SR))
    nw = np.zeros_like(t)
    nw[:L] = np.linspace(1, -1, L)
    nw[L] = 0.0
    y += G.highpass(nw, 900)
    y += 0.25 * G.bandpass(G.noise(len(t)) * np.exp(-t / 0.002), 6000, 1.2)
    G.add_at(y, G.lowpass(y.copy(), 4000), rng.uniform(0.004, 0.006), 0.4)
    y = G.soft_clip(y / np.max(np.abs(y)), 3.0)
    y = G.fade_out(y, 0.05)
    return G.normalize(y, c["crack"])


def sup_tail(g, c):
    """The forest echo of the suppressed shot: reuse the bare tail's scattering, fed with the suppressed source."""
    src = sup_shot(g, c)
    keep = G.shot
    G.shot = lambda _g: src  # gen_gun_audio.tail() convolves the forest with shot(g)
    try:
        y = G.tail(g)
    finally:
        G.shot = keep
    y = G.lowpass(y, 3000, 1)
    return G.normalize(y, -9.0 + 4 * (g["tail"] - 1) + c["level"] - 2.0)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.normpath(os.path.join(G.REPO, "..", "art", "audio"))
    count = 0
    for gun, c in CANS.items():
        g = G.GUNS[gun]
        folder = os.path.join(out, "Guns", gun)
        for i in range(1, 6):
            G.write_wav(os.path.join(folder, "SW_%s_ShotSup_%02d.wav" % (gun, i)), sup_shot(g, c)); count += 1
        for i in range(1, 4):
            G.write_wav(os.path.join(folder, "SW_%s_ShotSupPop_%02d.wav" % (gun, i)), sup_shot(g, c, pop=True)); count += 1
        for i in range(1, 3):
            G.write_wav(os.path.join(folder, "SW_%s_TailSup_%02d.wav" % (gun, i)), sup_tail(g, c)); count += 1
        if c["crack"] is not None:
            for i in range(1, 5):
                G.write_wav(os.path.join(folder, "SW_%s_Crack_%02d.wav" % (gun, i)), crack(c)); count += 1
        print(gun, "done")
    print("wrote", count, "sounds to", out)


if __name__ == "__main__":
    main()
