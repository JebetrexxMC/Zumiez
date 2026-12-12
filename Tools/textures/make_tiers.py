#!/usr/bin/env python3
"""Zumiez 0.12.0: texture quality tiers.

Copies every world / character texture into one folder per resolution:
    Game/assets/tex1024  (ULTRA)   tex512 (HIGH)   tex256 (MEDIUM)   tex128 (LOW)   tex64 (PERFORMANCE)
Each copy keeps its relative path (tex256/terrain/grass.jpg). The longest side of every image (or of every layer
of a texture array strip) is at most the tier size; smaller images are never enlarged. The game loads
"tex<size>/<path>" for the TEXTURE QUALITY setting, the originals stay the source for the asset tools.
build.sh leaves the originals listed in tiers.txt out of the APK.

    python3 Tools/textures/make_tiers.py
"""
import os, sys
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Game", "assets")
TIERS = [1024, 512, 256, 128, 64]
# texture arrays: vertical strips of N layers (the game splits them by height / N)
LAYERS = {"trees/foliage.png": 4, "trees/bark.jpg": 5, "trees/bark_n.jpg": 5, "rocks/rocks.jpg": 3, "rocks/rocks_n.jpg": 3}
DIRS = ["characters/textures", "terrain", "trees", "rocks", "sky", "fx"]


def sources():
    out = []
    for d in DIRS:
        for f in sorted(os.listdir(os.path.join(ROOT, d))):
            if f.lower().endswith((".png", ".jpg", ".jpeg")):
                out.append(d + "/" + f)
    return out


def main():
    srcs = sources()
    for t in TIERS:
        for rel in srcs:
            im = Image.open(os.path.join(ROOT, rel))
            im.load()
            n = LAYERS.get(rel, 1)
            w, h = im.size
            lw, lh = w, h // n
            k = min(1.0, t / max(lw, lh))
            nw, nlh = max(1, round(lw * k)), max(1, round(lh * k))
            if n == 1:
                out = im if k >= 1.0 else im.resize((nw, nlh), Image.LANCZOS)
            else:
                out = Image.new(im.mode, (nw, nlh * n))
                for L in range(n):
                    layer = im.crop((0, L * lh, lw, (L + 1) * lh))
                    out.paste(layer if k >= 1.0 else layer.resize((nw, nlh), Image.LANCZOS), (0, L * nlh))
            dst = os.path.join(ROOT, "tex%d" % t, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if rel.lower().endswith(".png"):
                out.save(dst, optimize=True)
            else:
                out.convert(im.mode if im.mode in ("L", "RGB") else "RGB").save(dst, quality=90, optimize=True)
        print("tex%d: %d textures" % (t, len(srcs)))
    with open(os.path.join(ROOT, "tiers.txt"), "w") as f:
        f.write("\n".join(srcs) + "\n")


if __name__ == "__main__":
    main()
