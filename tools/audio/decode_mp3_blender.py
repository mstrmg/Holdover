"""Decodes the Freesound previews (<art>/audio_src/freesound/*.mp3) to 48 kHz mono float WAV next to them (wav/).
Run with Blender (its audio library reads MP3):  blender -b --factory-startup --python decode_mp3_blender.py [-- id id ...]
With ids after "--", only those previews are decoded. Empty (half-downloaded) files are skipped, and a file Blender's
own writer refuses is written by hand from the decoded samples, so one bad file never stops the rest."""
import aud, os, glob, struct, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
SRC = os.path.join(ART, "audio_src", "freesound")
SR = 48000
os.makedirs(os.path.join(SRC, "wav"), exist_ok=True)
only = set(sys.argv[sys.argv.index("--") + 1:]) if "--" in sys.argv else None


def write_float_wav(path, x, sr=SR):
    x = np.asarray(x, dtype="<f4")
    data = x.tobytes()
    fmt = struct.pack("<HHIIHH", 3, 1, sr, sr * 4, 4, 32)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 4 + 8 + len(fmt) + 8 + len(data)) + b"WAVE")
        f.write(b"fmt " + struct.pack("<I", len(fmt)) + fmt)
        f.write(b"data" + struct.pack("<I", len(data)) + data)


for f in sorted(glob.glob(os.path.join(SRC, "*.mp3"))):
    sid = os.path.basename(f)[:-4]
    if only is not None and sid not in only:
        continue
    if os.path.getsize(f) == 0:
        print("skipped (empty file)", f)
        continue
    out = os.path.join(SRC, "wav", sid + ".wav")
    try:
        aud.Sound(f).resample(SR, False).rechannel(1).write(out, rate=SR, channels=aud.CHANNELS_MONO,
            format=aud.FORMAT_FLOAT32, container=aud.CONTAINER_WAV, codec=aud.CODEC_PCM)
        print("decoded", out)
    except Exception as e:
        try:
            s = aud.Sound(f)
            rate = int(s.specs[0])
            x = np.asarray(s.data(), dtype=np.float64)
            x = x.mean(axis=1) if x.ndim == 2 else x
            if rate != SR:
                n = int(len(x) * SR / rate)
                x = np.interp(np.arange(n) * rate / SR, np.arange(len(x)), x)
            write_float_wav(out, x)
            print("decoded by hand (%s)" % e, out)
        except Exception as e2:
            print("FAILED", f, e2)
