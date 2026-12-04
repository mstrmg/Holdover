"""Downloads the free Freesound recordings used for bullet impacts (steel, dirt, leaves, wood, rock, paper, ricochets).

Only CC0 (public domain) sounds are kept: each sound page is read first, and anything under another licence is
skipped and listed. The 128 kbps previews go to <art>/audio_src/freesound/<id>.mp3 (no Freesound login needed), and
<art>/audio_src/freesound/impacts_manifest.json records title, author, page and licence of every kept sound
(make_impact_audio.py prints the docs/ASSETS.md rows from it).

Run on Miles's PC with any Python 3 (Blender's bundled one works):
  python -I fetch_impact_sounds.py
then decode with  blender -b --factory-startup --python decode_mp3_blender.py
and build with    python -I make_impact_audio.py
"""
import html
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from impact_sources import SOURCES  # noqa: E402

ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
DST = os.path.join(ART, "audio_src", "freesound")
MANIFEST = os.path.join(DST, "impacts_manifest.json")
UA = {"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) holdover-asset-fetch"}


def get(url, tries=4):
    for k in range(tries):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=30) as r:
                return r.read(), r.geturl()
        except Exception as e:  # the PC's network drops now and then: wait and try again
            if k == tries - 1:
                raise
            print("  retry", url, e)
            time.sleep(3 * (k + 1))


def page_info(sid):
    body, final = get("https://freesound.org/s/%d/" % sid)
    t = body.decode("utf-8", "replace")
    cc0 = "creativecommons.org/publicdomain/zero" in t
    other = re.search(r"creativecommons\.org/licenses/(by[a-z\-]*|sampling[a-z\+\-]*)/", t)
    m = re.search(r'<meta\s+property="og:audio"\s+content="([^"]+)"', t) or \
        re.search(r'(https://cdn\.freesound\.org/previews/[^"\']+?-hq\.mp3)', t)
    title = re.search(r'<meta\s+property="og:title"\s+content="([^"]*)"', t)
    user = re.search(r"/people/([^/]+)/sounds/", final) or re.search(r'/people/([^/"]+)/"', t)
    author = urllib.parse.unquote(user.group(1)) if user else "?"
    name = html.unescape(title.group(1)) if title else "Freesound %d" % sid
    suffix = " by " + author
    if name.endswith(suffix):  # og:title already reads "<title> by <author>"
        name = name[:-len(suffix)]
    preview = None
    if m:
        # og:audio comes as "https://freesound.orghttps://cdn.freesound.org/...": keep the last URL in it.
        url = html.unescape(m.group(1))
        preview = url[url.rfind("https://"):]
    return dict(
        id=sid,
        page=final,
        title=name,
        author=author,
        licence="CC0 1.0" if cc0 and not other else (other.group(0) if other else "unknown"),
        preview=preview,
    )


def main():
    os.makedirs(DST, exist_ok=True)
    manifest = {}
    if os.path.exists(MANIFEST):
        with open(MANIFEST, encoding="utf-8") as f:
            manifest = {int(k): v for k, v in json.load(f).items()}
    wanted = sorted({sid for ids in SOURCES.values() for sid in ids})
    skipped = []
    for sid in wanted:
        mp3 = os.path.join(DST, "%d.mp3" % sid)
        if sid in manifest and manifest[sid].get("licence") == "CC0 1.0" and os.path.exists(mp3):
            continue
        try:
            info = page_info(sid)
        except Exception as e:
            print("FAILED page", sid, e)
            skipped.append((sid, "page failed"))
            continue
        if info["licence"] != "CC0 1.0" or not info["preview"]:
            print("skip %d (%s, %s)" % (sid, info["licence"], "no preview" if not info["preview"] else info["title"]))
            skipped.append((sid, info["licence"]))
            manifest.pop(sid, None)
            continue
        try:
            # The high-quality preview (128 kbps) sits next to the low one the page names.
            try:
                data, _ = get(info["preview"].replace("-lq.mp3", "-hq.mp3"), tries=2)
            except Exception:
                data, _ = get(info["preview"])
        except Exception as e:
            print("FAILED download", sid, e)
            skipped.append((sid, "download failed"))
            continue
        with open(mp3, "wb") as f:
            f.write(data)
        manifest[sid] = info
        print("got %d  %s by %s (%d KB)" % (sid, info["title"], info["author"], len(data) // 1024))
        time.sleep(0.5)
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump({str(k): v for k, v in sorted(manifest.items())}, f, indent=1, ensure_ascii=False)
    print("\n%d CC0 recordings kept, %d skipped" % (len(manifest), len(skipped)))
    for sid, why in skipped:
        print("  skipped", sid, why)


if __name__ == "__main__":
    main()
