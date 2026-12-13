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
#include <cstring>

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

const char* MoodName(int mood)
{
    static const char* n[] = { "CALM", "CURIOUS", "TIRED", "EXHAUSTED", "COLD", "NERVOUS", "PANIC" };
    return (mood >= 0 && mood <= MOOD_PANIC) ? n[mood] : "CALM";
}

enum : int8_t { R_NONE = 0, R_THIGH, R_CALF, R_FOOT, R_UPPER, R_LOWER, R_HAND, R_FINGER };

static V3 T3(const M4& m) { return V3(m(0, 3), m(1, 3), m(2, 3)); }
static V3 Dir(const M4& m) { return norm(V3(-m(0, 2), -m(1, 2), -m(2, 2))); }   // bone axis (see boneDir)
// rotate a bone's world matrix about its own head by a model-space rotation
static void RotAbout(M4& w, Q q)
{
    const V3 h = T3(w);
    w = translate(h) * fromQ(q) * translate(-h) * w;
}
static Q qslerpId(Q q, float t)   // identity -> q
{
    if (q.w < 0) q = { -q.x, -q.y, -q.z, -q.w };
    t = clampf(t, 0.f, 1.f);
    const float a = std::acos(clampf(q.w, -1.f, 1.f));
    if (a < 1e-4f) return Q();
    const float s = std::sin(a);
    const float k0 = std::sin((1 - t) * a) / s, k1 = std::sin(t * a) / s;
    Q r{ q.x * k1, q.y * k1, q.z * k1, k0 + q.w * k1 };
    const float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    return { r.x / l, r.y / l, r.z / l, r.w / l };
}
// two-bone IK: new middle joint position for root H, lengths a (H->K) and b (K->A), target T, bend hint pole
static V3 SolveKnee(V3 H, float a, float b, V3 T, V3 pole)
{
    V3 d = T - H; float c = len(d);
    c = clampf(c, std::fabs(a - b) + 1e-3f, a + b - 1e-3f);
    const V3 dn = norm(d);
    V3 p = pole - dn * dot(pole, dn);
    if (len(p) < 1e-4f) p = std::fabs(dn.y) < 0.9f ? cross(dn, V3(0, 1, 0)) : V3(0, 0, 1);
    p = norm(p);
    const float ca = clampf((a * a + c * c - b * b) / (2 * a * c), -1.f, 1.f);
    return H + dn * (a * ca) + p * (a * std::sqrt(std::max(0.f, 1 - ca * ca)));
}
static float Rand01(uint32_t& r) { r = r * 1664525u + 1013904223u; return (float)((r >> 8) & 0xffffff) / 16777215.f; }
// critically damped spring
static void Spring(float& x, float& v, float target, float omega, float dt)
{
    const float f = 1.f + 2.f * dt * omega, oo = omega * omega, hoo = dt * oo, hhoo = dt * hoo;
    const float det = 1.f / (f + hhoo);
    const float detX = f * x + dt * v + hhoo * target, detV = v + hoo * (target - x);
    x = detX * det; v = detV * det;
}

bool ZLoadClip(ZClip& c, const uint8_t* data, size_t size)
{
    Rd r{ data, data + size };
    char mg[4]; if (!r.bytes(mg, 4) || std::memcmp(mg, "ZANM", 4) != 0) return false;
    int32_t nb = 0, ns = 0; float stride = 0, leg = 0;
    if (!r.bytes(&nb, 4) || !r.bytes(&ns, 4) || !r.bytes(&stride, 4) || !r.bytes(&leg, 4) || nb <= 0 || nb > 64 || ns <= 1 || ns > 1024) return false;
    c.tracks.assign(nb, {}); c.samples = ns; c.stride = stride; c.legLen = leg;
    for (auto& t : c.tracks) {
        char nm[16]; float d[3];
        if (!r.bytes(nm, 16) || !r.bytes(d, 12)) return false;
        t.bone.assign(nm, strnlen(nm, 16)); t.bindDir = V3(d[0], d[1], d[2]);
        t.q.resize(ns);
        for (auto& q : t.q) { float f[4]; if (!r.bytes(f, 16)) return false; q = { f[0], f[1], f[2], f[3] }; }
    }
    c.root.resize(ns);
    for (auto& p : c.root) { float f[3]; if (!r.bytes(f, 12)) return false; p = V3(f[0], f[1], f[2]); }
    return true;
}

static Q qnlerp(Q a, Q b, float t)
{
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = { -b.x, -b.y, -b.z, -b.w };
    Q r{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
    const float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    return { r.x / l, r.y / l, r.z / l, r.w / l };
}
// model-space deltas of every clip track at phase ph (0..1)
static void SampleClip(const ZClip& c, const std::vector<Q>& align, float ph, std::vector<Q>& delta, V3* root)
{
    const float u = (ph - std::floor(ph)) * c.samples;
    const int k0 = (int)u % c.samples, k1 = (k0 + 1) % c.samples; const float t = u - std::floor(u);
    delta.resize(c.tracks.size());
    for (size_t i = 0; i < c.tracks.size(); ++i) delta[i] = qnlerp(c.tracks[i].q[k0], c.tracks[i].q[k1], t) * align[i];
    if (root) *root = lerp(c.root[k0], c.root[k1], t);
}

void Animator::Bind(const ZModel& m, const ZClip* runClip)
{
    pelvis = m.bone("pelvis"); spine1 = m.bone("spine_01"); spine2 = m.bone("spine_02"); spine3 = m.bone("spine_03");
    neck = m.bone("neck_01"); head = m.bone("head");
    role.assign(m.bones.size(), R_NONE);
    const char* sfx[2] = { "_l", "_r" };
    for (int s = 0; s < 2; ++s) {
        auto B = [&](const char* n) { return m.bone((std::string(n) + sfx[s]).c_str()); };
        thigh[s] = B("thigh"); calf[s] = B("calf"); foot[s] = B("foot"); ball[s] = B("ball");
        clav[s] = B("clavicle"); upper[s] = B("upperarm"); lower[s] = B("lowerarm"); hand[s] = B("hand"); thumb[s] = B("thumb_01");
        fingers[s].clear(); fingerLevel[s].clear();
        for (const char* f : { "index", "middle", "ring", "pinky" })
            for (int k = 1; k <= 3; ++k) {
                char nm[32]; std::snprintf(nm, sizeof nm, "%s_0%d", f, k);
                if (int i = B(nm); i >= 0) { fingers[s].push_back(i); fingerLevel[s].push_back(k - 1); role[i] = R_FINGER; }
            }
        if (thigh[s] >= 0) role[thigh[s]] = R_THIGH;
        if (calf[s] >= 0) role[calf[s]] = R_CALF;
        if (foot[s] >= 0) { role[foot[s]] = R_FOOT; restAnkle[s] = T3(m.bones[foot[s]].rest); }
        if (upper[s] >= 0) role[upper[s]] = R_UPPER;
        if (lower[s] >= 0) role[lower[s]] = R_LOWER;
        if (hand[s] >= 0) role[hand[s]] = R_HAND;
    }
    if (thigh[0] >= 0 && foot[0] >= 0) legLen = len(T3(m.bones[thigh[0]].rest) - T3(m.bones[foot[0]].rest));
    // ---- clip retarget setup
    run = nullptr; clipBone.clear(); clipParent.clear(); clipAlign.clear();
    if (!runClip || runClip->tracks.empty()) return;
    for (const auto& t : runClip->tracks) {
        const int b = m.bone(t.bone.c_str());
        clipBone.push_back(b);
        // pelvis: use the rotation as is; other bones: first point our rest bone along the source bind bone
        clipAlign.push_back(b >= 0 && t.bone != "pelvis" ? fromTo(boneDir(m.bones[b]), t.bindDir) : Q());
    }
    for (size_t i = 0; i < clipBone.size(); ++i) {
        int p = -1;
        if (clipBone[i] >= 0)
            for (size_t j = 0; j < clipBone.size(); ++j) if (clipBone[j] == m.bones[clipBone[i]].parent) p = (int)j;
        clipParent.push_back(p);
    }
    run = runClip;
    clipScale = legLen / std::max(0.3f, runClip->legLen);
    // lift: the lowest the ankles ever get over the cycle must not go below the rest ankle height
    clipLift = -1e9f;
    std::vector<Q> d;
    auto track = [&](int bone) { for (size_t i = 0; i < clipBone.size(); ++i) if (clipBone[i] == bone) return (int)i; return -1; };
    const int tp = track(pelvis);
    for (int k = 0; k < runClip->samples; ++k) {
        V3 root; SampleClip(*runClip, clipAlign, (float)k / runClip->samples, d, &root);
        const Q dp = tp >= 0 ? d[tp] : Q();
        float lowest = 1e9f;
        for (int s = 0; s < 2; ++s) {
            const int ti = track(thigh[s]), tc = track(calf[s]);
            if (ti < 0 || tc < 0 || pelvis < 0) continue;
            const V3 P = T3(m.bones[pelvis].rest), H = T3(m.bones[thigh[s]].rest), K = T3(m.bones[calf[s]].rest), A = restAnkle[s];
            const V3 h = P + qrot(dp, H - P), kn = h + qrot(d[ti], K - H), an = kn + qrot(d[tc], A - K);
            lowest = std::min(lowest, an.y + root.y * clipScale);
        }
        if (lowest < 1e8f) clipLift = std::max(clipLift, restAnkle[0].y - lowest);
    }
    if (clipLift < -1e8f) clipLift = 0;
}

// Where the thumb should point for a forearm / hand along d: forward when the arm hangs, tipping up as the
// elbow bends the forearm forward (run), so it stays perpendicular to the bone and never flips backwards.
// one-handed axe swing, right hand relative to the right shoulder (normalised by arm length; x = actor left, y up,
// z forward). Extracted from CMU Graphics Lab motion capture, subject 86 trial 04 (chopping), DAZ-converted BVH:
// the first 12 samples are the wind-up, the rest the strike.
static const float kAxeSwing[19][3] = {
 {0.192f,-0.580f,0.581f},{0.216f,-0.471f,0.491f},{0.192f,-0.321f,0.474f},{0.176f,-0.125f,0.616f},
 {0.177f,0.196f,0.799f},{0.120f,0.567f,0.771f},{0.118f,0.793f,0.636f},{0.135f,0.924f,0.446f},
 {0.132f,0.996f,0.287f},{0.112f,1.040f,0.193f},{0.133f,1.057f,0.158f},{0.141f,1.052f,0.146f},
 {0.152f,1.025f,0.176f},{0.154f,0.950f,0.239f},{0.144f,0.836f,0.319f},{0.134f,0.700f,0.357f},
 {0.108f,0.593f,0.417f},{-0.023f,0.456f,0.539f},{-0.150f,0.113f,0.675f} };
static V3 AxeKey(float f)   // fractional sample, shoulder-relative metres (arm ~0.55 m, one-handed: less across the body)
{
    f = clampf(f, 0.f, 18.f);
    const int i = std::min(17, (int)f); const float t = f - (float)i;
    const float* a = kAxeSwing[i]; const float* b = kAxeSwing[i + 1];
    return V3((a[0] + (b[0] - a[0]) * t) * 0.3f, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t) * 0.55f;
}
// piolet traction cycle: u 0..0.55 the planted pick is pulled down past the chest as the body climbs, 0.55..0.80
// wind-up back overhead (mocap 3 -> 11), 0.80..1.0 strike forward into the slope (mocap 11 -> 16, planted at u = 1)
static V3 AxeSwingHand(float u)
{
    const V3 plant = AxeKey(16.f) + V3(0, 0, 0.12f), low = V3(0.02f, -0.12f, 0.34f);
    if (u < 0.55f) { const float t = smooth01(u / 0.55f); return lerp(plant, low, t); }
    if (u < 0.80f) { const float t = smooth01((u - 0.55f) / 0.25f); const V3 k = AxeKey(3.f + 8.f * t);
                     return lerp(low, k, smooth01(std::min(1.f, t * 3.f))); }
    const float t = (u - 0.80f) / 0.20f;                  // accelerating strike
    return lerp(AxeKey(11.f + 5.f * t * t), plant, smooth01((t - 0.7f) / 0.3f));
}
static V3 ThumbAim(V3 d, V3 fwd, V3 up, float cold)
{
    const float e = std::atan2(dot(d, fwd), std::max(0.05f, -dot(d, up)));   // 0 hanging, ~90 deg forearm level
    V3 t = fwd * std::cos(e) + up * std::sin(e);
    t = lerp(t, up, cold * 0.7f);
    t = t - d * dot(t, d);
    return len(t) > 1e-5f ? norm(t) : V3();
}

void Animator::Update(const ZModel& m, AnimState& s, float dt, Pose& out) const
{
    const size_t n = m.bones.size();
    std::vector<Q> qm(n);                // model-space intents (identity by default)
    s.time += dt;
    if (s.rng == 0) s.rng = 0x9e3779b9u ^ (uint32_t)(s.seed * 7919.f + 1.f);
    const float v = s.speed;
    const float walkW = smooth01(v / 0.35f);
    const float runW = smooth01((v - 2.0f) / 1.6f);
    const float idleW = 1.f - walkW;

    // ------------------------------------------------------------------ behaviour / emotion
    auto approach = [&](float& w, float target, float rate) { w += clampf(target - w, -rate * dt, rate * dt); };
    approach(s.tiredW, smooth01((0.6f - s.stamina) / 0.45f), 0.6f);
    approach(s.exhaustW, (s.exhausted && v < 0.6f) ? 1.f : 0.f, s.exhausted ? 1.4f : 0.8f);
    approach(s.coldW, s.cold, 0.25f);
    approach(s.fearW, s.fear, 0.3f);
    approach(s.climbW, clampf(s.climb, 0.f, 1.f), 2.2f);
    approach(s.axeTracW, clampf(s.axeTrac, 0.f, 1.f), 1.5f);
    if (s.climbW > 0.05f) {   // axe cycle: one swing / plant per stride (both feet), spike-plant at the end of the strike
        const float u0 = s.axeU;
        const float plantU = s.axeTracW > 0.5f ? 0.97f : 0.5f;
        if (v > 0.15f) s.axeU = std::fmod(s.axeU + dt * std::max(0.35f, v * 0.9f) / std::max(0.4f, 1.1f), 1.f);
        else {   // 0.11.0: standing on the slope: the axe stays planted (spike / pick in the snow) for balance
            const float hold = s.axeTracW > 0.5f ? 0.02f : 0.5f;
            s.axeU += clampf(std::remainder(hold - s.axeU, 1.f), -dt * 0.8f, dt * 0.8f);
            s.axeU = s.axeU - std::floor(s.axeU);
        }
        if ((u0 < plantU && s.axeU >= plantU) || (s.axeU < u0 && plantU > u0)) s.axePlants++;
    } else s.axeU = 0;
    approach(s.slopeS, clampf(s.slope, rad(-50.f), rad(70.f)), 1.6f);
    approach(s.holdW, (s.holdItem > 0 && !s.exhausted) ? 1.f : 0.f, 2.8f);    // pick-up: about 0.35 s
    const float exW = smooth01(s.exhaustW), fearW = smooth01(s.fearW);
    const float climbW = smooth01(s.climbW) * (1.f - exW);
    const float holdW = smooth01(s.holdW) * (1.f - exW) * (1.f - climbW);
    const float tracW = climbW * smooth01(s.axeTracW), caneW = climbW - tracW;   // piolet traction / piolet canne
    const float coldW = smooth01(s.coldW) * (1.f - exW) * (1.f - climbW) * (1.f - holdW * 0.7f);
    const float upS = std::max(0.f, s.slopeS);   // uphill angle
    // breathing: faster and deeper when tired / exhausted / scared
    const float breathHz = 0.23f + 0.35f * s.tiredW + 0.45f * exW + 0.22f * fearW + 0.15f * runW;
    s.breathPh += breathHz * dt; s.breathPh -= std::floor(s.breathPh);
    const float breathAmp = 1.f + 1.6f * s.tiredW + 2.4f * exW + 0.5f * fearW;
    const float breathe = std::sin(2.f * PI * s.breathPh) * breathAmp;
    // look-around: pick a target (glance right / left / up / back to front), hold it, move on
    s.lookTimer -= dt;
    if (s.lookTimer <= 0) {
        const float r = Rand01(s.rng);
        const float maxYaw = rad(lerpf(55.f, 80.f, fearW));
        if (r < 0.3f && fearW < 0.5f) { s.lookTY = 0; s.lookTP = 0; }
        else {
            const float side = Rand01(s.rng) < 0.5f ? -1.f : 1.f;
            s.lookTY = side * maxYaw * (0.35f + 0.65f * Rand01(s.rng));
            s.lookTP = rad(-10.f + 22.f * Rand01(s.rng));
        }
        s.lookTimer = lerpf(2.5f + 5.f * Rand01(s.rng), 0.8f + 1.6f * Rand01(s.rng), fearW);
    }
    // startle (only when scared)
    if (fearW > 0.4f && idleW > 0.5f && Rand01(s.rng) < dt * 0.05f * fearW) {
        s.startle = 1.f; s.lookTY = (Rand01(s.rng) < 0.5f ? -1.f : 1.f) * rad(80.f); s.lookTP = rad(-5.f); s.lookTimer = 1.5f;
    }
    s.startle = std::max(0.f, s.startle - dt * 0.9f);
    float tY = s.lookTY * lerpf(1.f, 0.25f, walkW) * (1.f - exW * 0.7f), tP = s.lookTP * (1.f - walkW * 0.7f);
    if (s.aimOn) { tY = clampf(s.aimYaw, rad(-75.f), rad(75.f)); tP = clampf(s.aimPitch, rad(-50.f), rad(60.f)); }
    const float lookOmega = s.aimOn ? 18.f : lerpf(5.f, 11.f, fearW) + s.startle * 10.f;
    Spring(s.lookYaw, s.lookVY, tY, lookOmega, dt);
    Spring(s.lookPitch, s.lookVP, tP, lookOmega, dt);
    // weight shift between the legs (idle only)
    s.weightTimer -= dt;
    if (s.weightTimer <= 0) {
        const float r = Rand01(s.rng);
        s.weightT = r < 0.15f ? 0.f : (s.weightT > 0 ? -1.f : 1.f) * (0.6f + 0.4f * Rand01(s.rng));
        s.weightTimer = 5.f + 7.f * Rand01(s.rng);
    }
    Spring(s.weight, s.weightV, s.weightT * idleW * (1.f - exW) * (1.f - coldW * 0.6f), 2.2f, dt);
    // fidgets: shoulder roll, neck stretch, look behind
    s.fidgetTimer -= dt;
    if (s.fidgetKind < 0 && s.fidgetTimer <= 0 && idleW > 0.9f && exW < 0.1f) { s.fidgetKind = (int)(Rand01(s.rng) * 3.f) % 3; s.fidgetT = 0; }
    float fid = 0;
    if (s.fidgetKind >= 0) {
        const float dur = s.fidgetKind == 2 ? 2.6f : 1.8f;
        s.fidgetT += dt / dur;
        fid = std::sin(PI * clampf(s.fidgetT, 0.f, 1.f)) * idleW;
        if (s.fidgetT >= 1.f) { s.fidgetKind = -1; s.fidgetTimer = 7.f + 9.f * Rand01(s.rng); }
    }
    // mood shown on the HUD
    if (s.startle > 0.3f) s.mood = MOOD_PANIC;
    else if (exW > 0.3f || s.exhausted) s.mood = MOOD_EXHAUSTED;
    else if (s.coldW > 0.45f) s.mood = MOOD_COLD;
    else if (fearW > 0.5f) s.mood = MOOD_NERVOUS;
    else if (s.tiredW > 0.4f) s.mood = MOOD_TIRED;
    else if ((std::fabs(s.lookYaw) > rad(35.f) || s.fidgetKind == 2) && idleW > 0.5f) s.mood = MOOD_CURIOUS;
    else s.mood = MOOD_CALM;

    // ------------------------------------------------------------------ gait
    float freq = lerpf(0.0f, 0.82f + 0.12f * v, walkW) + runW * 0.25f;
    if (run) freq = lerpf(freq, v / std::max(0.5f, run->stride * clipScale), runW);   // feet don't slide on the DayZ run
    s.phase += freq * dt; s.phase -= std::floor(s.phase);
    const float stepLen = freq > 0.05f ? v / (2.f * freq) : 0.f;
    const float A = std::asin(clampf(stepLen * 0.5f / std::max(0.5f, legLen), 0.f, 0.75f)) * walkW;   // thigh amplitude
    const float t = s.time + s.seed * 7.3f;
    const float sway = std::sin(t * 2.f * PI * 0.07f) * idleW;
    const float shiver = coldW * (std::sin(t * 2.f * PI * 8.7f) * 0.6f + std::sin(t * 2.f * PI * 13.3f) * 0.4f);

    // uneven ground: lower the pelvis so the lower foot reaches, the other leg bends
    float g0 = clampf(s.groundOfs[0], -0.8f, 0.8f), g1 = clampf(s.groundOfs[1], -0.8f, 0.8f);
    if (!s.groundFn) {   // without a ground function: the old lagged estimate (the final drop is set after the FK pass)
        const float wantDrop = clampf(-std::min(g0, g1), 0.f, 0.6f);
        s.drop += (wantDrop - s.drop) * clampf(dt * 12.f, 0.f, 1.f);
    }

    V3 root(0, 0, 0);
    const float bob = lerpf(0.018f, 0.045f, runW) * walkW;
    root.y = -bob * std::cos(4.f * PI * s.phase) - legLen * (1.f - std::cos(A * 0.6f)) - 0.015f * runW;
    root.x = sway * 0.010f + std::sin(2.f * PI * s.phase) * 0.018f * walkW * (1.f - runW * 0.5f);
    // idle: weight on one leg (contrapposto), exhausted crouch (hips back), cold hunch, startle flinch
    root.x += s.weight * 0.035f;
    root.y += -0.012f * std::fabs(s.weight) - 0.11f * exW - 0.03f * coldW - 0.04f * s.startle * idleW;
    root.z += -0.10f * exW;
    root.y -= s.drop;

    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    if (pelvis >= 0)
        qm[pelvis] = qaxis(Y, -rad(lerpf(5.f, 8.f, runW)) * std::cos(2.f * PI * s.phase) * walkW + s.lookYaw * 0.08f * idleW) *
                     qaxis(Z, rad(3.5f) * std::sin(2.f * PI * s.phase) * walkW + clampf(s.turn, -2.f, 2.f) * rad(4.f) * walkW + sway * rad(1.5f) - s.weight * rad(4.f)) *
                     qaxis(X, rad(12.f) * exW);
    // torso: forward lean with speed, breathing, look distribution, exhaustion bend, cold hunch
    // uphill: lean into the slope; climbing with the axe: bent well forward toward the face
    const float lean = rad(lerpf(2.f, 11.f, runW)) * walkW + rad(3.f) * s.tiredW * walkW + upS * 0.35f * walkW + rad(15.f) * tracW + rad(9.f) * caneW;   // 0.11.0: upright stance on the planted axe (was 30 / 12)
    const float bendEx = rad(48.f) * exW, hunch = rad(9.f) * coldW;
    if (spine1 >= 0) qm[spine1] = qaxis(X, lean * 0.4f + bendEx * 0.35f + hunch * 0.3f) * qaxis(Y, rad(lerpf(3.f, 6.f, runW)) * std::cos(2.f * PI * s.phase) * walkW + s.lookYaw * 0.06f) *
                                  qaxis(Z, s.weight * rad(2.f));
    if (spine2 >= 0) qm[spine2] = qaxis(X, lean * 0.35f - rad(0.9f) * breathe + bendEx * 0.35f + hunch * 0.35f + rad(1.2f) * shiver) *
                                  qaxis(Y, s.lookYaw * 0.10f) * qaxis(Z, s.weight * rad(2.f));
    if (spine3 >= 0) qm[spine3] = qaxis(X, lean * 0.25f - rad(0.8f) * breathe + bendEx * 0.3f + hunch * 0.35f - rad(4.f) * s.startle) *
                                  qaxis(Y, rad(3.f) * std::cos(2.f * PI * s.phase) * walkW + s.lookYaw * 0.14f + (s.fidgetKind == 2 ? rad(22.f) * fid : 0.f));
    // exhausted: the head hangs and looks down at the ground, heaving with each breath (no longer held up to look ahead)
    const float headComp = -(bendEx * 0.75f) * (1.f - 0.85f * exW) - hunch * 0.5f + rad(26.f) * exW + rad(1.6f) * exW * breathe;
    const float neckTilt = s.fidgetKind == 1 ? rad(14.f) * std::sin(2.f * PI * s.fidgetT) * fid / std::max(0.2f, fid) * fid : 0.f;
    if (neck >= 0) qm[neck] = qaxis(Y, s.lookYaw * 0.30f + (s.fidgetKind == 2 ? rad(30.f) * fid : 0.f)) *
                              qaxis(X, -lean * 0.45f + rad(0.4f) * breathe + s.lookPitch * 0.4f + headComp * 0.5f) * qaxis(Z, neckTilt * 0.5f);
    if (head >= 0) qm[head] = qaxis(Y, s.lookYaw * 0.40f + (s.fidgetKind == 2 ? rad(25.f) * fid : 0.f)) *
                              qaxis(X, -lean * 0.35f + rad(1.5f) * std::sin(4.f * PI * s.phase) * walkW * 0.5f + s.lookPitch * 0.6f + headComp * 0.5f + rad(2.f) * shiver) *
                              qaxis(Z, neckTilt * 0.5f);

    float elbowA[2] = { 0, 0 }, fingerCurl[2] = { 0, 0 };
    for (int side = 0; side < 2; ++side) {
        const float sg = side == 0 ? 1.f : -1.f;                    // +X = left
        const float ph = s.phase + (side == 0 ? 0.f : 0.5f);
        const float c = std::cos(2.f * PI * ph), sn = std::sin(2.f * PI * ph);
        // legs
        const float free = std::max(0.f, -s.weight * sg);          // this leg is the relaxed one
        float thighA = A * c + (lerpf(rad(4.f), rad(14.f), runW) * walkW) * (sn > 0 ? sn : 0) * 0.5f + sway * sg * rad(1.2f) + rad(5.f) * free + rad(34.f) * exW;
        const float swing = std::pow(std::max(0.f, std::sin(2.f * PI * (ph - 0.5f))), 1.15f);   // 0..1 in the swing half
        const float load = std::max(0.f, std::sin(2.f * PI * ph * 2.f)) * (ph - std::floor(ph) < 0.25f ? 1.f : 0.f);
        float knee = (rad(lerpf(4.f, 12.f, runW)) + rad(lerpf(58.f, 100.f, runW)) * swing + rad(12.f) * load) * walkW + rad(2.f) * idleW;
        // uphill / climbing: lift the swing leg higher (high steps), knees stay bent
        const float lift = std::min(upS, rad(40.f)) * walkW + rad(8.f) * climbW * walkW;
        thighA += lift * (0.9f * swing + 0.25f);
        knee += lift * (1.4f * swing + 0.35f);
        if (thigh[side] >= 0) qm[thigh[side]] = hinge(boneDir(m.bones[thigh[side]]), Z, thighA) * qaxis(Y, sg * rad(5.f) * free);
        if (calf[side] >= 0) qm[calf[side]] = hinge(boneDir(m.bones[calf[side]]), -Z, knee);
        if (foot[side] >= 0) {
            const float strike = rad(12.f) * smooth01(1.f - std::fabs(std::remainder(ph, 1.f)) * 8.f);
            const float toeoff = -rad(lerpf(18.f, 28.f, runW)) * smooth01(1.f - std::fabs(std::remainder(ph - 0.58f, 1.f)) * 7.f);
            const float flat = -(thighA - knee) * (1.f - swing * 0.6f) * walkW;
            qm[foot[side]] = qaxis(-X, -(strike + toeoff) * walkW + flat * 0.9f);
        }
        // upper arm: down from the A-pose, close to the body, swing opposite to the leg
        if (upper[side] >= 0) {
            const V3 d = boneDir(m.bones[upper[side]]);
            const V3 target = norm(V3(sg * std::sin(rad(7.f + 0.4f * breathe)), -1.f, 0.03f - 0.02f * exW));
            const Q down = fromTo(d, target);
            const float armSwing = -rad(lerpf(16.f, 38.f, runW)) * c * walkW + rad(1.5f) * sway;
            qm[upper[side]] = qaxis(-X, armSwing) * qaxis(Z, sg * rad(1.5f) * shiver) * down;
        }
        elbowA[side] = rad(lerpf(9.f, 14.f, walkW)) + rad(lerpf(8.f, 78.f, runW)) * walkW + std::max(0.f, -c) * rad(10.f) * walkW + rad(2.f) * std::max(0.f, breathe) * idleW;
        fingerCurl[side] = lerpf(1.f, 2.2f, runW * walkW) * (1.f - exW * 0.5f) + coldW * 0.8f;
        const bool grips = (s.holdItem == 1 && side == 1) || s.holdItem == 2 || (s.holdItem == 3 && side == 1);
        // closed fist around a shaft / can / bottle, a softer cup around a round apple
        const float gripCurl = s.holdItem == 3 ? 3.7f : s.holdPalmUp ? 2.9f : 3.4f;
        if (grips) fingerCurl[side] = lerpf(fingerCurl[side], gripCurl, std::max(holdW, s.holdItem == 3 ? smooth01(s.holdW) : 0.f));
        fingerCurl[side] = lerpf(fingerCurl[side], side == 1 ? 3.7f : lerpf(2.4f, 3.6f, smooth01(s.axeTracW)), climbW);   // fists round the axe
        if (clav[side] >= 0) {
            const float roll = s.fidgetKind == 0 ? fid : 0.f;
            qm[clav[side]] = qaxis(Z, sg * (rad(0.9f) * breathe * (1.f + exW) + rad(7.f) * coldW + rad(9.f) * s.startle + rad(6.f) * roll)) *
                             qaxis(Y, -sg * rad(6.f) * roll * std::cos(PI * s.fidgetT));
        }
    }

    // ------------------------------------------------------------------ DayZ run (legs, pelvis, spine), blended in with speed
    const float clipW = run ? runW * walkW : 0.f;
    if (clipW > 0.001f) {
        std::vector<Q> d; V3 croot;
        SampleClip(*run, clipAlign, s.phase, d, &croot);
        for (size_t i = 0; i < d.size(); ++i) {
            const int b = clipBone[i]; if (b < 0) continue;
            Q local = clipParent[i] >= 0 ? qconj(d[clipParent[i]]) * d[i] : d[i];
            // keep the look-around and turn lean on top of the clip in the torso
            if (b == spine3 || b == spine2) local = qaxis(Y, s.lookYaw * 0.1f) * local;
            // human motion capture: legs, pelvis and spine full; the arm swing gives way to held items / climbing
            const bool armB = b == clav[0] || b == clav[1] || b == upper[0] || b == upper[1];
            const float bw = (b == spine1 || b == spine2 || b == spine3) ? 0.85f : armB ? 1.f - std::max(holdW, climbW) : 1.f;
            qm[b] = qnlerp(qm[b], local, clipW * bw);
        }
        V3 rr = croot * clipScale; rr.x *= 0.6f;   // less side-to-side than the source
        rr.y += clipLift - s.drop;
        root = lerp(root, rr, clipW);
    }

    // ------------------------------------------------------------------ ragdoll: limp, flailing limbs while falling
    approach(s.ragW, clampf(s.ragdoll, 0.f, 1.f), s.ragdoll > s.ragW ? 6.f : 0.7f);
    s.ragT = s.ragW > 0.01f ? s.ragT + dt : 0.f;
    const float ragW = smooth01(s.ragW);
    if (ragW > 0.001f) {
        const float t = s.ragT, fl = clampf(s.ragFlail, 0.f, 1.f);
        auto osc = [&](float f, float ph) { return std::sin(t * f + ph + s.seed * 1.7f); };
        for (int sd = 0; sd < 2; ++sd) {
            const float sg = sd == 0 ? 1.f : -1.f, ph = sd * 2.1f;
            if (upper[sd] >= 0)   // arms thrown out from the body (near the rest T / A pose), swinging
                qm[upper[sd]] = qnlerp(qm[upper[sd]], qaxis(-X, rad(35.f) * osc(6.3f, ph) * fl + rad(20.f)) *
                                                      qaxis(Z, sg * rad(-15.f + 30.f * osc(4.1f, ph + 1.f) * fl)), ragW);
            if (thigh[sd] >= 0)   // legs apart, bent, kicking
                qm[thigh[sd]] = qnlerp(qm[thigh[sd]], qaxis(Z, -sg * rad(12.f + 8.f * osc(3.7f, ph) * fl)) *
                                       hinge(boneDir(m.bones[thigh[sd]]), Z, rad(22.f + 28.f * osc(5.2f, ph + 0.5f) * fl)), ragW);
            if (calf[sd] >= 0)
                qm[calf[sd]] = qnlerp(qm[calf[sd]], hinge(boneDir(m.bones[calf[sd]]), -Z, rad(35.f + 30.f * (0.5f + 0.5f * osc(5.9f, ph)) * fl)), ragW);
        }
        if (spine1 >= 0) qm[spine1] = qnlerp(qm[spine1], qaxis(X, rad(10.f + 12.f * osc(3.3f, 0.f) * fl)), ragW);
        if (spine2 >= 0) qm[spine2] = qnlerp(qm[spine2], qaxis(X, rad(8.f)) * qaxis(Y, rad(10.f) * osc(2.9f, 1.f) * fl), ragW);
        if (neck >= 0) qm[neck] = qnlerp(qm[neck], qaxis(X, rad(18.f) * osc(4.7f, 2.f) * fl + rad(10.f)), ragW);
        if (head >= 0) qm[head] = qnlerp(qm[head], qaxis(Z, rad(14.f) * osc(3.9f, 0.3f) * fl), ragW);
    }

    // ------------------------------------------------------------------ swimming: breaststroke when moving (the game tips
    // the whole body forward), treading water when still (sculling arms, slow cycling legs). Body-space targets.
    approach(s.swimW, clampf(s.swim, 0.f, 1.f), 3.f);
    const float swimW = smooth01(s.swimW) * (1.f - ragW);
    if (swimW > 0.001f) {
        const float mv = smooth01(s.swimSpd / 0.9f);
        s.swimPh = std::fmod(s.swimPh + dt * lerpf(0.45f, 0.75f, mv) * (s.swimSpd > 1.3f ? 1.35f : 1.f), 1.f);
        const float ph = s.swimPh;
        // stroke: 0..0.35 glide (arms ahead), 0.35..0.65 sweep out and pull, 0.65..1 hands to the chest and shoot forward
        const float sweep = smooth01((ph - 0.30f) / 0.25f) * (1.f - smooth01((ph - 0.62f) / 0.12f));
        const float pull = smooth01((ph - 0.55f) / 0.15f) * (1.f - smooth01((ph - 0.82f) / 0.15f));
        const float kick = smooth01((ph - 0.60f) / 0.18f) * (1.f - smooth01((ph - 0.88f) / 0.10f));
        const float tr = std::sin(ph * 2.f * PI);
        for (int sd = 0; sd < 2; ++sd) {
            const float sg = sd == 0 ? 1.f : -1.f;
            if (upper[sd] >= 0) {
                // breaststroke arm direction (up = ahead of the head once the body lies flat)
                V3 ahead = norm(V3(sg * 0.18f, 0.86f, 0.45f));
                V3 outD = norm(V3(sg * 0.95f, 0.30f, 0.30f));
                V3 chest = norm(V3(sg * 0.45f, -0.25f, 0.85f));
                V3 dStroke = norm(lerp(lerp(ahead, outD, sweep), chest, pull));
                // treading: arms out to the sides at chest height, sculling forward and back
                V3 dTread = norm(V3(sg * 0.75f, -0.35f, 0.45f + 0.30f * tr));
                const V3 dA = norm(lerp(dTread, dStroke, mv));
                qm[upper[sd]] = qnlerp(qm[upper[sd]], fromTo(boneDir(m.bones[upper[sd]]), dA), swimW);
            }
            elbowA[sd] = lerpf(elbowA[sd], lerpf(rad(55.f) + rad(15.f) * tr, rad(10.f) + rad(115.f) * pull + rad(25.f) * sweep, mv), swimW);
            fingerCurl[sd] = lerpf(fingerCurl[sd], 0.5f, swimW);
            if (thigh[sd] >= 0) {   // frog kick: knees drawn up and out, then the legs snap together straight
                const float draw = lerpf(0.5f + 0.5f * std::sin(ph * 2.f * PI + sd * PI), smooth01((ph - 0.45f) / 0.2f) * (1.f - kick), mv);
                qm[thigh[sd]] = qnlerp(qm[thigh[sd]], qaxis(Z, -sg * rad(lerpf(6.f, 28.f, mv) * draw)) *
                                       hinge(boneDir(m.bones[thigh[sd]]), Z, rad(lerpf(25.f, 45.f, mv) * draw + 5.f)), swimW);
            }
            if (calf[sd] >= 0) {
                const float draw = lerpf(0.5f + 0.5f * std::sin(ph * 2.f * PI + sd * PI + 0.6f), smooth01((ph - 0.42f) / 0.2f) * (1.f - kick), mv);
                qm[calf[sd]] = qnlerp(qm[calf[sd]], hinge(boneDir(m.bones[calf[sd]]), -Z, rad(lerpf(35.f, 95.f, mv) * draw + 8.f)), swimW);
            }
        }
        // head up out of the water while the body lies flat
        if (neck >= 0) qm[neck] = qnlerp(qm[neck], qaxis(X, rad(-40.f) * mv + rad(-8.f) * pull), swimW);
        if (head >= 0) qm[head] = qnlerp(qm[head], qaxis(X, rad(-22.f) * mv), swimW);
        if (spine2 >= 0) qm[spine2] = qnlerp(qm[spine2], qaxis(X, rad(-8.f) * pull * mv), swimW);
    } else s.swimPh = 0;

    // ------------------------------------------------------------------ FK pass (reference) + constrained pass
    std::vector<M4> fk(n);
    for (size_t i = 0; i < n; ++i) {
        const ZBone& b = m.bones[i];
        const M4 R = fromQ(qconj(b.restRot) * qm[i] * b.restRot);
        fk[i] = b.parent < 0 ? translate(root) * b.rest * R : fk[b.parent] * b.localRest * R;
    }
    // 0.12.9: ground under THIS frame's feet and a hip drop that keeps both legs within reach. Before, the ground was
    // read at last frame's foot positions and the hips followed with a lag, so walking or running downhill the
    // leading leg locked straight and over-stretched toward the lower ground, then snapped back, every step.
    if (s.groundFn && thigh[0] >= 0 && thigh[1] >= 0 && calf[0] >= 0 && calf[1] >= 0 && foot[0] >= 0 && foot[1] >= 0) {
        const M4 mdl = translate(s.wpos) * rotY(s.wyaw);
        const float d0 = s.drop;   // the drop already baked into root / fk
        float gsN[2], need = 0.f;
        for (int sd = 0; sd < 2; ++sd) {
            const V3 A = T3(fk[foot[sd]]), H = T3(fk[thigh[sd]]), K = T3(fk[calf[sd]]);
            const V3 wp = xform(mdl, V3(A.x, 0, A.z));
            gsN[sd] = clampf(s.groundFn(wp.x, wp.z) - s.wpos.y, -0.8f, 0.8f);
            // ankle target without the drop (see ankleT below): animated / planted foot raised or lowered by the ground
            const V3 H0 = H + V3(0, d0, 0);
            const V3 flat = lerp(restAnkle[sd], A + V3(0, d0, 0), walkW);
            const V3 T = flat + V3(0, gsN[sd], 0);
            const float L = len(K - H) + len(A - K);
            // never stretch more than the animation itself already does (a straight standing leg stays straight)
            const float R = std::max(0.975f * L, std::min(0.999f * L, len(flat - H0)));
            const float dx = len(V3(T.x - H0.x, 0, T.z - H0.z)), v = H0.y - T.y;
            if (dx < R) need = std::max(need, v - std::sqrt(R * R - dx * dx));
        }
        const float liveW = 1.f - std::max(ragW, smooth01(s.swimW));
        need = clampf(need, 0.f, 0.7f) * liveW;
        g0 = gsN[0]; g1 = gsN[1];
        s.groundOfs[0] = g0; s.groundOfs[1] = g1;
        const float wantDrop = std::max(clampf(-std::min(g0, g1), 0.f, 0.6f), need);
        float d = s.drop + (wantDrop - s.drop) * clampf(dt * 12.f, 0.f, 1.f);
        d = std::max(d, need);   // reach first: the hips drop at once if a foot would otherwise be out of reach
        const float delta = d - d0;
        root.y -= delta;
        for (size_t i = 0; i < n; ++i) fk[i](1, 3) -= delta;
        s.drop = d;
    }
    out.world.resize(n); out.skin.resize(n); out.rootOffset = root;
    std::vector<M4>& w = out.world;
    // torso frame after the spine intents
    Q torsoQ = spine3 >= 0 ? toQ(fk[spine3]) * qconj(m.bones[spine3].restRot) : Q();
    const V3 tFwd = qrot(torsoQ, Z), tLeft = qrot(torsoQ, X), tUp = qrot(torsoQ, Y);
    // ---- arm IK targets (model space) for poses that put the hands somewhere
    V3 armT[2], armP[2]; float armW[2] = { 0, 0 };
    auto addArm = [&](int sd, float wt, V3 T, V3 P) {
        if (wt <= 0.001f) return;
        if (armW[sd] <= 0.f) { armT[sd] = T; armP[sd] = P; }
        else { armT[sd] = lerp(armT[sd], T, wt); armP[sd] = lerp(armP[sd], P, wt); }
        armW[sd] = 1.f - (1.f - armW[sd]) * (1.f - wt);
    };
    {
        V3 sh[2];
        for (int sd = 0; sd < 2; ++sd) sh[sd] = upper[sd] >= 0 ? T3(fk[upper[sd]]) : V3(0, 1.4f, 0);
        const V3 chest = (sh[0] + sh[1]) * 0.5f;
        const V3 mouth = head >= 0 ? T3(fk[head]) + Z * 0.13f - Y * 0.02f : chest + Y * 0.2f;
        const float useW = s.useT >= 0.f ? smooth01(std::sin(PI * clampf(s.useT, 0.f, 1.f)) * 1.6f) * holdW : 0.f;
        for (int sd = 0; sd < 2; ++sd) {
            const float sg = sd == 0 ? 1.f : -1.f;
            if (coldW > 0.01f && upper[1 - sd] >= 0)   // arms hugging the chest
                addArm(sd, coldW, sh[1 - sd] + tFwd * (sd ? 0.13f : 0.08f) - tUp * (sd ? 0.16f : 0.09f) + tLeft * (sg * 0.05f), tFwd * 1.0f - tUp * 0.6f);
            // holding an item in front of the belly: right hand, or both hands for the can
            if (holdW > 0.01f && s.holdItem == 1 && sd == 1)
                addArm(sd, holdW, sh[1] + Z * 0.33f - Y * 0.30f + X * 0.10f, -Y * 0.8f - X * 0.6f);
            if (holdW > 0.01f && s.holdItem == 2)
                addArm(sd, holdW, chest + Z * 0.34f - Y * 0.30f + X * (sg * 0.075f), -Y * 0.8f + X * (sg * 0.6f));
            // eating / drinking: the item goes to the mouth
            if (useW > 0.01f && (s.holdItem == 2 || (s.holdItem == 1 && sd == 1)))
                addArm(sd, useW, mouth + X * (s.holdItem == 2 ? sg * 0.06f : -0.01f) + Z * 0.05f - Y * 0.10f, -Y * 0.7f + X * (sg * 0.7f));
            // steep ground (0.11.0): the ice axe is a support, not a climbing hold. The right hand on the head stabs the
            // axe into the slope ahead (a short version of the mocap swing: lift, drive in, plant), the left hand holds
            // the shaft below it, and the body steps up past the planted axe leaning on it with both hands
            // (self-belay / piolet ancre). Standing still the axe stays planted and both hands rest on it.
            if (tracW > 0.01f) {
                // u 0..0.6: the axe is planted ahead, the body steps up past it (the hands come closer and lower);
                // 0.6..0.8: pull it out and lift it a little; 0.8..1: drive the spike into the slope ahead again
                const float u = s.axeU;
                const V3 pA = Z * 0.50f - Y * 0.24f, pB = Z * 0.30f - Y * 0.40f, pL = Z * 0.32f - Y * 0.06f;
                V3 off = u < 0.6f ? lerp(pA, pB, smooth01(u / 0.6f)) : u < 0.8f ? lerp(pB, pL, smooth01((u - 0.6f) / 0.2f)) : lerp(pL, pA, smooth01((u - 0.8f) / 0.2f));
                const V3 rh = sh[1] + off + X * 0.13f;   // in front of the body, so both hands reach the shaft
                const V3 shaftDown = norm(-Y + Z * 0.75f);
                if (sd == 1) addArm(sd, tracW, rh, -Y * 0.7f - X * 0.5f);
                else addArm(sd, tracW, rh + shaftDown * 0.24f + X * 0.03f, -X * 0.6f + Z * 0.2f - Y * 0.6f);
            }
            // piolet canne (moderate): the right palm rests on the axe head, the spike planted uphill like a cane,
            // moved forward every second step; the left arm swings with the walk
            if (caneW > 0.01f && sd == 1) {
                const float fw = 0.5f - 0.5f * std::cos(2.f * PI * s.axeU);
                addArm(sd, caneW, sh[1] + Z * (0.24f + 0.10f * fw) - Y * (0.52f - 0.04f * fw) + X * 0.04f, -Y * 0.9f - X * 0.3f);
            }
            // exhausted: palms on top of the thighs just above the knees (wrist above the leg, never inside it)
            if (exW > 0.01f && calf[sd] >= 0)
                addArm(sd, exW, T3(fk[calf[sd]]) + Y * 0.15f - Z * 0.02f + X * (sg * 0.035f), X * (sg * 0.8f) - Z * 0.25f + Y * 0.1f);
        }
    }
    for (int sd = 0; sd < 2; ++sd) armW[sd] *= (1.f - ragW) * (1.f - swimW);
    // leg targets: planted at rest when idle, gait trajectory when moving; plus the ground under each foot
    V3 ankleT[2], palmN[2] = { V3(-1, 0, 0), V3(1, 0, 0) };
    for (int side = 0; side < 2; ++side) {
        if (foot[side] < 0) continue;
        const float sg = side == 0 ? 1.f : -1.f;
        const float gs = side == 0 ? g0 : g1;
        const float free = std::max(0.f, -s.weight * sg);
        V3 plant = restAnkle[side] + V3(sg * 0.01f * exW, gs + 0.02f * free, 0.05f * free + 0.02f * exW);
        V3 gait = T3(fk[foot[side]]) + V3(0, s.drop + gs, 0);
        ankleT[side] = lerp(lerp(plant, gait, walkW), T3(fk[foot[side]]), std::max(ragW, swimW));   // ragdoll: the legs go where they swing
    }
    for (size_t i = 0; i < n; ++i) {
        const ZBone& b = m.bones[i];
        const M4 R = fromQ(qconj(b.restRot) * qm[i] * b.restRot);
        w[i] = b.parent < 0 ? translate(root) * b.rest * R : w[b.parent] * b.localRest * R;
        const int side = (int)i < (int)n ? ((m.bones[i].name.size() > 2 && m.bones[i].name.compare(m.bones[i].name.size() - 2, 2, "_r") == 0) ? 1 : 0) : 0;
        const float sg = side == 0 ? 1.f : -1.f;
        switch (role[i]) {
        case R_THIGH: {
            const int cI = calf[side], fI = foot[side];
            if (cI < 0 || fI < 0) break;
            const V3 H = T3(w[i]);
            const M4 cw = w[i] * m.bones[cI].localRest * fromQ(qconj(m.bones[cI].restRot) * qm[cI] * m.bones[cI].restRot);
            const V3 K = T3(cw), Af = T3(cw * m.bones[fI].localRest);
            const float a = len(K - H), bl = len(Af - K);
            const V3 pole = (K - H) - norm(Af - H) * dot(K - H, norm(Af - H));
            // knees always bend forward: a straight leg has no pole of its own, so lean it on the facing direction
            const V3 Kn = SolveKnee(H, a, bl, ankleT[side], (len(pole) > 1e-3f ? norm(pole) : Z) + Z * 0.6f);
            RotAbout(w[i], fromTo(K - H, Kn - H));
            break;
        }
        case R_CALF: {
            const int fI = foot[side]; if (fI < 0) break;
            const V3 K = T3(w[i]), Af = T3(w[i] * m.bones[fI].localRest);
            RotAbout(w[i], fromTo(Af - K, ankleT[side] - K));
            break;
        }
        case R_FOOT: {
            // keep the animated foot orientation (flat when standing), tilted to the slope under it
            const Q restQ = m.bones[i].restRot, fkQ = toQ(fk[i]);
            Q cur = toQ(w[i]);
            const Q want = qslerpId(fkQ * qconj(restQ), walkW) * restQ;
            // follow the slope, but never more than ~24 deg (steeper ground: the ankle would twist)
            const float slopeA = std::acos(clampf(s.groundN[side].y, -1.f, 1.f));
            const float tk = slopeA > 1e-4f ? std::min(0.75f, rad(24.f) / slopeA) : 0.75f;
            const Q tilt = qslerpId(fromTo(Y, s.groundN[side]), tk);
            const Q fix = tilt * want * qconj(cur);
            RotAbout(w[i], fix);
            break;
        }
        case R_UPPER: {
            // arm IK for poses that put the hands somewhere (hands on knees, arms hugging the chest when cold)
            const int lI = lower[side], hI = hand[side];
            if (lI < 0 || hI < 0) break;
            const float ikW = armW[side]; const V3 T = armT[side], pole = armP[side];
            if (ikW > 0) {
                const V3 H = T3(w[i]);
                const M4 lw = w[i] * m.bones[lI].localRest;
                const V3 K = T3(lw), Ah = T3(lw * m.bones[hI].localRest);
                const V3 Kn = SolveKnee(H, len(K - H), len(Ah - K), T, pole);
                RotAbout(w[i], qslerpId(fromTo(K - H, Kn - H), ikW));
            }
            break;
        }
        case R_LOWER: {
            const int hI = hand[side], up = upper[side];
            if (hI < 0 || up < 0) break;
            const V3 u = Dir(w[up]);
            // natural hang: bend the elbow forward by the elbow angle
            V3 bendTo = tFwd - u * dot(tFwd, u); bendTo = len(bendTo) > 1e-4f ? norm(bendTo) : tFwd;
            V3 want = norm(u * std::cos(elbowA[side]) + bendTo * std::sin(elbowA[side]));
            const float ikW = armW[side]; const V3 T = armT[side];
            if (ikW > 0) want = norm(lerp(want, norm(T - T3(w[i])), ikW));
            RotAbout(w[i], fromTo(Dir(w[i]), want));
            // half of the twist so the palm faces the thigh (thumb forward), the hand takes the rest
            if (thumb[side] >= 0) {
                const V3 d = Dir(w[i]);
                const M4 hw = w[i] * m.bones[hI].localRest;
                V3 th = T3(hw * m.bones[thumb[side]].localRest) - T3(hw); th = th - d * dot(th, d);
                V3 wantT = ThumbAim(d, tFwd, tUp, coldW);
                if (len(th) > 1e-5f && len(wantT) > 1e-5f) {
                    th = norm(th);
                    const float ang = clampf(std::atan2(dot(cross(th, wantT), d), dot(th, wantT)), rad(-160.f), rad(160.f));
                    RotAbout(w[i], qaxis(d, ang * 0.5f));
                }
            }
            break;
        }
        case R_HAND: {
            const int lI = lower[side]; if (lI < 0) break;
            const V3 f = Dir(w[lI]);
            V3 inward = -tLeft * sg; inward = inward - f * dot(inward, f); inward = len(inward) > 1e-4f ? norm(inward) : inward;
            V3 want = norm(f * std::cos(rad(7.f)) + inward * std::sin(rad(7.f)));
            if (coldW > 0.01f) {   // wrap the hand around the other arm
                V3 back = -tFwd - f * dot(-tFwd, f); back = len(back) > 1e-4f ? norm(back) : back;
                const float fl = rad(45.f) * coldW;
                want = norm(want * std::cos(fl) + back * std::sin(fl));
            }
            if (exW > 0.01f) {   // palm flat on the thigh, fingers over the kneecap
                const V3 drape = norm(Z * 0.8f - Y * 0.55f - X * (sg * 0.12f));
                want = norm(lerp(want, drape, exW));
            }
            RotAbout(w[i], fromTo(Dir(w[i]), want));
            if (thumb[side] >= 0) {
                const V3 d = Dir(w[i]);
                V3 th = T3(w[i] * m.bones[thumb[side]].localRest) - T3(w[i]); th = th - d * dot(th, d);
                V3 wantT = ThumbAim(d, tFwd, tUp, coldW);
                if (exW > 0.01f) { V3 inT = -X * sg; inT = inT - d * dot(inT, d); if (len(inT) > 1e-4f) wantT = norm(lerp(wantT, norm(inT), exW)); }
                if (len(th) > 1e-5f && len(wantT) > 1e-5f) {
                    th = norm(th);
                    // the forearm already took half: the wrist only finishes it, never more than 70 deg
                    const float ang = clampf(std::atan2(dot(cross(th, wantT), d), dot(th, wantT)), rad(-70.f), rad(70.f));
                    RotAbout(w[i], qaxis(d, ang));
                }
                // apple: turn the palm up (about the forearm) so the apple rests on the hand, not between hand and body
                if (side == 1 && s.holdItem == 1 && s.holdPalmUp && holdW > 0.01f) {
                    const V3 th1 = T3(w[i] * m.bones[thumb[side]].localRest) - T3(w[i]);
                    V3 pn = norm(cross(d, th1)) * sg, up = Y - d * dot(Y, d);
                    pn = pn - d * dot(pn, d);
                    if (len(pn) > 1e-4f && len(up) > 1e-4f) {
                        pn = norm(pn); up = norm(up);
                        const float ang = clampf(std::atan2(dot(cross(pn, up), d), dot(pn, up)), rad(-120.f), rad(120.f));
                        RotAbout(w[i], qaxis(d, ang * holdW));
                    }
                }
                V3 th2 = T3(w[i] * m.bones[thumb[side]].localRest) - T3(w[i]);
                palmN[side] = norm(cross(d, th2)) * sg;
                V3 tt = th2 - d * dot(th2, d);
                out.gripThumb[side] = len(tt) > 1e-5f ? norm(tt) : tUp;
            }
            out.gripDir[side] = Dir(w[i]);
            out.gripN[side] = palmN[side];
            out.grip[side] = T3(w[i]) + Dir(w[i]) * 0.075f;
            break;
        }
        case R_FINGER: {
            int lvl = 0;
            for (size_t k = 0; k < fingers[side].size(); ++k) if (fingers[side][k] == (int)i) lvl = fingerLevel[side][k];
            const float ang = rad(lvl == 0 ? 11.f : lvl == 1 ? 17.f : 11.f) * fingerCurl[side];
            const V3 d = Dir(w[i]);
            V3 ax = cross(d, palmN[side]);
            if (len(ax) > 1e-4f) RotAbout(w[i], qaxis(ax, ang));
            break;
        }
        default: break;
        }
        out.skin[i] = w[i] * b.invRest;
    }
}
