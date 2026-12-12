# Builds assets/grass/clumps.png: 12 photo grass clumps / tufts (4 x 3 slots of 512 px, bottom-aligned) cut from the
# Poly Haven CC0 scans grass_medium_01 (Diffuse, dry_diff) and grass_bermuda_01 (https://polyhaven.com, CC0).
# Usage: python3 make_grass_atlas.py <dir with the 2k PNGs> <out.png>   (prints the UV table for grass.h)
import sys
from PIL import Image
import numpy as np
from scipy import ndimage
D = sys.argv[1]
def load(a, diff='Diffuse'):
    d = np.array(Image.open(f'{D}/{a}_{diff}.png').convert('RGB')).astype(np.float32)
    al = np.array(Image.open(f'{D}/{a}_Alpha.png')).astype(np.float32); al /= al.max()
    return d, al
m1 = load('grass_medium_01'); m1d = load('grass_medium_01', 'dry_diff'); be = load('grass_bermuda_01')
slots = [(m1, (400, 1515, 1010, 1795)), (m1, (1200, 1545, 1660, 1765)), (m1, (60, 1780, 410, 2000)), (m1, (490, 1815, 1020, 2012)),
         (m1, (1180, 1760, 1610, 2044)), (m1d, (400, 1515, 1010, 1795)),
         (be, (460, 1279, 800, 2030)), (be, (1418, 1350, 1782, 2039)), (be, (86, 1384, 360, 2032)), (be, (855, 1393, 1270, 2040)),
         (be, (1581, 647, 1928, 1133)), (be, (1092, 727, 1478, 1131))]
S, cols, rows = 512, 4, 3
atlas = np.zeros((rows * S, cols * S, 4), np.float32)
for i, (src, (x0, y0, x1, y1)) in enumerate(slots):
    d, al = src; cd = d[y0:y1, x0:x1]; ca = al[y0:y1, x0:x1].copy()
    lab, n = ndimage.label(ca > 0.2); keep = np.zeros_like(ca, bool); h, w = ca.shape
    for k in range(1, n + 1):   # keep the pieces rooted in the lower part of the box (no stray leaves)
        ys, xs = np.nonzero(lab == k)
        if ys.max() > h * 0.6 and len(ys) > 30: keep |= lab == k
    ca *= ndimage.binary_dilation(keep, iterations=2)
    ys, xs = np.nonzero(ca > 0.2); bx0, bx1, by0 = xs.min(), xs.max() + 1, ys.min()
    cd = cd[by0:, bx0:bx1]; ca = ca[by0:, bx0:bx1]; h, w = ca.shape
    sc = min((S - 8) / w, (S - 4) / h); nw, nh = max(1, int(w * sc)), max(1, int(h * sc))
    rgb = np.array(Image.fromarray(cd.astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(np.float32)
    a = np.array(Image.fromarray((ca * 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(np.float32)
    tile = np.zeros((S, S, 4), np.float32); ox = (S - nw) // 2; oy = S - nh
    tile[oy:, ox:ox + nw, :3] = rgb; tile[oy:, ox:ox + nw, 3] = a
    m = tile[..., 3] > 80
    idx = ndimage.distance_transform_edt(~m, return_distances=False, return_indices=True)
    tile[..., :3] = tile[..., :3][idx[0], idx[1]]   # colour bleeds into the cut-out (no dark fringes in the mip maps)
    r, c = divmod(i, cols); atlas[r * S:(r + 1) * S, c * S:(c + 1) * S] = tile
    print('{ %.4ff, %.4ff, %.4ff, %.4ff, %.3ff },' % ((c * S + ox) / (cols * S), (r * S + oy) / (rows * S), (c * S + ox + nw) / (cols * S), (r * S + S) / (rows * S), nw / nh))
Image.fromarray(atlas.clip(0, 255).astype(np.uint8), 'RGBA').save(sys.argv[2], optimize=True)
