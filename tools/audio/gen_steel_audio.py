"""Synthesizes the steel targets' motion sounds (the hit's own ping comes from the impact effects).

  Steel_Chain_NN     chains rattling on the pipe as a hanging plate is knocked back
  Steel_Clank_NN     a popper or rack plate rocking back onto its front stop (also the clunk when it is reset)
  Steel_Fall_NN      a popper landing on its base: heavy thud, plate clang, a small bounce, settling rattle
  Steel_RackFall_NN  a rack plate flipping back onto the catch bar

Modal synthesis: each piece of steel rings at a set of inharmonic plate modes with its own decay, struck by a short
noise burst. Every variant gets different modes, strike force and bounces, so repeats never sound identical.

Run with any Python that has numpy (Blender's bundled one works):
  python -I gen_steel_audio.py [out_dir]
Default out_dir: <art>/audio/Range. Import with tools/unreal/import_range_audio.py (to /Game/Audio/Range).
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sndlib import write_wav16  # noqa: E402

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ART, "audio", "Range")
rng = np.random.default_rng(1953)

# Mode ratios of a thin free steel plate (roughly; real plates add their own).
PLATE_MODES = np.array([1.0, 1.46, 1.72, 2.33, 2.68, 3.21, 3.89, 4.52, 5.30, 6.18])


def t_axis(sec):
    return np.arange(int(sec * SR)) / SR


def lowpass(x, fc):
    """Gentle 2nd-order low-pass done in the frequency domain (no SciPy needed)."""
    n = len(x)
    if n < 4:
        return x
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    spec *= 1.0 / (1.0 + (f / fc) ** 2)
    return np.fft.irfft(spec, n)


def highpass(x, fc):
    return x - lowpass(x, fc)


def ring(sec, f0, decay, brightness=0.6, modes=PLATE_MODES, jitter=0.03):
    """A struck plate: sum of modes, higher modes quieter and shorter."""
    t = t_axis(sec)
    y = np.zeros_like(t)
    for k, r in enumerate(modes):
        f = f0 * r * (1 + rng.uniform(-jitter, jitter))
        if f > SR * 0.45:
            break
        amp = (brightness ** k) * rng.uniform(0.6, 1.0)
        d = decay / (1 + 0.55 * k) * rng.uniform(0.8, 1.2)
        ph = rng.uniform(0, 2 * np.pi)
        # Slight beating from near-degenerate modes, as in a real plate.
        beat = 1 + 0.15 * np.sin(2 * np.pi * rng.uniform(0.5, 3.0) * t)
        y += amp * np.exp(-t / d) * np.sin(2 * np.pi * f * t + ph) * beat
    return y


def strike(sec, ms, fc):
    """The contact itself: a short filtered noise burst."""
    t = t_axis(sec)
    n = rng.standard_normal(len(t)) * np.exp(-t / (ms / 1000.0))
    return lowpass(n, fc)


def thud(sec, f, ms):
    """Low body of a heavy object meeting the ground."""
    t = t_axis(sec)
    env = np.exp(-t / (ms / 1000.0)) * (1 - np.exp(-t / 0.002))
    return np.sin(2 * np.pi * f * t * (1 - 0.25 * t / max(sec, 1e-3))) * env + 0.6 * lowpass(rng.standard_normal(len(t)), 300) * env


def place(dst, src, at, gain=1.0):
    i = int(at * SR)
    if i >= len(dst):
        return
    n = min(len(src), len(dst) - i)
    dst[i:i + n] += src[:n] * gain


def finish(x, peak_db, fade=0.03):
    x = x - np.mean(x)
    x = highpass(x, 35)
    n = int(fade * SR)
    if n > 0 and len(x) > n:
        x[-n:] *= np.linspace(1, 0, n)
    # Short fade-in so nothing clicks.
    m = int(0.0008 * SR)
    x[:m] *= np.linspace(0, 1, m)
    peak = np.max(np.abs(x)) + 1e-9
    return x / peak * (10 ** (peak_db / 20))


def chain(sec=0.9):
    """Dozens of tiny link-on-link and link-on-pipe clinks, densest right after the hit, with a second burst as the
    plate swings back and the chains go slack and tight again."""
    y = np.zeros(int(sec * SR))
    bursts = [(0.0, 1.0, 26), (rng.uniform(0.32, 0.45), 0.45, 12), (rng.uniform(0.62, 0.75), 0.2, 6)]
    for start, gain, count in bursts:
        for _ in range(count):
            at = start + abs(rng.normal(0, 0.06 if gain > 0.5 else 0.05))
            f = rng.uniform(2200, 6200)
            c = ring(0.08, f, rng.uniform(0.008, 0.03), brightness=0.45, modes=np.array([1.0, 2.76, 5.40]), jitter=0.08)
            c += 0.4 * strike(0.08, 0.6, 9000)
            place(y, c, at, gain * rng.uniform(0.3, 1.0))
        # The shackle knocking on the pipe.
        place(y, ring(0.2, rng.uniform(900, 1300), 0.05, 0.5) + 0.5 * strike(0.2, 1.2, 5000), start + 0.005, gain * 0.7)
    return finish(y, -6.0)


def clank(sec=0.7):
    """Plate meeting a steel stop: a sharp knock with a short ring."""
    y = np.zeros(int(sec * SR))
    f0 = rng.uniform(380, 560)
    place(y, ring(sec, f0, rng.uniform(0.18, 0.3), 0.62) + 0.9 * strike(sec, 1.5, 7000) + 0.4 * thud(sec, rng.uniform(110, 150), 25), 0.0)
    # Often a tiny second tap as it settles.
    if rng.random() < 0.7:
        at = rng.uniform(0.06, 0.12)
        place(y, ring(sec, f0 * 1.01, 0.12, 0.55) + 0.6 * strike(sec, 1.0, 6000), at, rng.uniform(0.15, 0.3))
    return finish(y, -4.0)


def fall(sec=1.8):
    """A popper (about 12 kg of steel) slamming down onto its base and the rubber catch."""
    y = np.zeros(int(sec * SR))
    f0 = rng.uniform(210, 290)
    place(y, 1.0 * thud(sec, rng.uniform(55, 75), 90), 0.0)
    place(y, 0.8 * ring(sec, f0, rng.uniform(0.55, 0.8), 0.68) + 1.0 * strike(sec, 3.0, 4500), 0.004)
    # Bounce and a smaller hit.
    b = rng.uniform(0.11, 0.17)
    place(y, 0.45 * thud(sec, 70, 60) + 0.35 * ring(sec, f0 * 1.02, 0.4, 0.6) + 0.5 * strike(sec, 2.0, 4000), b)
    b2 = b + rng.uniform(0.06, 0.09)
    place(y, 0.18 * ring(sec, f0 * 0.99, 0.3, 0.55) + 0.2 * strike(sec, 1.0, 5000), b2)
    # Hinge and base rattling as it settles.
    for _ in range(rng.integers(4, 8)):
        place(y, ring(0.2, rng.uniform(1400, 3200), 0.03, 0.5) * 0.2, b2 + rng.uniform(0.01, 0.25), rng.uniform(0.3, 1.0))
    return finish(y, -2.0, fade=0.1)


def rack_fall(sec=1.0):
    """A 2 kg rack plate flipping back onto the catch bar."""
    y = np.zeros(int(sec * SR))
    f0 = rng.uniform(620, 820)
    place(y, ring(sec, f0, rng.uniform(0.28, 0.4), 0.62) + 0.8 * strike(sec, 1.4, 7000) + 0.3 * thud(sec, 160, 30), 0.0)
    b = rng.uniform(0.07, 0.11)
    place(y, 0.3 * ring(sec, f0 * 1.01, 0.2, 0.55) + 0.3 * strike(sec, 1.0, 6000), b)
    return finish(y, -4.0, fade=0.06)


def main():
    os.makedirs(OUT, exist_ok=True)
    sets = [("Steel_Chain", chain), ("Steel_Clank", clank), ("Steel_Fall", fall), ("Steel_RackFall", rack_fall)]
    for name, fn in sets:
        for i in range(1, 6):
            path = os.path.join(OUT, "SW_%s_%02d.wav" % (name, i))
            write_wav16(path, fn(), SR)
            print("wrote", path)


if __name__ == "__main__":
    main()
