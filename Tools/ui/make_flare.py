#!/usr/bin/env python3
"""Zumiez - lens flare sprite atlas (Game/assets/ui/flare.png), 4 cells of 256 x 256 in a row, modelled on the
reference photo Docs/flare-76254.jpg (a real camera flare of a clear-sky sun):
0 sun glow    - small white-hot core, soft bloom and a faint short vertical glint (no starburst spikes)
1 ghost       - small round, soft-edged disc, slightly brighter at the middle (round aperture, no hexagon)
2 large disc  - big, very faint, soft circular disc (the wide pale haze discs in the photo)
3 veil        - wide, smooth haze around the sun (veiling glare that lightens the sky)
The post shader places them along the sun -> screen centre axis and tints them."""
import numpy as np
from PIL import Image
N = 256
y, x = np.mgrid[0:N, 0:N].astype(np.float32)
x = (x + 0.5) / N * 2 - 1; y = (y + 0.5) / N * 2 - 1
r = np.sqrt(x * x + y * y)
edge = np.clip((1.0 - r) / 0.10, 0, 1)            # fade to black at the cell border

def sun():
    core = np.clip((0.10 - r) / 0.03, 0, 1)        # white disc that reads as the burnt-out sun
    bloom = np.exp(-(r / 0.16) ** 2) * 0.85 + np.exp(-r * 6.0) * 0.35 + np.exp(-r * 2.6) * 0.08
    glint = np.exp(-np.abs(x) * 70) * np.exp(-np.abs(y) * 5.5) * 0.30   # short vertical glint like the photo
    v = np.clip(core + bloom + glint, 0, 1.6)
    return np.stack([v, v * 0.98, v * 0.94], -1)

def ghost():
    body = np.clip((0.80 - r) / 0.22, 0, 1) ** 1.5          # soft round edge
    v = body * (0.55 + 0.45 * np.exp(-(r / 0.45) ** 2)) + np.exp(-((r - 0.62) / 0.10) ** 2) * 0.12 * body
    return np.stack([v, v, v], -1)

def disc():
    v = np.clip((0.86 - r) / 0.30, 0, 1) ** 2 * (0.7 + 0.3 * r)   # faint, flat, slightly brighter toward the rim
    return np.stack([v, v, v], -1)

def veil():
    v = np.exp(-(r / 0.42) ** 2) * 0.8 + np.exp(-r * 3.0) * 0.2
    return np.stack([v, v, v], -1)

cells = [sun(), ghost(), disc(), veil()]
out = np.concatenate([np.clip(c * edge[..., None], 0, 1) for c in cells], 1)
img = (np.sqrt(out) * 255 + 0.5).astype(np.uint8)   # gamma-ish storage (shader squares it back)
Image.fromarray(img, 'RGB').save('Game/assets/ui/flare.png', optimize=True)
print('wrote Game/assets/ui/flare.png', img.shape)
