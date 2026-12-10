#!/usr/bin/env python3
"""Zumiez - decimates the CC0 Poly Haven tree_stump_01 and dead_tree_trunk scans into small game meshes.
Writes Game/assets/trees/stump.zms and log.zms: 'ZMS1', u32 vertex count, u32 index count,
vertices (pos xyz, normal xyz, uv) as float32, indices as uint16. Usage: make_tree_meshes.py <polyhaven dir>"""
import sys, os, json, struct
import numpy as np
import pyfqmr

PH = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ph'
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Game', 'assets', 'trees')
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

def decimate(name, target, out):
    P, N, UV, F = load(name)
    s = pyfqmr.Simplify()
    s.setMesh(P, F)
    s.simplify_mesh(target_count=target, aggressiveness=6, preserve_border=True, verbose=0)
    P2, F2, _ = s.getMesh()
    # carry normals / uvs over from the nearest original vertex
    from scipy.spatial import cKDTree
    _, idx = cKDTree(P).query(P2)
    N2 = N[idx]; UV2 = UV[idx]
    # rest the model on y = 0, centred in x / z
    c = (P2.min(0) + P2.max(0)) / 2; P2 = P2 - np.array([c[0], P2[:, 1].min(), c[2]])
    print(name, len(P), '->', len(P2), 'verts', len(F2), 'tris, size', P2.max(0) - P2.min(0))
    with open(os.path.join(OUT, out), 'wb') as f:
        f.write(b'ZMS1' + struct.pack('<II', len(P2), F2.size))
        f.write(np.hstack([P2, N2, UV2]).astype(np.float32).tobytes())
        f.write(F2.astype(np.uint16).tobytes())

decimate('tree_stump_01', 1600, 'stump.zms')
decimate('dead_tree_trunk', 3000, 'log.zms')
