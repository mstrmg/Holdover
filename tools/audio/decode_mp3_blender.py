"""Decodes the Freesound previews (<art>/audio_src/freesound/*.mp3) to 48 kHz mono float WAV next to them (wav/).
Run with Blender (its audio library reads MP3):  blender -b --factory-startup --python decode_mp3_blender.py"""
import aud, os, glob
HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
SRC = os.path.join(ART, "audio_src", "freesound")
os.makedirs(os.path.join(SRC, "wav"), exist_ok=True)
for f in sorted(glob.glob(os.path.join(SRC, "*.mp3"))):
    out = os.path.join(SRC, "wav", os.path.basename(f)[:-4] + ".wav")
    try:
        aud.Sound(f).resample(48000, False).rechannel(1).write(out, rate=48000, channels=aud.CHANNELS_MONO,
            format=aud.FORMAT_FLOAT32, container=aud.CONTAINER_WAV, codec=aud.CODEC_PCM)
    except Exception as e:  # a broken preview must not stop the others
        print("FAILED to decode", f, e)
        continue
    print("decoded", out)
