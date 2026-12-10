#!/usr/bin/env python3
"""Convert the terrain2stl export (terrain-4904.stl, Chukotka coast) into the game heightmap.

The STL is a box: a flat base, walls, and a top surface sampled on a regular grid (equal arc-seconds in latitude and
longitude, so the longitude step is shorter by cos(latitude)). Sea is the flat base level; land is raised by ~1 mm.
Output: Game/assets/map/terrain.hm  = header 'ZHM1', int32 w, int32 h, float cell (m), float x0, float z0, then
int16 heights in centimetres, row-major, row 0 = north (-z). World (x, z) of sample (i, j) = (x0 + i*cell, z0 + j*cell).
The spawn point is placed at world (0, 0).
"""
import struct, sys, os
import numpy as np
from scipy import ndimage as nd

STL = sys.argv[1] if len(sys.argv) > 1 else 'terrain-4904.stl'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '../../Game/assets/map/terrain.hm')
SIZE_X = 19400.0  # play area west-east (m)
SIZE_Z = 24700.0  # play area north-south (m)
V_SCALE = 95.0    # metres per model mm, vertical
CELL = 20.0       # output grid spacing (m)
SEED = 4904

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
# reshaped relief: the coastline (land / sea shape) stays exactly as in the export, the land inside gets new
# terrain - sharper ridges, deeper valleys and a few new peaks - fading in from the shore
rng = np.random.default_rng(SEED)
def noise(shape, scale, octaves=5):
    out = np.zeros(shape); amp = 1.0; tot = 0
    for o in range(octaves):
        s_ = max(2, int(max(shape) / (scale / 2 ** o)))
        g = rng.standard_normal((s_ + 3, s_ + 3))
        z_ = nd.zoom(g, (shape[0] / s_, shape[1] / s_), order=3)[:shape[0], :shape[1]]
        out += z_ * amp; tot += amp; amp *= 0.5
    return out / tot
inland = nd.distance_transform_edt(landR) * CELL
inK = np.clip((inland - 80) / 900, 0, 1) ** 1.3
ridge = 1 - np.abs(noise(elev.shape, 180, 5)); ridge = ridge ** 3
valley = noise(elev.shape, 260, 3)
elev = elev * (0.85 + 0.35 * inK) + inK * (ridge * 95 + valley * 22) + np.clip((inland - 30) / 200, 0, 1) * 3
elev = np.maximum(elev, 0)
# sea floor: a sandy shelf that gets deeper away from the shore
dist = nd.distance_transform_edt(~landR) * CELL
depth = 1.2 + 38.0 * (1 - np.exp(-dist / 700.0)) + 0.004 * dist
h = np.where(landR, elev + 0.7, -depth)
# soften the coast into beaches (blur only near the shoreline so the mountains keep their detail)
soft = nd.gaussian_filter(h, 1.6)
nearShore = np.exp(-(nd.distance_transform_edt(landR) * CELL + dist) / 60.0)
h = h * (1 - nearShore) + soft * nearShore
h = nd.gaussian_filter(h, 0.6)
H, W = h.shape
# spawn: flattish land 0.5 - 1.5 km inland on the western land mass, close to the map centre-south
gy, gx = np.gradient(h, CELL)
slope = np.hypot(gx, gy)
inl = nd.distance_transform_edt(landR) * CELL
jj, ii = np.mgrid[0:H, 0:W]
score = np.where(landR & (inl > 250) & (inl < 900) & (h > 8) & (h < 60), 1.0, 0) / (0.05 + slope) \
    * np.exp(-((jj - H * 0.62) ** 2 + (ii - W * 0.30) ** 2) / (2 * (W * 0.15) ** 2))
sj, si = np.unravel_index(np.argmax(score), score.shape)
x0 = -si * CELL; z0 = -sj * CELL
print('grid', W, H, 'size km', W * CELL / 1000, H * CELL / 1000, 'peak', h.max(), 'spawn', si, sj, h[sj, si], 'slope', slope[sj, si])
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, 'wb') as f:
    f.write(b'ZHM1' + struct.pack('<iifff', W, H, CELL, x0, z0))
    f.write(np.clip(np.rint(h * 100), -32767, 32767).astype('<i2').tobytes())
np.save('/tmp/map_h.npy', h)
