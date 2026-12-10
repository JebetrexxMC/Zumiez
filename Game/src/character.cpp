// Zumiez - ZMSH loader + procedural human animation (idle breathing / weight shift, walk, run).
//
// Animation model: every rotation is written as an "intent" in model space at the rest pose (character faces +Z, up +Y,
// +X is the character's left), e.g. "swing the thigh toward +Z". It is converted to the bone's own frame with
// q_local = restRot^-1 * q_model * restRot, then the usual FK chain is built: world = parentWorld * localRest * R.
// Gait numbers follow normal human walking: ~1.8 steps/s at 1.4 m/s, stride from the leg length so the feet do not slide,
// knee flexion ~60 deg in swing (walk) / ~100 deg (run), opposite arm swing, pelvis twist + counter-rotating chest,
// double-support pelvis drop, toe-off / heel-strike ankle.
#include "character.h"
#include <algorithm>
#include <cstdio>

namespace {
struct Rd {
    const uint8_t* p; const uint8_t* e; bool ok = true;
    template <class T> T get() { T v{}; if (p + sizeof(T) > e) { ok = false; return v; } std::memcpy(&v, p, sizeof(T)); p += sizeof(T); return v; }
    std::string str() { uint32_t n = get<uint32_t>(); if (!ok || p + n > e) { ok = false; return {}; } std::string s((const char*)p, n); p += n; return s; }
    bool bytes(void* d, size_t n) { if (p + n > e) { ok = false; return false; } std::memcpy(d, p, n); p += n; return true; }
};
}

bool ZLoad(ZModel& m, const uint8_t* data, size_t size, std::string* err)
{
    Rd r{ data, data + size };
    if (size < 8 || std::memcmp(data, "ZMSH", 4) != 0) { if (err) *err = "not a ZMSH file"; return false; }
    r.p += 4;
    const uint32_t ver = r.get<uint32_t>();
    if (ver != 2) { if (err) *err = "ZMSH version " + std::to_string(ver); return false; }
    const uint32_t nb = r.get<uint32_t>();
    if (nb > 255) { if (err) *err = "too many bones"; return false; }
    m.bones.resize(nb);
    for (auto& b : m.bones) {
        b.name = r.str(); b.parent = r.get<int32_t>(); b.length = r.get<float>();
        r.bytes(b.rest.m, 64);
    }
    const uint32_t np = r.get<uint32_t>();
    if (!r.ok || np > 64) { if (err) *err = "bad header"; return false; }
    m.parts.resize(np);
    m.vertexCount = m.triCount = 0;
    for (auto& p : m.parts) {
        p.name = r.str(); p.tex = r.str(); p.nrm = r.str();
        p.flags = r.get<uint32_t>(); p.vcount = r.get<uint32_t>(); const uint32_t ni = r.get<uint32_t>();
        if (!r.ok || p.vcount > 4000000u || ni > 12000000u) { if (err) *err = "bad part"; return false; }
        p.verts.resize((size_t)p.vcount * 32); r.bytes(p.verts.data(), p.verts.size());
        p.idx.resize(ni); r.bytes(p.idx.data(), (size_t)ni * 4);
        m.vertexCount += p.vcount; m.triCount += ni / 3;
    }
    if (!r.ok) { if (err) *err = "file truncated"; return false; }
    for (size_t i = 0; i < m.bones.size(); ++i) {
        ZBone& b = m.bones[i];
        b.invRest = inverseRigid(b.rest);
        b.restRot = toQ(b.rest);
        b.localRest = b.parent >= 0 ? m.bones[b.parent].invRest * b.rest : b.rest;
    }
    const int h = m.bone("head");
    if (h >= 0) m.height = m.bones[h].rest(1, 3) + m.bones[h].length * 1.6f;
    return true;
}

static V3 boneDir(const ZBone& b) { return norm(V3(-b.rest(0, 2), -b.rest(1, 2), -b.rest(2, 2))); }   // exporter axis conversion: bone axis = -column 2
static Q fromTo(V3 a, V3 b)
{
    a = norm(a); b = norm(b);
    V3 c = cross(a, b); float d = dot(a, b);
    if (d < -0.9999f) return qaxis(std::fabs(a.x) < .9f ? cross(a, V3(1, 0, 0)) : cross(a, V3(0, 1, 0)), PI);
    Q q{ c.x, c.y, c.z, 1.f + d };
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x / l, q.y / l, q.z / l, q.w / l };
}
static Q hinge(V3 dir, V3 toward, float a) { V3 ax = cross(norm(dir), norm(toward)); if (len(ax) < 1e-4f) ax = V3(1, 0, 0); return qaxis(ax, a); }

void Animator::Bind(const ZModel& m)
{
    pelvis = m.bone("pelvis"); spine1 = m.bone("spine_01"); spine2 = m.bone("spine_02"); spine3 = m.bone("spine_03");
    neck = m.bone("neck_01"); head = m.bone("head");
    const char* sfx[2] = { "_l", "_r" };
    for (int s = 0; s < 2; ++s) {
        auto B = [&](const char* n) { return m.bone((std::string(n) + sfx[s]).c_str()); };
        thigh[s] = B("thigh"); calf[s] = B("calf"); foot[s] = B("foot"); ball[s] = B("ball");
        clav[s] = B("clavicle"); upper[s] = B("upperarm"); lower[s] = B("lowerarm"); hand[s] = B("hand");
        for (const char* f : { "index_01", "index_02", "index_03", "middle_01", "middle_02", "middle_03", "ring_01", "ring_02", "ring_03", "pinky_01", "pinky_02", "pinky_03" })
            if (int i = B(f); i >= 0) fingers[s].push_back(i);
    }
    if (thigh[0] >= 0 && foot[0] >= 0)
        legLen = len(V3(m.bones[thigh[0]].rest(0, 3), m.bones[thigh[0]].rest(1, 3), m.bones[thigh[0]].rest(2, 3)) -
                     V3(m.bones[foot[0]].rest(0, 3), m.bones[foot[0]].rest(1, 3), m.bones[foot[0]].rest(2, 3)));
}

void Animator::Update(const ZModel& m, AnimState& s, float dt, Pose& out) const
{
    const size_t n = m.bones.size();
    std::vector<Q> qm(n);                // model-space intents (identity by default)
    s.time += dt;
    const float v = s.speed;
    const float walkW = smooth01(v / 0.35f);
    const float runW = smooth01((v - 2.0f) / 1.6f);
    // cadence (full cycles / s) and phase
    const float freq = lerpf(0.0f, 0.82f + 0.12f * v, walkW) + runW * 0.25f;
    s.phase += freq * dt; s.phase -= std::floor(s.phase);
    const float stepLen = freq > 0.05f ? v / (2.f * freq) : 0.f;
    const float A = std::asin(clampf(stepLen * 0.5f / std::max(0.5f, legLen), 0.f, 0.75f)) * walkW;   // thigh amplitude
    const float t = s.time + s.seed * 7.3f;
    const float breathe = std::sin(t * 2.f * PI * 0.23f);
    const float sway = std::sin(t * 2.f * PI * 0.07f) * (1.f - walkW);
    const float lookYaw = (std::sin(t * 0.31f) * 0.6f + std::sin(t * 0.13f + 1.7f) * 0.4f) * rad(7.f) * (1.f - walkW * 0.7f);

    V3 root(0, 0, 0);
    const float bob = lerpf(0.018f, 0.045f, runW) * walkW;
    root.y = -bob * std::cos(4.f * PI * s.phase) - legLen * (1.f - std::cos(A * 0.6f)) - 0.015f * runW;
    root.x = sway * 0.012f + std::sin(2.f * PI * s.phase) * 0.018f * walkW * (1.f - runW * 0.5f);

    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    // pelvis twist (forward hip follows the forward leg), hip drop on the swing side, lean into turns
    if (pelvis >= 0)
        qm[pelvis] = qaxis(Y, -rad(lerpf(5.f, 8.f, runW)) * std::cos(2.f * PI * s.phase) * walkW) *
                     qaxis(Z, rad(3.5f) * std::sin(2.f * PI * s.phase) * walkW + clampf(s.turn, -2.f, 2.f) * rad(4.f) * walkW + sway * rad(1.5f));
    // torso: forward lean with speed, counter twist, breathing
    const float lean = rad(lerpf(2.f, 11.f, runW)) * walkW;
    if (spine1 >= 0) qm[spine1] = qaxis(X, lean * 0.4f) * qaxis(Y, rad(lerpf(3.f, 6.f, runW)) * std::cos(2.f * PI * s.phase) * walkW);
    if (spine2 >= 0) qm[spine2] = qaxis(X, lean * 0.35f - rad(0.8f) * breathe);
    if (spine3 >= 0) qm[spine3] = qaxis(X, lean * 0.25f - rad(0.7f) * breathe) * qaxis(Y, rad(3.f) * std::cos(2.f * PI * s.phase) * walkW);
    if (neck >= 0) qm[neck] = qaxis(X, -lean * 0.45f + rad(0.4f) * breathe) * qaxis(Y, lookYaw * 0.4f);
    if (head >= 0) qm[head] = qaxis(X, -lean * 0.35f + rad(1.5f) * std::sin(4.f * PI * s.phase) * walkW * 0.5f) * qaxis(Y, lookYaw * 0.6f);

    for (int side = 0; side < 2; ++side) {
        const float sg = side == 0 ? 1.f : -1.f;                    // +X = left
        const float ph = s.phase + (side == 0 ? 0.f : 0.5f);
        const float c = std::cos(2.f * PI * ph), sn = std::sin(2.f * PI * ph);
        // legs
        const float thighA = A * c + (lerpf(rad(4.f), rad(14.f), runW) * walkW) * (sn > 0 ? sn : 0) * 0.5f + sway * sg * rad(1.2f);
        const float swing = std::pow(std::max(0.f, std::sin(2.f * PI * (ph - 0.5f))), 1.15f);   // 0..1 in the swing half
        const float load = std::max(0.f, std::sin(2.f * PI * ph * 2.f)) * (ph - std::floor(ph) < 0.25f ? 1.f : 0.f);
        const float knee = (rad(lerpf(4.f, 12.f, runW)) + rad(lerpf(58.f, 100.f, runW)) * swing + rad(12.f) * load) * walkW + rad(2.f) * (1.f - walkW);
        if (thigh[side] >= 0) qm[thigh[side]] = hinge(boneDir(m.bones[thigh[side]]), Z, thighA);
        if (calf[side] >= 0) qm[calf[side]] = hinge(boneDir(m.bones[calf[side]]), -Z, knee);
        if (foot[side] >= 0) {
            const float strike = rad(12.f) * smooth01(1.f - std::fabs(std::remainder(ph, 1.f)) * 8.f);
            const float toeoff = -rad(lerpf(18.f, 28.f, runW)) * smooth01(1.f - std::fabs(std::remainder(ph - 0.58f, 1.f)) * 7.f);
            const float flat = -(thighA - knee) * (1.f - swing * 0.6f) * walkW;
            qm[foot[side]] = qaxis(-X, -(strike + toeoff) * walkW + flat * 0.9f);
        }
        // arms: down from the A-pose, swing opposite to the leg, elbow bend
        if (upper[side] >= 0) {
            const V3 d = boneDir(m.bones[upper[side]]);
            const V3 target = norm(V3(sg * std::sin(rad(6.f + 2.f * breathe * 0.2f)), -1.f, 0.04f));
            const Q down = fromTo(d, target);
            const float armSwing = -rad(lerpf(16.f, 38.f, runW)) * c * walkW + rad(1.5f) * sway;
            qm[upper[side]] = qaxis(-X, armSwing) * down;
            if (lower[side] >= 0) {
                const V3 dl = boneDir(m.bones[lower[side]]);
                const float elbow = rad(lerpf(10.f, 14.f, walkW)) + rad(lerpf(8.f, 70.f, runW)) * walkW + std::max(0.f, -c) * rad(10.f) * walkW;
                qm[lower[side]] = hinge(dl, Z, elbow);
            }
            if (clav[side] >= 0) qm[clav[side]] = qaxis(Z, sg * rad(0.8f) * breathe);
        }
        for (int f : fingers[side]) qm[f] = hinge(boneDir(m.bones[f]), cross(boneDir(m.bones[f]), V3(0, 0, sg)), rad(5.f));
    }

    out.world.resize(n); out.skin.resize(n); out.rootOffset = root;
    for (size_t i = 0; i < n; ++i) {
        const ZBone& b = m.bones[i];
        const Q ql = qconj(b.restRot) * qm[i] * b.restRot;
        const M4 R = fromQ(ql);
        if (b.parent < 0) out.world[i] = translate(root) * b.rest * R;
        else out.world[i] = out.world[b.parent] * b.localRest * R;
        out.skin[i] = out.world[i] * b.invRest;
    }
}
