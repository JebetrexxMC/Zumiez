#!/usr/bin/env python3
"""Convert the terrain2stl export (terrain-4904.stl, Chukotka coast) into the game heightmap.

The STL is a box: a flat base, walls, and a top surface sampled on a regular grid (equal arc-seconds in latitude and
longitude, so the longitude step is shorter by cos(latitude)). Sea is the flat base level; land is raised by ~1 mm.
Output: Game/assets/map/terrain.hm  = header 'ZHM2', int32 w, int32 h, float cell (m), float x0, float z0, float scale,
then int16 heights * scale (m), row-major, row 0 = north (-z). World (x, z) of sample (i, j) = (x0 + i*cell, z0 + j*cell).
The spawn point is placed at world (0, 0).
"""
import struct, sys, os
import numpy as np
from scipy import ndimage as nd

STL = sys.argv[1] if len(sys.argv) > 1 else 'terrain-4904.stl'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '../../Game/assets/map/terrain.hm')
SIZE_X = 24700.0  # play area west-east (m)
SIZE_Z = 19400.0  # play area north-south (m)
V_SCALE = 95.0    # metres per model mm, vertical
CELL = 20.0       # output grid spacing (m)
SEED = 4904
HSCALE = 0.04    # metres per stored int16 step (+-1310 m)

d = open(STL, 'rb').read()
n = struct.unpack('<I', d[80:84])[0]
a = np.frombuffer(d[84:84 + n * 50], dtype=np.dtype([('n', '<3f4'), ('v', '<9f4'), ('a', '<u2')]))
a = a[a['n'][:, 2] > 0.01]                     # top surface only
v = a['v'].reshape(-1, 3)
xs = np.unique(v[:, 0]); dx = float(np.median(np.diff(xs)))
ys = np.unique(v[:, 1]); dy = float(np.median(np.diff(ys)))
ix = np.rint((v[:, 0] - xs[0]) / dx).astype(int); iy = np.rint((ys[-1] - v[:, 1]) / dy).astype(int)
Z = np.full((iy.max() + 1, ix.max() + 1), np.nan, np.float64); Z[iy, ix] = v[:, 2]
Z = Z[:, ~np.isnan(Z).all(0)]; Z = Z[~np.isnan(Z).all(1)]
Z = np.where(np.isnan(Z), np.nanmin(Z), Z)
base = Z.min(); z = Z - base
land = z > 0.5
elev = np.where(land, np.maximum(z - 1.0, 0.0), 0.0) * V_SCALE          # metres above sea level
# resample to an isotropic grid
sx = (SIZE_X / CELL + 1) / Z.shape[1]; sy = (SIZE_Z / CELL + 1) / Z.shape[0]
elev = nd.zoom(elev, (sy, sx), order=3); landR = nd.zoom(land.astype(np.float32), (sy, sx), order=1) > 0.5
elev = np.maximum(elev, 0)
# one land mass: the export has a western and an eastern shore with a strait between them. Fill the strait so the
# two become a single connected land area (row by row between the outermost land, then a natural, ragged coast);
# the outer coastlines stay as in the export.
span = np.zeros_like(landR)
for j in range(landR.shape[0]):
    c = np.nonzero(landR[j])[0]
    if len(c):
        span[j, c[0]:c[-1] + 1] = True
span = nd.binary_closing(span, structure=np.ones((25, 25)), iterations=2)
_rng0 = np.random.default_rng(SEED + 1)
wob = nd.gaussian_filter(_rng0.standard_normal(span.shape), 14); wob /= wob.std()
# a wide blur rounds the filled block, multi-scale noise breaks it into bays, capes and headlands
soft = nd.gaussian_filter(span.astype(np.float32), 38)
wob2 = nd.gaussian_filter(_rng0.standard_normal(span.shape), 5); wob2 /= wob2.std()
coast = soft + wob * 0.20 + wob2 * 0.06
landR = (landR & (soft > 0.25)) | ((coast > 0.5) & (soft > 0.12))
landR = nd.binary_fill_holes(landR)
# reshaped relief: the coastline (land / sea shape) stays exactly as in the export, the land inside gets new
# terrain - sharper ridges, deeper valleys and a few new peaks - fading in from the shore
rng = np.random.default_rng(SEED)
def noise(shape, scale, octaves=5):
    out = np.zeros(shape); amp = 1.0; tot = 0
    for o in range(octaves):
        sh_ = max(2, int(shape[0] / (scale / 2 ** o))); sw_ = max(2, int(shape[1] / (scale / 2 ** o)))
        g = rng.standard_normal((sh_ + 3, sw_ + 3))          # isotropic: same cell size in both directions
        z_ = nd.zoom(g, (shape[0] / sh_, shape[1] / sw_), order=3)[:shape[0], :shape[1]]
        out += z_ * amp; tot += amp; amp *= 0.5
    out = out / tot
    return (out - out.mean()) / (out.std() + 1e-9)    # unit variance, so the amplitudes below are in metres
inland = nd.distance_transform_edt(landR) * CELL
def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def ridged(shape, scale, octaves, sharp):
    """mountain ranges: sharp crests, but the slopes keep falling into V valleys instead of flat lows"""
    out = np.zeros(shape); amp = 1.0; tot = 0
    for o in range(octaves):
        r = 1 - np.sqrt(noise(shape, scale / 2 ** o, 1) ** 2 + 0.03) * 0.55   # softened crease
        out += np.clip(r, 0, 1) ** sharp * amp; tot += amp; amp *= 0.5
    out = out / tot
    return (out - out.mean()) / (out.std() + 1e-9)
# Real land has relief at every scale, layered on top of each other. Nothing here is a flat plain:
#   massifs (~6 km)      broad rise and fall of whole regions
#   mountains (~2 km)    ridged ranges; a mask makes some areas big mountains, others small ones
#   hills (~600 m), knolls (~160 m), hummocks (~50 m)
#   river valleys        winding V-shaped cuts (|noise| lines)
#   rock strata          terraced ledges and cliff bands where hard layers outcrop (partial, masked)
#   fields               some lowland areas stay gently rolling meadows (lower relief, never flat)
inK = np.clip((inland - 40) / 450, 0, 1) ** 1.2
massif = noise(elev.shape, 300, 3)
mmask = sstep(-0.6, 0.9, noise(elev.shape, 380, 2))                  # where the big mountains are
mount = ridged(elev.shape, 110, 2, 1.7) + noise(elev.shape, 30, 2) * 0.25   # small scales smooth (ridged ones made ring creases)
hills = noise(elev.shape, 30, 4)
knoll = noise(elev.shape, 8, 3)
hummock = noise(elev.shape, 2.6, 2)
# river valleys: |noise| zero lines form closed loops, so a second noise cuts them into open, winding segments
rivers = (1 - np.clip(np.abs(noise(elev.shape, 95, 3)) * 1.6, 0, 1)) ** 2 * sstep(0.0, 0.8, noise(elev.shape, 70, 2))
field = sstep(0.4, 1.4, noise(elev.shape, 240, 2)) * (1 - mmask)       # rolling meadows away from the mountains
big = (massif * 30
       + np.log1p(np.exp((mount + 0.8) * 1.6)) / 1.6 * (38 + 90 * mmask)   # ranges rise above the land, never dig pits
       - rivers * (14 + 20 * mmask))
# alpine massifs (forest photo reference): sharp, jagged snow peaks rising out of the big mountain areas
alpM = sstep(0.35, 0.95, mmask) * sstep(-0.2, 0.8, noise(elev.shape, 260, 2))
alp = np.clip(ridged(elev.shape, 60, 3, 2.6) + 1.0, 0, None) ** 1.7
big = big + alp * alpM * 48.0 + alpM * 13.0   # (0.8: half the old height - the main massif towered over everything)
# domain warp of the large forms: bends the ridge lines (otherwise they follow closed noise contours, like rings)
_jj, _ii = np.mgrid[0:big.shape[0], 0:big.shape[1]].astype(np.float64)
wy_ = noise(big.shape, 160, 3) * 34.0; wx_ = noise(big.shape, 160, 3) * 34.0   # strong warp: no ring-shaped ridges
big = nd.map_coordinates(big, [_jj + wy_, _ii + wx_], order=3, mode='nearest')
relief = big + hills * (21 - 9 * field) + knoll * 4.5 + hummock * 1.1
relief *= 1 - 0.4 * field
# the export's rows are coarser than its columns, which leaves north-south streaks; inland only its broad shape is kept
broad = nd.gaussian_filter(elev, 22)
elev = elev * (1 - inK) + broad * inK * 1.1
elev = elev + inK * (relief + 12) + np.clip((inland - 30) / 200, 0, 1) * 3
STRATA_K = float(__import__("os").environ.get("STRATA_K", "1"))
# rock strata: terraced ledges (steps of 9-16 m) blended in where the strata mask is on, strongest on mountain sides
strata = sstep(0.2, 1.2, noise(elev.shape, 160, 2)) * inK * (0.35 + 0.65 * mmask)
step = 9 + 7 * sstep(-1, 1, noise(elev.shape, 500, 1))
t = elev / step
terr = (np.floor(t) + sstep(0.30, 0.70, t - np.floor(t))) * step
gy_, gx_ = np.gradient(elev, CELL)
onSlope = sstep(0.18, 0.45, np.hypot(gx_, gy_))      # strata outcrop on hill / mountain sides, not on flat ground
elev = elev + (terr - elev) * strata * onSlope * 0.18 * STRATA_K
# soft floor instead of a clamp: low ground is compressed toward ~0 but keeps its shape (a hard clamp made flat plains)
F = 14.0
elev = np.where(elev > F, elev, F * np.exp((elev - F) / F))
# sea floor: a sandy shelf that gets deeper away from the shore
dist = nd.distance_transform_edt(~landR) * CELL
depth = 1.2 + 38.0 * (1 - np.exp(-dist / 700.0)) + 0.004 * dist
h = np.where(landR, elev + 0.7, -depth)
# soften the coast into beaches (blur only near the shoreline so the mountains keep their detail)
soft = nd.gaussian_filter(h, 1.6)
nearShore = np.exp(-(nd.distance_transform_edt(landR) * CELL + dist) / 60.0)
h = h * (1 - nearShore) + soft * nearShore
h = nd.gaussian_filter(h, 0.6)
# the tallest mountain is cut down further: heights above 330 m are compressed to half
h = np.where(h > 330.0, 330.0 + (h - 330.0) * 0.5, h)
H, W = h.shape
# --- rivers: two big ones and a small one, found as least-cost paths from valley sources down to the sea ---------
# The water surface of the game is the sea level, so a river bed is carved just below it; the paths prefer low
# valleys (cost grows with height) and the valley walls rise as a gorge where the river crosses higher ground.
import heapq
from scipy.spatial import cKDTree
DS = 3
hs = h[::DS, ::DS]; Hs, Ws = hs.shape
cost = 1.0 + (np.maximum(hs, 0) / 18.0) ** 2
dist_ = np.full(hs.shape, np.inf); pred = np.full(hs.shape + (2,), -1, np.int32)
sea = hs < -0.5
pq = []
for j, i in zip(*np.nonzero(sea & (nd.binary_dilation(~sea)))):
    dist_[j, i] = 0; heapq.heappush(pq, (0.0, int(j), int(i)))
nb = [(-1, 0, 1.0), (1, 0, 1.0), (0, -1, 1.0), (0, 1, 1.0), (-1, -1, 1.414), (-1, 1, 1.414), (1, -1, 1.414), (1, 1, 1.414)]
while pq:
    dd, j, i = heapq.heappop(pq)
    if dd > dist_[j, i]: continue
    for a_, b_, w_ in nb:
        y_, x_ = j + a_, i + b_
        if 0 <= y_ < Hs and 0 <= x_ < Ws and not sea[y_, x_]:
            nd_ = dd + w_ * 0.5 * (cost[j, i] + cost[y_, x_])
            if nd_ < dist_[y_, x_]:
                dist_[y_, x_] = nd_; pred[y_, x_] = (j, i); heapq.heappush(pq, (nd_, y_, x_))
def trace(j, i):
    pts = [(j, i)]
    while not sea[j, i] and pred[j, i, 0] >= 0:
        j, i = pred[j, i]; pts.append((int(j), int(i)))
    return pts
inl_s = nd.distance_transform_edt(~sea) * CELL * DS
relief_s = nd.maximum_filter(hs, 25) - hs
rivers_out = []
taken = np.zeros(hs.shape, bool)
specs = [(40.0, -2.8, 7500), (40.0, -2.8, 5000), (17.0, -1.6, 3500)]   # half width (m), bed (m), min length (m)
for hw, bed, minLen in specs:
    cand = (hs > 20) & (hs < 110) & (inl_s > 1800) & (relief_s > 60) & ~nd.binary_dilation(taken, iterations=int(3500 / (CELL * DS)))
    if hw < 30: cand = (hs > 15) & (hs < 60) & (inl_s > 1200) & (relief_s > 60) & ~nd.binary_dilation(taken, iterations=int(2500 / (CELL * DS)))
    js, is_ = np.nonzero(cand)
    best = None
    order = np.argsort(-(dist_[js, is_] if hw > 30 else -np.hypot(js - Hs * 0.55, is_ - Ws * 0.45)))
    for k in order[:12000]:
        pts = trace(js[k], is_[k])
        L = len(pts) * CELL * DS
        hmax = max(hs[p] for p in pts)
        if L >= minLen and hmax < 230 and not any(taken[p] for p in pts[: int(len(pts) * 0.6)]):
            best = pts; break
    if best is None: print('river not found', hw); continue
    # stop where it joins an earlier river (becomes its tributary)
    cut = next((n_ for n_, p in enumerate(best) if taken[p]), len(best))
    best = best[:cut + 1]
    for p in best: taken[p] = True
    P = np.array([(i_ * DS, j_ * DS) for j_, i_ in best], np.float64)
    for _ in range(3):   # Chaikin smoothing
        Q = np.empty((len(P) * 2 - 2, 2)); Q[0::2] = 0.75 * P[:-1] + 0.25 * P[1:]; Q[1::2] = 0.25 * P[:-1] + 0.75 * P[1:]
        Q[0] = P[0]; Q[-1] = P[-1]; P = Q
    # resample every ~10 m, then meander at several scales with a wandering phase (real rivers never bend evenly)
    seg = np.r_[0, np.cumsum(np.hypot(*np.diff(P, axis=0).T))]
    su = np.arange(0, seg[-1], 0.5)
    P = np.c_[np.interp(su, seg, P[:, 0]), np.interp(su, seg, P[:, 1])]
    seg = su
    tang = np.gradient(P, axis=0); tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
    rr = np.random.default_rng(SEED + 31 + len(rivers_out))
    def walk(n, sm):
        return nd.gaussian_filter1d(rr.standard_normal(n), sm, mode='nearest') * np.sqrt(sm)
    L_ = seg * CELL
    ph = walk(len(seg), 60) * 0.9
    kA = hw / 40.0
    fade = np.clip(seg * CELL / 600.0, 0, 1) * np.clip((seg[-1] - seg) * CELL / 400.0, 0, 1)   # keep the mouth / source in place
    mea = (np.sin(L_ / 260.0 + ph + len(rivers_out)) * (3.2 + 1.6 * np.abs(walk(len(seg), 120))) * kA
           + np.sin(L_ / 95.0 + ph * 2.1) * 1.1 * kA + np.sin(L_ / 37.0 + ph * 3.3) * 0.35) * fade
    P = P + np.c_[-tang[:, 1], tang[:, 0]] * mea[:, None]
    P = np.c_[nd.gaussian_filter1d(P[:, 0], 2, mode='nearest'), nd.gaussian_filter1d(P[:, 1], 2, mode='nearest')]
    # width: narrow near the source, widening downstream, wider at the bends, with irregular pinches and pools
    hwP = hw * (0.55 + 0.45 * seg / seg[-1]) * np.clip(1.0 + 0.22 * walk(len(seg), 25), 0.65, 1.45)
    rivers_out.append((hw, bed, P, hwP))
    print('river', hw * 2, 'm wide, length %.1f km' % (seg[-1] * CELL / 1000), 'from', P[0], 'to', P[-1])
jjf, iif = np.mgrid[0:H, 0:W]
cells = np.c_[iif.ravel(), jjf.ravel()].astype(np.float64)
riverD = np.full(H * W, 1e9)
bankN = noise((H, W), 4, 3)            # small scale roughness of the banks (unit variance)
bankM = noise((H, W), 40, 2)           # where the valley floor is wide / narrow
def smin(a_, b_, k_):
    m_ = np.minimum(a_, b_); return m_ - k_ * np.log1p(np.exp(-np.abs(a_ - b_) / k_))
for hw, bed, P, hwP in rivers_out:
    tang = np.gradient(P, axis=0); tang /= np.linalg.norm(tang, axis=1, keepdims=True) + 1e-9
    curv = np.gradient(np.unwrap(np.arctan2(tang[:, 1], tang[:, 0])))           # signed turn per point
    curv = nd.gaussian_filter1d(curv, 6) / 0.5 / CELL                          # 1 / metres
    tree = cKDTree(P)
    d_, k_ = tree.query(cells, distance_upper_bound=700 / CELL)
    ok = ~np.isinf(d_)
    k_ = np.where(ok, k_, 0)
    d_ = np.where(ok, d_ * CELL, 1e9)
    rel = cells - P[k_]
    side = np.sign(tang[k_, 0] * rel[:, 1] - tang[k_, 1] * rel[:, 0])           # left / right of the flow
    cv = curv[k_]
    outer = np.clip(-side * cv * 400.0, -1, 1)                                   # +1 outside of a bend (cut bank), -1 inside (point bar)
    outer = nd.gaussian_filter(outer.reshape(H, W), 2.5).ravel()                 # no streaks where the nearest point jumps
    cv = nd.gaussian_filter(cv.reshape(H, W), 2.5).ravel()
    hwc = nd.gaussian_filter((hwP[k_] * (1 + 0.12 * np.clip(np.abs(cv) * 400, 0, 1))).reshape(H, W), 1.5).ravel()
    riverD = np.minimum(riverD, d_ - hwc)
    u = np.clip(d_ / hwc, 0, None)
    bn = bankN.ravel()
    # channel: deepest along the cut bank, a gravel bar rising toward the inner bank of the bends
    bedD = bed * (0.75 + 0.35 * np.clip(np.abs(cv) * 400, 0, 1))
    us = np.clip(u + 0.35 * outer * u, 0, 1)
    chan = bedD * (1 - us ** 2) + 0.3 * us ** 2
    bar = (outer < -0.25) & (u > 0.45)
    chan = np.where(bar, np.maximum(chan, -0.25 + 0.6 * (u - 0.45) + 0.25 * bn), chan)
    # banks: steep low cut bank on the outside, wide gentle floodplain with a terrace, then the valley walls
    o_ = np.maximum(d_ - hwc, 0)
    cut = np.where(outer > 0.2, 0.55 + 0.6 * outer, 0.10)                       # rise per metre of the first few metres
    bankH = np.minimum(o_ * cut, 1.4 + 1.6 * np.clip(outer, 0, 1)) + 0.35
    fpW = np.clip(70 + 140 * bankM.ravel() - 90 * np.clip(outer, 0, 1), 15, 330)   # floodplain width
    fp = bankH + o_ * 0.010 + sstep(0.5, 0.65, o_ / fpW) * (2.5 + 2.0 * bn.clip(-1, 1))   # terrace step
    wall = np.maximum(o_ - fpW, 0)
    prof = fp + wall * (0.10 + 0.06 * bankM.ravel().clip(-1, 1)) + (wall / 90.0) ** 2 * 6.0
    prof = prof + bn * 0.45 * np.clip(o_ / 6.0, 0, 1)
    prof = np.where(u < 1, chan, prof)
    h = smin(h, prof.reshape(H, W), np.where(u < 1.3, 1.0, 6.0).reshape(H, W))
riverD = riverD.reshape(H, W)
# --- erosion: water running down the slopes cuts gullies and drainage lines, the debris builds fans at the foot of
# the slopes, then loose material slides down until the slopes rest at the talus angle (no perfectly smooth noise)
import ctypes, subprocess
_so = '/tmp/zumiez_erode.so'
subprocess.check_call(['gcc', '-O2', '-shared', '-fPIC', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'erode.c'), '-o', _so, '-lm'])
_lib = ctypes.CDLL(_so)
_lib.erode.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_float, ctypes.c_int, ctypes.c_uint32, ctypes.c_float, ctypes.c_int, ctypes.c_float]
_h32 = np.ascontiguousarray(h, np.float32); _land = np.ascontiguousarray(landR & (h > 1.5) & (riverD > 3), np.uint8)
_h0 = _h32.copy()
_lib.erode(_h32.ctypes.data, _land.ctypes.data, _h32.shape[1], _h32.shape[0], CELL, int(_h32.size * float(os.environ.get('ERODE_N', '5'))), SEED, float(os.environ.get('ERODE_K', '1')), 25, 0.9)
_dE = _h32.astype(np.float64) - _h0
print('erosion: max cut %.1f m, max fill %.1f m' % (-_dE.min(), _dE.max()))
h = _h32.astype(np.float64)
# spawn: flattish land 0.5 - 1.5 km inland on the western land mass, close to the map centre-south
gy, gx = np.gradient(h, CELL)
slope = np.hypot(gx, gy)
inl = nd.distance_transform_edt(landR) * CELL
jj, ii = np.mgrid[0:H, 0:W]
relief1k = nd.maximum_filter(h, 50) - nd.minimum_filter(h, 50)
score = np.where(landR & (inl > 250) & (inl < 1200) & (h > 8) & (h < 90) & (slope < 0.16) & (riverD > 120), 1.0, 0) \
    * np.exp(-((slope - 0.07) / 0.05) ** 2) * np.clip(relief1k / 150, 0, 1.5) \
    * np.exp(-((jj - H * 0.55) ** 2 + (ii - W * 0.45) ** 2) / (2 * (W * 0.18) ** 2))
sj, si = np.unravel_index(np.argmax(score), score.shape)
x0 = -si * CELL; z0 = -sj * CELL
print('grid', W, H, 'size km', W * CELL / 1000, H * CELL / 1000, 'peak', h.max(), 'spawn', si, sj, h[sj, si], 'slope', slope[sj, si])
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, 'wb') as f:
    f.write(b'ZHM2' + struct.pack('<iifff', W, H, CELL, x0, z0) + struct.pack('<f', HSCALE))
    f.write(np.clip(np.rint(h / HSCALE), -32767, 32767).astype('<i2').tobytes())
# river centre lines for the game (rocks in the beds, no trees in the water): 'R half_width bed n' then n 'x z'
with open(os.path.join(os.path.dirname(OUT), 'rivers.txt'), 'w') as f:
    for hw, bed, P, hwP in rivers_out:   # every 3rd point: x z half-width
        f.write('R %.1f %.2f %d\n' % (hw, bed, len(P[::3])))
        for (px, pz), q in zip(P[::3], hwP[::3]): f.write('%.1f %.1f %.1f\n' % (x0 + px * CELL, z0 + pz * CELL, q))
np.save('/tmp/map_h.npy', h)
