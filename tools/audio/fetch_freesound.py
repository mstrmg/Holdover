"""Finds and downloads CC0 recordings from Freesound (the public previews: no account or key needed).

  python fetch_freesound.py search "wood thrush song" [more queries...]
      Lists CC0 sounds for each query: id, length, author, title. Only CC0 results are shown.
  python fetch_freesound.py get [ids...]
      Downloads the high-quality MP3 preview of each id (default: every id in ambience_recordings.json) to
      <art>/audio_src/freesound/<id>.mp3, and writes <id>.json with the title, author, licence and page URL
      (copied into docs/ASSETS.md). Then decode with decode_mp3_blender.py.

Runs with any Python 3 (standard library only).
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
ART = os.environ.get("HOLDOVER_ART_ROOT", os.path.normpath(os.path.join(HERE, "..", "..", "..", "art")))
DEST = os.path.join(ART, "audio_src", "freesound")
UA = {"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) holdover-asset-fetch"}


def fetch(url, binary=False):
    req = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(req, timeout=60) as r:
        data = r.read()
    return data if binary else data.decode("utf-8", "replace")


def search(query, pages=1):
    out = []
    for page in range(1, pages + 1):
        q = urllib.parse.urlencode({"q": query, "f": 'license:"Creative Commons 0"', "page": page, "s": "Downloads (most first)"})
        text = fetch("https://freesound.org/search/?" + q)
        for m in re.finditer(r'href="/people/([^/"]+)/sounds/(\d+)/"[^>]*>([^<]{2,200})<', text):
            user, sid, title = m.group(1), m.group(2), html.unescape(m.group(3)).strip()
            if title and not any(o[0] == sid for o in out):
                out.append((sid, user, title))
        time.sleep(1.0)
    return out


def details(sid):
    text = fetch("https://freesound.org/s/%s/" % sid)
    audio = re.search(r'<meta property="og:audio" content="([^"]+)"', text)
    title = re.search(r'<meta property="og:title" content="([^"]+)"', text)
    page = re.search(r'<meta property="og:url" content="([^"]+)"', text)
    lic = "CC0 1.0" if re.search(r"creativecommons\.org/publicdomain/zero", text) else None
    if not lic:
        m = re.search(r'creativecommons\.org/licenses/([a-z\-]+)/([\d.]+)', text)
        lic = ("CC %s %s" % (m.group(1).upper(), m.group(2))) if m else "unknown"
    dur = re.search(r'"duration"[^\d]*([\d.]+)', text) or re.search(r'data-duration="([\d.]+)"', text)
    user = re.search(r'/people/([^/"]+)/sounds/%s' % sid, text)
    preview = audio.group(1) if audio else None
    if preview and preview.rfind("https://") > 0:
        # The page now gives "https://freesound.orghttps://cdn.freesound.org/...": keep the real URL.
        preview = preview[preview.rfind("https://"):]
    return {
        "id": int(sid),
        "title": html.unescape(title.group(1)) if title else "",
        "author": urllib.parse.unquote(user.group(1)) if user else "",
        "license": lic,
        "page": page.group(1) if page else "https://freesound.org/s/%s/" % sid,
        "preview": preview.replace("-lq.mp3", "-hq.mp3") if preview else None,
        "duration": float(dur.group(1)) if dur else None,
    }


def get(ids):
    os.makedirs(DEST, exist_ok=True)
    for sid in ids:
        mp3 = os.path.join(DEST, "%s.mp3" % sid)
        meta_p = os.path.join(DEST, "%s.json" % sid)
        if os.path.isfile(mp3) and os.path.isfile(meta_p):
            print("have", sid)
            continue
        d = details(sid)
        if d["license"] != "CC0 1.0":
            print("SKIP %s: licence %s (CC0 only)" % (sid, d["license"]))
            continue
        if not d["preview"]:
            print("SKIP %s: no preview found" % sid)
            continue
        with open(mp3, "wb") as f:
            f.write(fetch(d["preview"], binary=True))
        with open(meta_p, "w", encoding="utf-8") as f:
            json.dump(d, f, indent=1, ensure_ascii=False)
        print("got %s  %s  by %s  (%s)" % (sid, d["title"], d["author"], d["license"]))
        time.sleep(1.0)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return
    if sys.argv[1] == "search":
        for q in sys.argv[2:]:
            print("== %s" % q)
            for sid, user, title in search(q):
                print("  %s  %-24s %s" % (sid, user[:24], title))
    elif sys.argv[1] == "get":
        ids = sys.argv[2:]
        if not ids:
            with open(os.path.join(HERE, "ambience_recordings.json")) as f:
                ids = sorted({str(r[2]) for r in json.load(f)["recordings"]})
        get(ids)
    elif sys.argv[1] == "info":
        for sid in sys.argv[2:]:
            print(json.dumps(details(sid), indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
