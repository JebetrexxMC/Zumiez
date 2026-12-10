#!/usr/bin/env python3
"""Ground textures for the terrain shader (0.9.0): 2k CC0 Poly Haven scans, resized to 1024 and colour-matched
(per-channel mean / contrast) to the previous 512 textures so the shader's tuned tints keep working.
usage: make_ground.py <dir with the *_diff_2k.jpg downloads> <old terrain dir> <out terrain dir>"""
import sys, numpy as np
from PIL import Image
src, old, out = sys.argv[1:4]
pairs = {'grass': 'sparse_grass', 'meadow': 'forrest_ground_01', 'dirt': 'forest_ground_04', 'rock': 'rock_face'}
for name, ph in pairs.items():
    a = np.asarray(Image.open(f'{src}/{ph}.jpg').convert('RGB').resize((1024, 1024), Image.LANCZOS), np.float32)
    o = np.asarray(Image.open(f'{old}/{name}.jpg').convert('RGB'), np.float32)
    for c in range(3):
        a[..., c] = (a[..., c] - a[..., c].mean()) / (a[..., c].std() + 1e-3) * o[..., c].std() * 1.15 + o[..., c].mean()
    Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(f'{out}/{name}.jpg', quality=90)
    print(name, '<-', ph)
