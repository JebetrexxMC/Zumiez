#!/usr/bin/env python3
"""Zumiez - lens flare sprite atlas (Game/assets/ui/flare.png), 4 cells of 256 x 256 in a row:
0 sun starburst (glow + diffraction spikes), 1 aperture ghost (6-blade hexagon, bright rim, faint dust),
2 halo ring with chromatic fringe, 3 anamorphic streak. Like a real camera lens flare, each element is a photo-like
sprite; the post shader places them along the sun -> screen centre axis."""
import numpy as np
from PIL import Image
N = 256
y, x = np.mgrid[0:N, 0:N].astype(np.float32)
x = (x + 0.5) / N * 2 - 1; y = (y + 0.5) / N * 2 - 1
r = np.sqrt(x * x + y * y); a = np.arctan2(y, x)
rng = np.random.default_rng(7)
edge = np.clip((1.0 - r) / 0.08, 0, 1)            # fade to black at the cell border

def burst():
    glow = np.exp(-r * 10.0) * 1.0 + np.exp(-r * 4.0) * 0.06
    spikes = np.zeros_like(r)
    for k, (n, p, w) in enumerate([(6, 0.3, 90.0), (6, 0.82, 140.0), (4, 0.1, 260.0)]):
        spikes += np.abs(np.cos(a * n / 2 + p)) ** w * (0.8 if k == 0 else 0.5)
    rnd = np.zeros_like(r)
    for _ in range(40):                            # many thin random streaks (eyelash / dust diffraction)
        t = rng.uniform(0, np.pi); wv = rng.uniform(600, 3000)
        rnd += np.abs(np.cos(a - t)) ** wv * rng.uniform(0.15, 0.5)
    s = (spikes + rnd) * np.exp(-r * 3.2) * 0.6 * (1 - np.exp(-r * 40))
    v = glow + s * 0.9
    col = np.stack([v * 1.0, v * 0.93, v * 0.82], -1)
    return col

def ghost():
    # hexagon (6 aperture blades), slightly rounded
    ang = np.mod(a, np.pi / 3) - np.pi / 6
    hexd = r * np.cos(ang) / np.cos(np.pi / 6) * 1.0
    d = hexd * 0.85 + r * 0.15
    body = np.clip((0.78 - d) / 0.03, 0, 1)
    rim = np.exp(-((d - 0.76) / 0.025) ** 2) * 0.6
    fill = 0.28 + 0.25 * d                        # brighter toward the edge like real ghosts
    dust = np.zeros_like(r)
    for _ in range(26):
        cx, cy = rng.uniform(-0.6, 0.6, 2); rr = rng.uniform(0.01, 0.04)
        dust += np.exp(-((x - cx) ** 2 + (y - cy) ** 2) / (rr * rr)) * rng.uniform(0.1, 0.3)
    v = body * (fill + dust) + rim * body
    return np.stack([v, v, v], -1)

def halo():
    rc = 0.80
    w = 0.035
    R = np.exp(-((r - rc * 1.00) / w) ** 2)
    G = np.exp(-((r - rc * 0.975) / w) ** 2)
    B = np.exp(-((r - rc * 0.95) / w) ** 2)
    var = 0.75 + 0.25 * np.cos(a * 3 + 1.0) * np.cos(a * 7)
    return np.stack([R, G, B], -1) * var[..., None] * 0.9

def streak():
    v = np.exp(-np.abs(y) * 55.0) * np.exp(-np.abs(x) * 2.2) + np.exp(-np.abs(y) * 14) * np.exp(-np.abs(x) * 5) * 0.25
    return np.stack([v * 0.55, v * 0.72, v * 1.0], -1)

cells = [burst(), ghost(), halo(), streak()]
out = np.concatenate([np.clip(c * (edge[..., None] if i != 3 else np.clip((1 - np.abs(x)) / 0.08, 0, 1)[..., None] * np.clip((1 - np.abs(y)) / 0.08, 0, 1)[..., None]), 0, 1) for i, c in enumerate(cells)], 1)
img = (np.sqrt(out) * 255 + 0.5).astype(np.uint8)   # gamma-ish storage (shader squares it back)
Image.fromarray(img, 'RGB').save('Game/assets/ui/flare.png', optimize=True)
print('wrote Game/assets/ui/flare.png', img.shape)
