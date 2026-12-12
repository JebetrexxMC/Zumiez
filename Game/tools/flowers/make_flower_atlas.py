# Builds assets/trees/flowers.png: photo parts (heads, petals, leaves, stems) for the meadow flowers, cut from the
# Poly Haven CC0 plant scans (https://polyhaven.com: celandine_01, dandelion_01, flower_empodium, flower_gazania,
# flower_ursinia, flower_stinkkruid, periwinkle_plant, shrub_01, shrub_sorrel_01; 2k diffuse + alpha PNGs).
# Some heads are recoloured to other species (hue shift / whitened petals). Prints the UV table for scatter.inl.
# Usage: python3 make_flower_atlas.py <dir with <asset>_diff.png / <asset>_alpha.png> <out.png>
import sys, colorsys
from PIL import Image
import numpy as np
from scipy import ndimage
D = sys.argv[1]
cache = {}
def src(a):
    if a not in cache:
        d = np.array(Image.open(f'{D}/{a}_diff.png').convert('RGB')).astype(np.float32)
        try:
            al = np.array(Image.open(f'{D}/{a}_alpha.png')).astype(np.float32)
            al = al if al.ndim == 2 else al[..., 0]; al /= al.max()
        except FileNotFoundError: al = (d.max(2) > 40).astype(np.float32)   # periwinkle: black background
        lab, n = ndimage.label(ndimage.binary_opening(al > 0.5, iterations=2))
        objs = [s for s in ndimage.find_objects(lab)]
        big = [i + 1 for i, s in enumerate(objs) if (s[0].stop - s[0].start) * (s[1].stop - s[1].start) >= 1500]
        cache[a] = (d, al, lab, big)
    return cache[a]
def hsv(rgb): 
    r, g, b = [rgb[..., i] / 255. for i in range(3)]
    mx, mn = np.maximum(np.maximum(r, g), b), np.minimum(np.minimum(r, g), b); df = mx - mn + 1e-6
    h = np.where(mx == r, ((g - b) / df) % 6, np.where(mx == g, (b - r) / df + 2, (r - g) / df + 4)) / 6.
    s = np.where(mx > 0, (mx - mn) / (mx + 1e-6), 0); return h, s, mx
def fromhsv(h, s, v):
    i = np.floor(h * 6) % 6; f = h * 6 - np.floor(h * 6); p = v * (1 - s); q = v * (1 - f * s); t = v * (1 - (1 - f) * s)
    r = np.choose(i.astype(int), [v, q, p, p, t, v]); g = np.choose(i.astype(int), [t, v, v, q, p, p]); b = np.choose(i.astype(int), [p, p, t, v, v, q])
    return np.stack([r, g, b], -1) * 255
def shift(rgb, dh, sat=1.0, val=1.0, hmin=0.0, hmax=1.0):   # hue shift of the coloured (petal) pixels only
    h, s, v = hsv(rgb); m = (s > 0.25) & (h >= hmin) & (h <= hmax)
    out = fromhsv(np.where(m, (h + dh) % 1, h), np.where(m, np.clip(s * sat, 0, 1), s), np.where(m, np.clip(v * val, 0, 1), v))
    return out
def whiten(rgb, hmin, hmax, centre=None):   # petals in the hue range turn white, the dark centre golden
    h, s, v = hsv(rgb); m = (s > 0.3) & (h >= hmin) & (h <= hmax) & (v > 0.35)
    l = 0.82 + 0.18 * v
    white = np.stack([l * 0.97, l * 0.97, l * 0.93], -1) * 255
    out = np.where(m[..., None], white, rgb)
    if centre is not None:
        c = (v < 0.45) | ((s > 0.3) & (h < 0.07))
        gold = fromhsv(np.full_like(h, 0.13), np.full_like(h, 0.85), np.clip(0.55 + v * 0.6, 0, 1))
        out = np.where((c & ~m)[..., None], gold, out)
    return out
# (name, asset, component, rotate deg, recolour)
P = [
    ('poppy',   'flower_gazania', 20, 0, lambda c: shift(c, -0.075, 1.15, 0.92, 0.04, 0.16)),
    ('arctic',  'flower_empodium', 8, 0, lambda c: shift(c, 0.0, 1.5, 1.05)),
    ('rose',    'periwinkle_plant', 10, 0, lambda c: shift(c, 0.04, 0.55, 1.08)),
    ('daisy',   'flower_ursinia', 5, 0, lambda c: whiten(c, 0.03, 0.16, True)),
    ('butter',  'celandine_01', 4, 0, None),
    ('dande',   'dandelion_01', 0, 0, None),
    ('forget',  'periwinkle_plant', 10, 0, lambda c: shift(c, -0.33, 0.75, 1.1, 0.75, 1.0)),
    ('cotton',  'flower_stinkkruid', 16, 0, lambda c: whiten(c, 0.05, 0.25)),
    ('harebell','periwinkle_plant', 15, 0, lambda c: shift(c, -0.2, 0.9, 1.0, 0.75, 1.0)),
    ('fireweed','shrub_sorrel_01', 5, 0, lambda c: shift(c, -0.02, 1.4, 0.95, 0.75, 1.0)),
    ('lupine',  'shrub_sorrel_01', 5, 0, lambda c: shift(c, -0.2, 1.3, 0.9, 0.75, 1.0)),
    ('leafJag', 'dandelion_01', 13, 0, None),
    ('leafJag2','dandelion_01', 5, 0, None),
    ('leafGaz', 'flower_gazania', 19, 0, None),
    ('leafPeri','periwinkle_plant', 18, 0, None),
    ('leafShrub','shrub_01', 15, 0, None),
    ('blade',   'flower_empodium', 2, 0, None),
    ('clover',  'shrub_sorrel_01', 4, 0, None),
    ('stem',    'shrub_sorrel_01', 2, 0, None),
    ('stem2',   'dandelion_01', 8, 0, None),
]
ROT = { 'leafJag': 90, 'leafGaz': -90, 'stem2': 90, 'leafPeri': 90 }   # long axis upright, base at the bottom
S, cols = 256, 5
rows = (len(P) + cols - 1) // cols
atlas = np.zeros((rows * S, cols * S, 4), np.float32)
for i, (nm, a, comp, _, rec) in enumerate(P):
    d, al, lab, big = src(a)
    li = big[comp]
    m = ndimage.binary_dilation(lab == li, iterations=3)
    sl = ndimage.find_objects(m.astype(int))[0]
    cd = d[sl].copy(); ca = (al[sl] * m[sl]).copy()
    if rec is not None: cd = rec(cd)
    im = Image.fromarray(np.dstack([cd, ca * 255]).clip(0, 255).astype(np.uint8), 'RGBA')
    if nm in ROT: im = im.rotate(ROT[nm], expand=True, resample=Image.BICUBIC)
    bb = im.getchannel('A').point(lambda v: 255 if v > 60 else 0).getbbox(); im = im.crop(bb)
    w, h = im.size; sc = min((S - 6) / w, (S - 6) / h); nw, nh = max(2, int(w * sc)), max(2, int(h * sc))
    im = im.resize((nw, nh), Image.LANCZOS)
    t = np.zeros((S, S, 4), np.float32); ox, oy = (S - nw) // 2, (S - nh) // 2
    t[oy:oy + nh, ox:ox + nw] = np.array(im).astype(np.float32)
    mm = t[..., 3] > 100
    idx = ndimage.distance_transform_edt(~mm, return_distances=False, return_indices=True)
    t[..., :3] = t[..., :3][idx[0], idx[1]]
    r, c = divmod(i, cols); atlas[r * S:(r + 1) * S, c * S:(c + 1) * S] = t
    W, H = cols * S, rows * S
    print('    { %.4ff, %.4ff, %.4ff, %.4ff, %.3ff },   // %s' % ((c * S + ox) / W, (r * S + oy) / H, (c * S + ox + nw) / W, (r * S + oy + nh) / H, nw / nh, nm))
Image.fromarray(atlas.clip(0, 255).astype(np.uint8), 'RGBA').save(sys.argv[2], optimize=True)
