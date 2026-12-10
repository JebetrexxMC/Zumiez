#!/usr/bin/env python3
"""Convert a DayZ Mod (Arma 2) RTM_0101 clip into a Zumiez .zanim loop for our UE-style skeleton.

RTM_0101 stores, per frame and bone, a model-space skinning matrix (bind vertex -> animated vertex),
not joint positions. The bind joint positions are recovered with a least-squares solve over many
frames: a joint J shared by bone B and its parent P must satisfy R_B J + t_B = R_P J + t_P.
Arma model space here is +X = left, +Y = up, -Z = forward; ours is +Z forward, so everything is
conjugated with S = diag(1, 1, -1).

usage: rtm2zanim.py out.zanim clip.rtm cycles [solve1.rtm ...]
"""
import sys, struct, numpy as np
sys.path.insert(0, __import__('os').path.dirname(__file__))
import rtm

PAR = {'spine':'pelvis','spine1':'spine','spine2':'spine1','spine3':'spine2','neck':'spine3','neck1':'neck','head':'neck1',
 'leftupleg':'pelvis','leftuplegroll':'leftupleg','leftleg':'leftuplegroll','leftlegroll':'leftleg','leftfoot':'leftlegroll','lefttoebase':'leftfoot',
 'rightupleg':'pelvis','rightuplegroll':'rightupleg','rightleg':'rightuplegroll','rightlegroll':'rightleg','rightfoot':'rightlegroll','righttoebase':'rightfoot'}
# our bone <- (arma bone whose rotation is used, joint the bone starts at, joint it points to)
MAP = [('pelvis','pelvis',None,None), ('spine_01','spine1','spine1','spine2'), ('spine_02','spine2','spine2','spine3'),
       ('spine_03','spine3','spine3','neck')]
for s, a in (('l','left'), ('r','right')):
    MAP += [('thigh_'+s, a+'upleg', a+'upleg', a+'leg'), ('calf_'+s, a+'leg', a+'leg', a+'foot'),
            ('foot_'+s, a+'foot', a+'foot', a+'toebase'), ('ball_'+s, a+'toebase', a+'foot', a+'toebase')]
S = np.diag([1., 1., -1.])

def solve_joints(clips):
    J = {}
    for b, p in PAR.items():
        A = np.zeros((3, 3)); y = np.zeros(3)
        for d in clips:
            n = d['names']; MB = d['M'][:, n.index(b)]; MP = d['M'][:, n.index(p)]
            for f in range(len(MB)):
                D = MB[f, :3].T - MP[f, :3].T; A += D.T @ D; y += D.T @ (MP[f, 3] - MB[f, 3])
        J[b] = np.linalg.solve(A + np.eye(3) * 1e-6, y)
    return J

def quat(R):
    w = np.sqrt(max(0., 1 + R[0,0] + R[1,1] + R[2,2])) / 2
    x = np.sqrt(max(0., 1 + R[0,0] - R[1,1] - R[2,2])) / 2
    y = np.sqrt(max(0., 1 - R[0,0] + R[1,1] - R[2,2])) / 2
    z = np.sqrt(max(0., 1 - R[0,0] - R[1,1] + R[2,2])) / 2
    x = np.copysign(x, R[2,1] - R[1,2]); y = np.copysign(y, R[0,2] - R[2,0]); z = np.copysign(z, R[1,0] - R[0,1])
    q = np.array([x, y, z, w]); return q / np.linalg.norm(q)

def roty(a): c, s = np.cos(a), np.sin(a); return np.array([[c,0,s],[0,1,0],[-s,0,c]])

def main():
    out, clip, cycles = sys.argv[1], rtm.load(sys.argv[2]), int(sys.argv[3])
    J = solve_joints([clip] + [rtm.load(f) for f in sys.argv[4:]])
    n = clip['names']; M = clip['M']; nf = len(M)
    R = lambda f, b: S @ M[f, n.index(b)][:3].T @ S
    P = lambda f, b: S @ (M[f, n.index(b)][:3].T @ J[b] + M[f, n.index(b)][3])
    # heading: remove the mean pelvis yaw so the run goes straight along +Z
    yaw = np.mean([np.arctan2(*(R(f, 'pelvis') @ [0, 0, 1])[[0, 2]]) for f in range(nf)])
    H = roty(-yaw)
    hip = np.array([(P(f,'leftupleg') + P(f,'rightupleg')) / 2 for f in range(nf)]) @ H.T
    lrel = np.array([P(f,'leftfoot') for f in range(nf)]) @ H.T - hip
    # phase 0 = left ankle furthest forward (matches the procedural arm swing)
    period = nf / cycles
    starts = [int(round(i * period)) for i in range(cycles)]
    off = int(np.argmax(lrel[:int(period) + 1, 2]))
    NS = 32
    tracks = {o: np.zeros((NS, 4)) for o, *_ in MAP}; root = np.zeros((NS, 3))
    for k in range(NS):
        acc = {o: np.zeros(4) for o, *_ in MAP}; racc = np.zeros(3)
        for c in range(cycles):
            fl = off + starts[c] + k / NS * period; f0 = int(np.floor(fl)) % nf; f1 = (f0 + 1) % nf; t = fl - np.floor(fl)
            for o, a, *_ in MAP:
                q0 = quat(H @ R(f0, a)); q1 = quat(H @ R(f1, a))
                if np.dot(q0, q1) < 0: q1 = -q1
                q = q0 * (1 - t) + q1 * t
                if np.dot(q, acc[o]) < 0: q = -q
                acc[o] += q
            racc += hip[f0] * (1 - t) + hip[f1] * t
        for o in acc: tracks[o][k] = acc[o] / np.linalg.norm(acc[o])
        root[k] = racc / cycles
    root -= root.mean(0)
    legLen = np.linalg.norm(J['leftupleg'] - J['leftfoot'])
    stride = abs(clip['disp'][2]) / cycles
    hipStand = np.mean(hip[:, 1])
    with open(out, 'wb') as fo:
        fo.write(b'ZANM'); fo.write(struct.pack('<iiff', len(MAP), NS, stride, legLen))
        for o, a, j0, j1 in MAP:
            d = S @ (J[j1] - J[j0]) if j0 else np.array([0., 1., 0.])
            d = d / np.linalg.norm(d)
            fo.write(o.encode().ljust(16, b'\0')); fo.write(struct.pack('<3f', *d))
            for k in range(NS): fo.write(struct.pack('<4f', *tracks[o][k]))
        for k in range(NS): fo.write(struct.pack('<3f', *root[k]))
    print(f'{out}: {len(MAP)} bones, {NS} samples, stride {stride:.2f} m, arma leg {legLen:.3f} m, phase offset frame {off}, yaw {np.degrees(yaw):.1f}')

if __name__ == '__main__':
    main()
