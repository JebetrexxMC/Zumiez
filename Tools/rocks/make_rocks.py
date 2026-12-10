#!/usr/bin/env python3
"""Zumiez - photo-scanned rocks from the CC0 Poly Haven models boulder_01, rock_07 and rock_09.
Writes Game/assets/rocks/rock<k>_<lod>.zms (same ZMS1 format as the stumps: 'ZMS1', u32 vertex count, u32 index
count, float32 pos / normal / uv, uint16 indices; scaled to about 2 m across, resting on y = 0, 3 LODs) and the
texture strips rocks.jpg / rocks_n.jpg (3 x 1024 x 1024, diffuse partly desaturated so the game can tint it grey,
wet or mossy; OpenGL normal maps). Usage: make_rocks.py <polyhaven dir>   (download with the Poly Haven API:
https://api.polyhaven.com/files/<asset>, gltf 1k)"""
import sys, os, json, struct
import numpy as np
import pyfqmr
from PIL import Image
from scipy.spatial import cKDTree

PH = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ph'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Game', 'assets', 'rocks')
ROCKS = ['boulder_01', 'rock_07', 'rock_09']
LODS = [2400, 700, 180]
CT = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}

def load(name):
    g = json.load(open(f'{PH}/{name}/{name}.gltf'))
    buf = open(f'{PH}/{name}/{g["buffers"][0]["uri"]}', 'rb').read()
    def acc(i):
        a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        n = NC[a['type']]; dt = CT[a['componentType']]
        return np.frombuffer(buf, dt, a['count'] * n, off).reshape(a['count'], n).astype(np.float64 if dt == np.float32 else np.int64)
    p = g['meshes'][0]['primitives'][0]
    return acc(p['attributes']['POSITION']), acc(p['attributes']['NORMAL']), acc(p['attributes']['TEXCOORD_0']), acc(p['indices']).reshape(-1, 3)

def write(path, P, N, UV, F):
    with open(path, 'wb') as f:
        f.write(b'ZMS1' + struct.pack('<II', len(P), F.size))
        f.write(np.hstack([P, N, UV]).astype(np.float32).tobytes())
        f.write(F.astype(np.uint16).tobytes())

os.makedirs(OUT, exist_ok=True)
dif, nor = [], []
for k, name in enumerate(ROCKS):
    P, N, UV, F = load(name)
    c = (P.min(0) + P.max(0)) / 2
    P = P - np.array([c[0], P[:, 1].min(), c[2]])
    ext = P.max(0) - P.min(0)
    P = P * (2.0 / max(ext[0], ext[2]))            # 2 m across (like the old unit rock)
    tree = cKDTree(P)
    # weld the UV-seam duplicates (the scans are split along their seams, which would block the decimation)
    q = np.round(P / 1e-4).astype(np.int64)
    _, first, inv = np.unique(q, axis=0, return_index=True, return_inverse=True)
    Pw, Fw = P[first], inv.reshape(-1)[F]
    Fw = Fw[(Fw[:, 0] != Fw[:, 1]) & (Fw[:, 1] != Fw[:, 2]) & (Fw[:, 0] != Fw[:, 2])]
    for l, target in enumerate(LODS):
        s = pyfqmr.Simplify(); s.setMesh(Pw, Fw)
        s.simplify_mesh(target_count=target, aggressiveness=7, preserve_border=False, verbose=0)
        P2, F2, _ = s.getMesh()
        # smooth normals from the decimated surface
        fn = np.cross(P2[F2[:, 1]] - P2[F2[:, 0]], P2[F2[:, 2]] - P2[F2[:, 0]])
        N2 = np.zeros_like(P2)
        for j in range(3): np.add.at(N2, F2[:, j], fn)
        N2 /= np.maximum(1e-12, np.linalg.norm(N2, axis=1))[:, None]
        # UVs per triangle corner: of the original vertices near each corner (several near a seam), take the ones
        # that agree with each other, so no triangle stretches across the texture atlas
        dist, nb = tree.query(P2, k=8)
        cand = UV[nb]                                    # (nv, 8, 2)
        Po, No, Uo = [], [], []
        for t in F2:
            c0 = cand[t[0]][0]
            uv1 = cand[t[1]][np.argmin(((cand[t[1]] - c0) ** 2).sum(1))]
            uv2 = cand[t[2]][np.argmin(((cand[t[2]] - c0) ** 2).sum(1))]
            m = (uv1 + uv2) / 2
            uv0 = cand[t[0]][np.argmin(((cand[t[0]] - m) ** 2).sum(1))]
            for v, uv in zip(t, (uv0, uv1, uv2)): Po.append(P2[v]); No.append(N2[v]); Uo.append(uv)
        Po, No, Uo = np.array(Po), np.array(No), np.array(Uo)
        Fo = np.arange(len(Po)).reshape(-1, 3)
        # merge identical corners again (same position and uv)
        key = np.round(np.hstack([Po / 1e-5, Uo / 1e-6])).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        Po, No, Uo, Fo = Po[first], No[first], Uo[first], inv.reshape(-1)[Fo]
        write(os.path.join(OUT, f'rock{k}_{l}.zms'), Po, No, Uo, Fo)
        print(name, 'lod', l, len(Po), 'verts', len(Fo), 'tris, size', (Po.max(0) - Po.min(0)).round(2))
    d = Image.open(f'{PH}/{name}/textures/{name}_diff_1k.jpg').convert('RGB').resize((1024, 1024), Image.LANCZOS)
    a = np.asarray(d).astype(np.float32) / 255.0
    lum = a @ np.array([0.3, 0.59, 0.11])
    a = a * 0.45 + lum[..., None] * 0.55             # mostly grey: tinted in game (granite grey, wet, mossy)
    a = a * (0.5 / max(0.05, a.mean()))              # same mean brightness for all three
    dif.append(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)))
    nor.append(Image.open(f'{PH}/{name}/textures/{name}_nor_gl_1k.jpg').convert('RGB').resize((1024, 1024), Image.LANCZOS))
for imgs, fn in ((dif, 'rocks.jpg'), (nor, 'rocks_n.jpg')):
    strip = Image.new('RGB', (1024, 1024 * len(imgs)))
    for i, im in enumerate(imgs): strip.paste(im, (0, 1024 * i))
    strip.save(os.path.join(OUT, fn), quality=90)
