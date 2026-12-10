#!/usr/bin/env python3
"""Convert a CMU motion-capture BVH (cgspeed conversion) into a Zumiez .zanim loop.

The BVH rest pose has identity rotations, so for every joint the global rotation is exactly the
"bind -> animated" model-space rotation the game expects, and the bind direction of a bone is the
offset of its child joint. CMU axes are +Y up, +X = the actor's left, +Z forward: the same as ours.

The root yaw is removed (the run goes straight along +Z), cycles are cut at the left-ankle-forward
peaks (phase 0 = left foot forward), averaged and resampled to NS samples.

usage: bvh2zanim.py out.zanim clip.bvh [first_cycle last_cycle]
"""
import sys, struct, numpy as np

def parse(path):
    tok = open(path).read().split()
    i = 0; joints = []; stack = []
    while tok[i] != 'MOTION':
        t = tok[i]
        if t in ('ROOT', 'JOINT'):
            joints.append(dict(name=tok[i + 1], parent=stack[-1] if stack else -1, ch=[], end=None)); i += 2
        elif t == 'End':
            joints[stack[-1]]['endpending'] = True; i += 2; stack.append(-2)
        elif t == '{':
            if stack and stack[-1] == -2: stack[-1] = -3
            else: stack.append(len(joints) - 1)
            i += 1
        elif t == '}':
            stack.pop(); i += 1
        elif t == 'OFFSET':
            o = np.array([float(x) for x in tok[i + 1:i + 4]])
            if stack[-1] == -3: joints[stack[-2]]['end'] = o
            else: joints[stack[-1]]['off'] = o
            i += 4
        elif t == 'CHANNELS':
            n = int(tok[i + 1]); joints[stack[-1]]['ch'] = tok[i + 2:i + 2 + n]; i += 2 + n
        else: i += 1
    nf = int(tok[i + 2]); ft = float(tok[i + 5]); vals = np.array([float(x) for x in tok[i + 6:]]).reshape(nf, -1)
    return joints, vals, ft

def rot(ax, a):
    c, s = np.cos(a), np.sin(a)
    return {'X': np.array([[1,0,0],[0,c,-s],[0,s,c]]), 'Y': np.array([[c,0,s],[0,1,0],[-s,0,c]]), 'Z': np.array([[c,-s,0],[s,c,0],[0,0,1]])}[ax]

def fk(joints, vals):
    nf = len(vals); nj = len(joints)
    R = np.zeros((nf, nj, 3, 3)); P = np.zeros((nf, nj, 3))
    for f in range(nf):
        k = 0
        for j, J in enumerate(joints):
            lr = np.eye(3); lp = J['off'].copy()
            for c in J['ch']:
                v = vals[f, k]; k += 1
                if c.endswith('position'): lp = lp + np.array([v if c[0] == a else 0 for a in 'XYZ']) * (1 if J['parent'] < 0 else 0) + (0 if J['parent'] < 0 else 0)
                else: lr = lr @ rot(c[0], np.radians(v))
            if J['parent'] < 0: R[f, j] = lr; P[f, j] = lp
            else: R[f, j] = R[f, J['parent']] @ lr; P[f, j] = P[f, J['parent']] + R[f, J['parent']] @ J['off']
    return R, P

def quat(R):
    w = np.sqrt(max(0., 1 + R[0,0] + R[1,1] + R[2,2])) / 2
    x = np.sqrt(max(0., 1 + R[0,0] - R[1,1] - R[2,2])) / 2
    y = np.sqrt(max(0., 1 - R[0,0] + R[1,1] - R[2,2])) / 2
    z = np.sqrt(max(0., 1 - R[0,0] - R[1,1] + R[2,2])) / 2
    x = np.copysign(x, R[2,1] - R[1,2]); y = np.copysign(y, R[0,2] - R[2,0]); z = np.copysign(z, R[1,0] - R[0,1])
    q = np.array([x, y, z, w]); return q / np.linalg.norm(q)

# our bone <- (bvh joint whose rotation is used, bvh joint the bone points to: its offset is the bind direction)
MAP = [('pelvis', 'Hips', None), ('spine_01', 'LowerBack', 'Spine'), ('spine_02', 'Spine', 'Spine1'), ('spine_03', 'Spine1', 'Neck1')]
for s, a in (('l', 'Left'), ('r', 'Right')):
    MAP += [('thigh_' + s, a + 'UpLeg', a + 'Leg'), ('calf_' + s, a + 'Leg', a + 'Foot'), ('foot_' + s, a + 'Foot', a + 'ToeBase'),
            ('ball_' + s, a + 'ToeBase', '#end'), ('clavicle_' + s, a + 'Shoulder', a + 'Arm'), ('upperarm_' + s, a + 'Arm', a + 'ForeArm')]

def main():
    out, path = sys.argv[1], sys.argv[2]
    joints, vals, ft = parse(path)
    idx = {J['name']: i for i, J in enumerate(joints)}
    R, P = fk(joints, vals); nf = len(vals)
    hipP = P[:, idx['Hips']]
    d = hipP[-1] - hipP[0]; yaw = np.arctan2(d[0], d[2])
    c, s = np.cos(-yaw), np.sin(-yaw); H = np.array([[c,0,s],[0,1,0],[-s,0,c]])
    hip = hipP @ H.T
    lrel = (P[:, idx['LeftFoot']] - hipP) @ H.T
    # left ankle forward peaks = cycle starts
    z = lrel[:, 2]
    peaks = [f for f in range(3, nf - 3) if z[f] == max(z[f - 3:f + 4]) and z[f] > 0]
    cuts = peaks if len(sys.argv) < 5 else peaks[int(sys.argv[3]):int(sys.argv[4]) + 1]
    if len(cuts) < 2: sys.exit(f'need 2 left-forward peaks, found {peaks}')
    NS = 32
    tracks = {o: np.zeros((NS + 1, 4)) for o, *_ in MAP}; root = np.zeros((NS + 1, 3))
    ncyc = len(cuts) - 1
    for k in range(NS + 1):
        acc = {o: np.zeros(4) for o, *_ in MAP}; racc = np.zeros(3)
        for cI in range(ncyc):
            a, b = cuts[cI], cuts[cI + 1]
            fl = a + k / NS * (b - a); f0 = int(np.floor(fl)); f1 = min(f0 + 1, nf - 1); t = fl - f0
            for o, jn, _ in MAP:
                q0 = quat(H @ R[f0, idx[jn]]); q1 = quat(H @ R[f1, idx[jn]])
                if np.dot(q0, q1) < 0: q1 = -q1
                q = q0 * (1 - t) + q1 * t
                if np.dot(q, acc[o]) < 0: q = -q
                acc[o] += q / np.linalg.norm(q)
            # hip relative to the straight-line progress of this cycle
            prog = hip[a] + (hip[b] - hip[a]) * (fl - a) / (b - a)
            hp = hip[f0] * (1 - t) + hip[f1] * t
            racc += np.array([hp[0] - prog[0], hp[1], hp[2] - prog[2]])
        for o in acc: tracks[o][k] = acc[o] / np.linalg.norm(acc[o])
        root[k] = racc / ncyc
    # close the loop: spread the end -> start mismatch over the cycle (a single captured cycle never matches exactly)
    for o in tracks:
        q0, q1 = tracks[o][0], tracks[o][NS]
        if np.dot(q0, q1) < 0: q1 = -q1
        for k in range(NS + 1):
            u = k / NS
            # nlerp toward a version of the curve that starts and ends on the average of both ends
            q = tracks[o][k]; tgt = q0 * (1 - u) + q1 * u; tgt /= np.linalg.norm(tgt); mid = (q0 + q1); mid /= np.linalg.norm(mid)
            if np.dot(q, tgt) < 0: q = -q
            # rotation that takes the straight-line end blend to the common middle
            def qmul(a, b):
                ax, ay, az, aw = a; bx, by, bz, bw = b
                return np.array([aw*bx + ax*bw + ay*bz - az*by, aw*by - ax*bz + ay*bw + az*bx, aw*bz + ax*by - ay*bx + az*bw, aw*bw - ax*bx - ay*by - az*bz])
            conj = lambda a: np.array([-a[0], -a[1], -a[2], a[3]])
            fix = qmul(mid, conj(tgt))
            r = qmul(fix, q); tracks[o][k] = r / np.linalg.norm(r)
    root += np.outer(np.linspace(0, 1, NS + 1) - 0.5, root[0] - root[NS])
    tracks = {o: v[:NS] for o, v in tracks.items()}; root = root[:NS]
    root -= root.mean(0)
    stride = np.mean([np.linalg.norm((hip[cuts[i + 1]] - hip[cuts[i]])[[0, 2]]) for i in range(ncyc)])
    period = np.mean(np.diff(cuts)) * ft
    legLen = np.linalg.norm(P[0, idx['LeftUpLeg']] - P[0, idx['LeftFoot']]) if False else \
        np.linalg.norm(joints[idx['LeftLeg']]['off']) + np.linalg.norm(joints[idx['LeftFoot']]['off'])
    with open(out, 'wb') as fo:
        fo.write(b'ZANM'); fo.write(struct.pack('<iiff', len(MAP), NS, stride, legLen))
        for o, jn, child in MAP:
            if child is None: dvec = np.array([0., 1., 0.])
            elif child == '#end': dvec = joints[idx[jn]]['end']
            else: dvec = joints[idx[child]]['off']
            dvec = dvec / np.linalg.norm(dvec)
            fo.write(o.encode().ljust(16, b'\0')); fo.write(struct.pack('<3f', *dvec))
            for k in range(NS): fo.write(struct.pack('<4f', *tracks[o][k]))
        for k in range(NS): fo.write(struct.pack('<3f', *root[k]))
    spd = stride / period
    print(f'{out}: {len(MAP)} bones, {ncyc} cycles {cuts}, period {period:.3f}s, stride {stride:.2f} u, leg {legLen:.2f} u, '
          f'speed {spd / legLen * 0.86:.2f} m/s at 0.86 m legs, cadence {2 / period * 60:.0f} steps/min')

if __name__ == '__main__':
    main()
