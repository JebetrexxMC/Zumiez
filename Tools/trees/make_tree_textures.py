#!/usr/bin/env python3
"""Zumiez - builds the tree texture atlases from CC0 Poly Haven photo assets (https://polyhaven.com, CC0).

  fir_tree_01 / pine_tree_01  twig sprites (fir and pine needles) -> whole branch fronds
  island_tree_02              leaf sprites (lobed into oak leaves)  -> oak leaf sprays
  fir_tree_01 bark, jolcham_oak_bark_01, tree_stump_01, dead_tree_trunk -> bark layers

Writes Game/assets/trees/foliage.png  (1024 x 4*512 RGBA strip: spruce, pine, oak, larch fronds)
       Game/assets/trees/bark.jpg     (512 x 5*512 strip: spruce, pine, oak, stump, log)
       Game/assets/trees/bark_n.jpg   (normal maps of the same layers)
Usage: make_tree_textures.py <polyhaven download dir>
"""
import sys, os, math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

PH = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ph'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Game', 'assets', 'trees')
W, H = 1024, 512
rng = np.random.default_rng(7)

def load_rgba(diff, alpha):
    d = np.asarray(Image.open(diff).convert('RGB'), np.float32) / 255.0
    a = np.asarray(Image.open(alpha).convert('L'), np.float32) / 255.0
    return d, a

def sprites(diff, alpha, boxes):
    d, a = load_rgba(diff, alpha)
    lab, _ = ndimage.label(a > 0.5)
    out = []
    for (y0, y1, x0, x1) in boxes:
        sub = lab[y0:y1, x0:x1]
        ids, cnt = np.unique(sub[sub > 0], return_counts=True)
        keep = ids[np.argmax(cnt)]
        m = ndimage.binary_dilation(sub == keep, iterations=3)
        al = a[y0:y1, x0:x1] * m
        rgba = np.dstack([d[y0:y1, x0:x1], al])
        out.append(Image.fromarray((rgba * 255).astype(np.uint8), 'RGBA'))
    return out

def upright(im):
    """rotate a sprite so its long axis is vertical with the stem (thin end) at the bottom"""
    a = np.asarray(im)[..., 3] > 128
    ys, xs = np.nonzero(a)
    c = np.cov(np.vstack([xs - xs.mean(), ys - ys.mean()]))
    w, v = np.linalg.eigh(c)
    ax = v[:, 1]
    ang = math.degrees(math.atan2(ax[1], ax[0]))
    im = im.rotate(ang - 90 + 180, resample=Image.BICUBIC, expand=True)   # PIL rotates counter-clockwise
    a = np.asarray(im)[..., 3] > 128
    ys, xs = np.nonzero(a)
    im = im.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1))
    a = np.asarray(im)[..., 3] > 128
    n = a.shape[0]
    top, bot = a[: n // 5].sum(), a[-n // 5:].sum()
    if bot > top: im = im.rotate(180)
    return im

def recolor(im, mul, sat=1.0, jitter=0.0):
    a = np.asarray(im).astype(np.float32) / 255.0
    rgb = a[..., :3]
    g = rgb.mean(-1, keepdims=True)
    rgb = g + (rgb - g) * sat
    m = np.array(mul, np.float32) * (1.0 + jitter * (rng.random(3) - 0.5))
    rgb = np.clip(rgb * m, 0, 1)
    return Image.fromarray((np.dstack([rgb, a[..., 3:]]) * 255).astype(np.uint8), 'RGBA')

class Canvas:
    def __init__(self):
        self.c = np.zeros((H, W, 3), np.float32); self.a = np.zeros((H, W), np.float32)
    def paste(self, im, cx, cy, ang, length, shade=1.0, anchor_base=True):
        """put sprite with its stem at (cx, cy), pointing at angle `ang` (deg, 0 = +x, counter-clockwise up)"""
        s = length / im.size[1]
        im = im.resize((max(2, int(im.size[0] * s)), max(2, int(im.size[1] * s))), Image.LANCZOS)
        # sprite points up (-y in image); rotate so that up maps to ang
        r = im.rotate(ang - 90, resample=Image.BICUBIC, expand=True)
        # the base (bottom centre) of the sprite after rotation
        w0, h0 = im.size; th = math.radians(ang - 90)
        bx, by = 0.0, h0 / 2.0   # base offset from the centre in image coords (y down)
        rx = bx * math.cos(th) + by * math.sin(th); ry = -bx * math.sin(th) + by * math.cos(th)
        x0 = int(round(cx - r.size[0] / 2 - rx)); y0 = int(round(cy - r.size[1] / 2 - ry))
        arr = np.asarray(r).astype(np.float32) / 255.0
        xa, ya = max(0, x0), max(0, y0); xb, yb = min(W, x0 + r.size[0]), min(H, y0 + r.size[1])
        if xb <= xa or yb <= ya: return
        p = arr[ya - y0:yb - y0, xa - x0:xb - x0]
        al = p[..., 3]
        self.c[ya:yb, xa:xb] = self.c[ya:yb, xa:xb] * (1 - al[..., None]) + p[..., :3] * shade * al[..., None]
        self.a[ya:yb, xa:xb] = self.a[ya:yb, xa:xb] * (1 - al) + al
    def stem(self, pts, w0, w1, col):
        img = Image.new('RGBA', (W, H)); dr = ImageDraw.Draw(img)
        for i in range(len(pts) - 1):
            t = i / (len(pts) - 1); w = w0 + (w1 - w0) * t
            dr.line([pts[i], pts[i + 1]], fill=tuple(int(255 * v) for v in col) + (255,), width=max(1, int(w)))
        arr = np.asarray(img).astype(np.float32) / 255.0; al = arr[..., 3]
        self.c = self.c * (1 - al[..., None]) + arr[..., :3] * al[..., None]; self.a = np.maximum(self.a, al)
    def image(self):
        # bleed the colour into the transparent texels so the mip maps have no dark fringes
        rgb = self.c.copy(); a = self.a
        known = a > 0.02
        if known.any():
            idx = ndimage.distance_transform_edt(~known, return_distances=False, return_indices=True)
            rgb = rgb[idx[0], idx[1]]
            rgb = np.where(known[..., None], self.c / np.maximum(a, 1e-3)[..., None] * np.minimum(a * 4, 1)[..., None] + rgb * (1 - np.minimum(a * 4, 1))[..., None], rgb)
        return np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1)])

def branch_points(x0, x1, y, droop, n=40):
    pts = []
    for i in range(n + 1):
        t = i / n
        pts.append((x0 + (x1 - x0) * t, y + droop * (t * t - 0.6 * t)))
    return pts

def frond(sprs, sprig_len, density, tipiness, stem_col, shade_base=0.45, spread=(38, 62), bare=0.06):
    cv = Canvas()
    pts = branch_points(18, 1000, H * 0.5, 70)
    cv.stem(pts, 9, 2, stem_col)
    def at(t):
        i = min(len(pts) - 2, int(t * (len(pts) - 1))); f = t * (len(pts) - 1) - i
        return (pts[i][0] * (1 - f) + pts[i + 1][0] * f, pts[i][1] * (1 - f) + pts[i + 1][1] * f)
    n = int(density)
    order = []
    for k in range(n):
        t = bare + (1 - bare) * (k + rng.random()) / n
        t = t ** (1.0 / (1.0 + tipiness))
        for side in (-1, 1):
            order.append((rng.random(), t, side))
    order.sort()
    for depth, t, side in order:
        x, y = at(t)
        a = rng.uniform(*spread) * side
        L = sprig_len * (0.55 + 0.6 * math.sin(math.pi * min(1, t * 1.1)) ) * rng.uniform(0.8, 1.15)
        sh = (shade_base + (1 - shade_base) * t) * (0.7 + 0.3 * depth) * rng.uniform(0.88, 1.08)
        cv.paste(sprs[rng.integers(len(sprs))], x, y, a + rng.uniform(-8, 8), L, sh)
    # terminal sprigs at the tip
    x, y = at(0.985)
    for a in (-12, 0, 14):
        cv.paste(sprs[rng.integers(len(sprs))], x - 30, y, a, sprig_len * 0.9, 1.0)
    return cv.image()

def oak_leaf(im):
    """cut rounded lobes into an elliptic leaf -> oak leaf outline"""
    a = np.asarray(im).astype(np.float32) / 255.0
    h, w = a.shape[:2]
    m = a[..., 3] > 0.5
    rows = np.nonzero(m.any(1))[0]; r0, r1 = rows.min(), rows.max()
    yy, xx = np.mgrid[0:h, 0:w]
    out = a.copy()
    lobes = rng.integers(4, 6)
    for y in range(r0, r1 + 1):
        cols = np.nonzero(m[y])[0]
        if len(cols) == 0: continue
        cx = (cols.min() + cols.max()) / 2; hw = (cols.max() - cols.min()) / 2 + 1e-3
        t = (r1 - y) / max(1, r1 - r0)       # 0 at the stem (bottom), 1 at the tip
        lobe = 0.62 + 0.38 * abs(math.sin(t * math.pi * lobes + 0.4))
        lobe = 1.0 - (1.0 - lobe) * min(1.0, t * 4.0) * min(1.0, (1 - t) * 5.0)
        keep = np.abs(xx[y] - cx) <= hw * lobe
        out[y, :, 3] *= keep
    img = Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8), 'RGBA')
    return img.filter(ImageFilter.SMOOTH)

def oak_spray(leaves):
    cv = Canvas()
    # little twig fan: main twig plus side twigs, leaves in clusters at the twig ends (oak style)
    twigs = []
    base = (20, H * 0.62)
    for k in range(6):
        ang = math.radians(rng.uniform(-35, 35))
        L = rng.uniform(420, 760)
        ex = base[0] + L * math.cos(ang); ey = base[1] - L * math.sin(ang) * 0.45
        twigs.append(((base[0] + (ex - base[0]) * 0.2, base[1] + (ey - base[1]) * 0.2), (ex, ey)))
    cv.stem([base, (860, H * 0.5)], 8, 2, (0.24, 0.19, 0.14))
    for a_, b_ in twigs: cv.stem([a_, b_], 4, 1.5, (0.24, 0.19, 0.14))
    clusters = [(min(860, b[0]), min(H - 150, max(150, b[1]))) for _, b in twigs] + [(860, H * 0.5)]
    for k in range(10):
        t = rng.uniform(0.3, 0.9); clusters.append((20 + 860 * t, H * 0.6 - (H * 0.1) * t + rng.uniform(-70, 70)))
    items = []
    for (cx, cy) in clusters:
        for j in range(rng.integers(6, 10)):
            items.append((rng.random(), cx + rng.uniform(-50, 50), cy + rng.uniform(-35, 35), rng.uniform(0, 360)))
    items.sort()
    for depth, x, y, a in items:
        sh = (0.55 + 0.45 * depth) * rng.uniform(0.85, 1.1)
        cv.paste(leaves[rng.integers(len(leaves))], x, y, a, rng.uniform(105, 150), sh)
    return cv.image()

def main():
    fir = sprites(f'{PH}/fir_tree_01/textures/fir_tree_01_twig_diff_1k.jpg', f'{PH}/fir_tree_01/textures/fir_tree_01_twig_alpha_1k.png',
                  [(48, 319, 194, 426), (53, 378, 669, 960), (410, 794, 313, 660), (463, 850, 650, 975), (266, 409, 506, 646)])
    fir = [upright(s) for s in fir]
    pine = sprites(f'{PH}/pine_tree_01/textures/pine_tree_01_twig_diff_1k.jpg', f'{PH}/pine_tree_01/textures/pine_tree_01_twig_alpha_1k.png',
                   [(45, 452, 36, 225), (350, 530, 667, 958)])
    pine = [upright(s) for s in pine]
    lv = sprites(f'{PH}/island_tree_02/textures/island_tree_02_leaves_diff_1k.jpg', f'{PH}/island_tree_02/textures/island_tree_02_leaves_alpha_1k.png',
                 [(20, 523, 16, 149), (20, 402, 169, 346), (20, 424, 710, 836), (31, 370, 369, 495), (50, 372, 529, 665),
                  (590, 1024, 222, 364), (617, 1024, 432, 575), (644, 1024, 17, 187)])
    oak = [oak_leaf(recolor(upright(s), (0.80, 0.92, 0.62), 1.05, 0.25)) for s in lv]
    spruce = [recolor(s, (0.78, 0.92, 0.80), 1.1, 0.12) for s in fir]
    larch = [recolor(s, (1.25, 1.12, 0.55), 0.8, 0.15) for s in fir]
    layers = [
        frond(spruce, 175, 26, 0.15, (0.30, 0.22, 0.15), 0.45, (28, 52), 0.12),
        frond([recolor(s, (0.95, 1.0, 0.85), 1.0, 0.1) for s in pine], 205, 12, 1.0, (0.38, 0.27, 0.17), 0.6, (25, 60), 0.3),
        oak_spray(oak),
        frond(larch, 150, 18, 0.3, (0.40, 0.30, 0.20), 0.55, (35, 60), 0.12),
    ]
    strip = np.concatenate(layers, 0)
    os.makedirs(OUT, exist_ok=True)
    Image.fromarray((strip * 255).astype(np.uint8), 'RGBA').save(os.path.join(OUT, 'foliage.png'), optimize=True)
    # bark layers (512)
    B = 512
    bd = [f'{PH}/fir_tree_01/textures/fir_tree_01_bark_diff_1k.jpg', f'{PH}/fir_tree_01/textures/fir_tree_01_bark_diff_1k.jpg',
          f'{PH}/tex/oak_diff.jpg', f'{PH}/tree_stump_01/textures/tree_stump_01_diff_1k.jpg', f'{PH}/dead_tree_trunk/textures/dead_tree_trunk_diff_1k.jpg']
    bn = [f'{PH}/fir_tree_01/textures/fir_tree_01_bark_nor_gl_1k.jpg', f'{PH}/fir_tree_01/textures/fir_tree_01_bark_nor_gl_1k.jpg',
          f'{PH}/tex/oak_nor.jpg', f'{PH}/tree_stump_01/textures/tree_stump_01_nor_gl_1k.jpg', f'{PH}/dead_tree_trunk/textures/dead_tree_trunk_nor_gl_1k.jpg']
    tints = [(1, 1, 1), (1.18, 0.92, 0.72), (1, 1, 1), (1, 1, 1), (1, 1, 1)]   # pine: the warm orange-brown of Scots pine
    ds, ns = [], []
    for f, nf, t in zip(bd, bn, tints):
        im = np.asarray(Image.open(f).convert('RGB').resize((B, B), Image.LANCZOS), np.float32) / 255.0
        ds.append(np.clip(im * np.array(t, np.float32), 0, 1))
        ns.append(np.asarray(Image.open(nf).convert('RGB').resize((B, B), Image.LANCZOS), np.float32) / 255.0)
    Image.fromarray((np.concatenate(ds, 0) * 255).astype(np.uint8)).save(os.path.join(OUT, 'bark.jpg'), quality=90)
    Image.fromarray((np.concatenate(ns, 0) * 255).astype(np.uint8)).save(os.path.join(OUT, 'bark_n.jpg'), quality=92)
    print('ok', OUT)

if __name__ == '__main__':
    main()
