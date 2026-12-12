// Zumiez 0.12.5 - the survival backpack every character wears.
// A procedural hiking pack modelled after the reference art: an olive / blue-grey canvas body with a top lid, a green
// front panel covered in pins and a patch, orange paracord laced across it, compression straps with buckles, a front
// pocket, side pockets, padded shoulder straps with a sternum strap, a plaid bedroll under it, a flashlight wrapped in
// paracord, a red first-aid pouch, a knife, a tin mug and a carabiner at the bottom, and a teddy bear hanging on the side.
// The ice axe rides strapped on the front-side whenever it is in the inventory but not in the hands.
//
// The pack is fitted to each character's body: the bind-pose mesh (clothes included) is measured around the spine
// (back surface, chest, shoulder contour, flanks) before the vertex data is released, and the mesh is built in the
// bind-pose model space. At runtime it is rigidly skinned to spine_03 (model * pose.skin[spine_03]), so it follows the
// upper back through the walk / run / climb / swim / ragdoll animation like a bone attachment.
#pragma once
#include <vector>
#include <cmath>
#include <cstring>
#include <algorithm>
#include "zmath.h"
#include "character.h"
#include "props.h"

namespace pack {

using props::Mesh; using props::Vtx;

struct Fit {
    bool ok = false;
    float s = 1;                 // body scale (shoulder width / 0.19 m)
    float yW = 1, yS = 1.5f;     // pelvis height, shoulder line
    float zP = -0.1f;            // pack back panel at the top (behind the shoulder blades)
    float zLow = -0.08f;         // ... and at the bottom (the lower back: the pack leans on the body, no gap)
    float sx = 0.1f;             // shoulder strap x
    // per 1 cm height bins from yLo
    float yLo = 0; std::vector<float> back, front, side;
    // shoulder contour at x = sx, polar around (cy, cz): radius per 2-degree bin, theta 0 = straight back (-z), 90 = up, 180 = front
    float cy = 1.3f, cz = 0; std::vector<float> rad;
    int spine3 = -1;
    float at(const std::vector<float>& v, float y) const {
        if (v.empty()) return 0;
        const float f = clampf((y - yLo) / 0.01f, 0.f, (float)v.size() - 1.001f); const int i = (int)f;
        return lerpf(v[i], v[std::min(i + 1, (int)v.size() - 1)], f - i);
    }
    float radAt(float thDeg) const {
        const float f = clampf(thDeg / 2.f, 0.f, (float)rad.size() - 1.001f); const int i = (int)f;
        return lerpf(rad[i], rad[std::min(i + 1, (int)rad.size() - 1)], f - i);
    }
};

// measure the bind-pose body around the spine (call before the vertex data is freed)
inline Fit Measure(const ZModel& m)
{
    Fit f;
    const int pel = m.bone("pelvis"), s1 = m.bone("spine_01"), s2 = m.bone("spine_02"), s3 = m.bone("spine_03"), nk = m.bone("neck_01");
    const int cl = m.bone("clavicle_l"), cr = m.bone("clavicle_r"), ua = m.bone("upperarm_l");
    if (pel < 0 || s3 < 0 || nk < 0 || ua < 0 || cl < 0) return f;
    f.spine3 = s3;
    auto bp = [&](int b) { return V3(m.bones[b].rest(0, 3), m.bones[b].rest(1, 3), m.bones[b].rest(2, 3)); };
    f.s = clampf(std::fabs(bp(ua).x) / 0.19f, 0.78f, 1.2f);
    f.yW = bp(pel).y; f.yS = bp(cl).y;
    f.sx = 0.085f * f.s + 0.01f;
    struct P { V3 p; };
    std::vector<V3> pts;
    for (const ZPart& p : m.parts) {
        if (p.flags & (ZP_ALPHA | ZP_EYE)) continue;
        const size_t n = p.verts.size() / 32;
        for (size_t i = 0; i < n; ++i) {
            const uint8_t* v = &p.verts[i * 32];
            const uint8_t* bi = v + 24; const uint8_t* bw = v + 28;
            int best = 0; for (int k = 1; k < 4; ++k) if (bw[k] > bw[best]) best = k;
            const int b = bi[best];
            if (b != pel && b != s1 && b != s2 && b != s3 && b != nk && b != cl && b != cr) continue;
            V3 q; std::memcpy(&q, v, 12);
            pts.push_back(q);
        }
    }
    if (pts.size() < 200) return f;
    f.yLo = f.yW - 0.30f * f.s;
    const int N = (int)((f.yS + 0.25f * f.s - f.yLo) / 0.01f) + 1;
    f.back.assign(N, 1e9f); f.front.assign(N, -1e9f); f.side.assign(N, 0.f);
    for (const V3& q : pts) {
        const int i = (int)std::floor((q.y - f.yLo) / 0.01f);
        if (i < 0 || i >= N) continue;
        if (std::fabs(q.x) < 0.13f * f.s) f.back[i] = std::min(f.back[i], q.z);
        if (std::fabs(std::fabs(q.x) - f.sx) < 0.025f) f.front[i] = std::max(f.front[i], q.z);
        f.side[i] = std::max(f.side[i], std::fabs(q.x));
    }
    auto fill = [&](std::vector<float>& v, float bad) {   // fill empty bins from the neighbours, then smooth
        for (int it = 0; it < N; ++it) {
            bool any = false;
            for (int i = 0; i < N; ++i) if (v[i] == bad) {
                const float a = i > 0 ? v[i - 1] : bad, b = i + 1 < N ? v[i + 1] : bad;
                if (a != bad) { v[i] = a; any = true; } else if (b != bad) { v[i] = b; any = true; }
            }
            if (!any) break;
        }
        for (int it = 0; it < 2; ++it) { std::vector<float> o = v; for (int i = 1; i + 1 < N; ++i) v[i] = (o[i - 1] + 2 * o[i] + o[i + 1]) * 0.25f; }
    };
    fill(f.back, 1e9f); fill(f.front, -1e9f);
    {   // the side profile: widest part of the torso (no arms: those are skinned to the arm bones)
        std::vector<float> o = f.side; for (int i = 1; i + 1 < N; ++i) f.side[i] = std::max(o[i], std::max(o[i - 1], o[i + 1]));
    }
    // pack panel: just behind the most protruding part of the upper back (shoulder blades)
    float zb = 1e9f;
    for (float y = f.yW + 0.05f; y < f.yS - 0.02f; y += 0.01f) zb = std::min(zb, f.at(f.back, y));
    f.zP = zb - 0.012f;
    float zl = 1e9f;
    for (float y = f.yW + 0.03f * f.s; y < f.yW + 0.20f * f.s; y += 0.01f) zl = std::min(zl, f.at(f.back, y));
    f.zLow = clampf(zl - 0.012f, f.zP, f.zP + 0.05f);
    // shoulder contour at x = +-sx (both sides measured together)
    f.cy = f.yS - 0.17f * f.s; f.cz = (f.at(f.back, f.cy) + f.at(f.front, f.cy)) * 0.5f;
    f.rad.assign(121, 0.f);
    for (const V3& q : pts) {
        if (std::fabs(std::fabs(q.x) - f.sx) > 0.02f) continue;
        const float dy = q.y - f.cy, dz = q.z - f.cz, r = std::sqrt(dy * dy + dz * dz);
        float th = std::atan2(dy, -dz) * 180.f / PI;     // 0 back, 90 up, 180 front
        if (th < -60.f) th += 360.f;
        const int b = (int)std::lround(th / 2.f);
        if (b >= 0 && b < (int)f.rad.size()) f.rad[b] = std::max(f.rad[b], r);
    }
    for (int it = 0; it < 120; ++it) {
        for (int i = 0; i < (int)f.rad.size(); ++i) if (f.rad[i] == 0.f) {
            const float a = i > 0 ? f.rad[i - 1] : 0.f, b = i + 1 < (int)f.rad.size() ? f.rad[i + 1] : 0.f;
            f.rad[i] = std::max(a, b);
        }
    }
    {   // smooth (max-filter then blur: a strap drapes over the bumps)
        std::vector<float> o = f.rad; const int n = (int)o.size();
        for (int i = 0; i < n; ++i) { float mx = 0; for (int k = -3; k <= 3; ++k) mx = std::max(mx, o[std::clamp(i + k, 0, n - 1)]); f.rad[i] = mx; }
        for (int it = 0; it < 3; ++it) { o = f.rad; for (int i = 1; i + 1 < n; ++i) f.rad[i] = (o[i - 1] + 2 * o[i] + o[i + 1]) * 0.25f; }
    }
    f.ok = true;
    return f;
}

// ---------------------------------------------------------------- mesh helpers
inline float hash3(int x, int y, int z) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.f; }
inline float vnoise(V3 p)
{
    const int x = (int)std::floor(p.x), y = (int)std::floor(p.y), z = (int)std::floor(p.z);
    const float fx = smooth01(p.x - x), fy = smooth01(p.y - y), fz = smooth01(p.z - z);
    float r = 0;
    for (int k = 0; k < 8; ++k) {
        const int a = k & 1, b = (k >> 1) & 1, c = k >> 2;
        r += hash3(x + a, y + b, z + c) * (a ? fx : 1 - fx) * (b ? fy : 1 - fy) * (c ? fz : 1 - fz);
    }
    return r;
}
// fabric: wear / dirt mottling baked in the vertex colour (the shader adds the weave); alpha 2 + gloss = fabric
inline V3 grime(V3 c, V3 p, float amt = 1.f)
{
    const float n = vnoise(p * 18.f) * 0.6f + vnoise(p * 55.f) * 0.4f;
    return c * (1.f + (n - 0.5f) * 0.35f * amt);
}

struct Col { V3 c; float a; };
// grid of rings (rings[j][i]); closedU wraps i. Normals from the faces (smooth). col(i, j, p) -> colour
template <class F>
inline void grid(Mesh& m, const std::vector<std::vector<V3>>& R, bool closedU, F col)
{
    const int nj = (int)R.size(); if (nj < 2) return;
    const int ni = (int)R[0].size();
    const int nu = closedU ? ni + 1 : ni;
    if (m.v.size() + (size_t)nu * nj > 65000) return;
    const uint16_t base = (uint16_t)m.v.size();
    std::vector<V3> N((size_t)ni * nj, V3(0, 0, 0));
    auto P = [&](int i, int j) { return R[j][(i % ni + ni) % ni]; };
    for (int j = 0; j + 1 < nj; ++j)
        for (int i = 0; i < (closedU ? ni : ni - 1); ++i) {
            const V3 a = P(i, j), b = P(i + 1, j), c = P(i, j + 1), d = P(i + 1, j + 1);
            const V3 n1 = cross(c - a, b - a), n2 = cross(c - b, d - b);
            const int ia = j * ni + i, ib = j * ni + (i + 1) % ni, ic = (j + 1) * ni + i, id = (j + 1) * ni + (i + 1) % ni;
            N[ia] = N[ia] + n1; N[ib] = N[ib] + n1 + n2; N[ic] = N[ic] + n1 + n2; N[id] = N[id] + n2;
        }
    for (int j = 0; j < nj; ++j)
        for (int u = 0; u < nu; ++u) {
            const int i = u % ni; const V3 p = R[j][i];
            const Col c = col(u, j, p);
            V3 n = N[j * ni + i]; if (len(n) < 1e-9f) n = V3(0, 1, 0);
            props::push(m, p, n, c.c, c.a);
        }
    for (int j = 0; j + 1 < nj; ++j)
        for (int u = 0; u + 1 < nu; ++u) {
            const uint16_t a = base + j * nu + u, b = a + 1, c = a + nu, d = c + 1;
            m.i.insert(m.i.end(), { a, c, b, b, c, d });
        }
}
// tube along a path; cross-section ellipse (w along the binormal, h along the given surface normal)
inline void tube(Mesh& m, const std::vector<V3>& path, const std::vector<V3>& nrm, float w, float h, int seg, V3 c, float a, bool loop = false, float grimeAmt = 1.f)
{
    const int n = (int)path.size(); if (n < 2) return;
    std::vector<std::vector<V3>> R;
    const int cnt = loop ? n + 1 : n;
    for (int k = 0; k < cnt; ++k) {
        const int i = k % n;
        const V3 t = loop ? norm(path[(i + 1) % n] - path[(i + n - 1) % n]) : norm(path[std::min(i + 1, n - 1)] - path[std::max(i - 1, 0)]);
        V3 nn = nrm.empty() ? V3(0, 1, 0) : nrm[i]; nn = norm(nn - t * dot(nn, t));
        if (len(nn) < 1e-4f) nn = norm(cross(t, V3(1, 0, 0)));
        const V3 b = norm(cross(t, nn));
        std::vector<V3> ring;
        for (int s = 0; s < seg; ++s) {
            const float q = 2.f * PI * s / seg;
            ring.push_back(path[i] + b * (std::cos(q) * w * 0.5f) + nn * (std::sin(q) * h * 0.5f));
        }
        R.push_back(ring);
    }
    grid(m, R, true, [&](int, int, V3 p) { return Col{ a >= 2.f ? grime(c, p, grimeAmt) : c, a }; });
}
inline void sphere(Mesh& m, V3 o, V3 r, V3 c, float a, int seg = 12)
{
    std::vector<std::vector<V3>> R;
    for (int j = 0; j <= seg / 2; ++j) {
        const float ph = PI * j / (seg / 2) - PI * 0.5f;
        std::vector<V3> ring;
        for (int i = 0; i < seg; ++i) { const float q = 2.f * PI * i / seg; ring.push_back(o + V3(std::cos(ph) * std::cos(q) * r.x, std::sin(ph) * r.y, std::cos(ph) * std::sin(q) * r.z)); }
        R.push_back(ring);
    }
    grid(m, R, true, [&](int, int, V3 p) { return Col{ a >= 2.f ? grime(c, p) : c, a }; });
}
// rounded box (superellipsoid-ish) in the frame o + X*x + Y*y + Z*z, half sizes h
template <class F>
inline void rbox(Mesh& m, V3 o, V3 X, V3 Y, V3 Z, V3 h, float ex, F col, int seg = 16)
{
    std::vector<std::vector<V3>> R;
    const int nj = seg / 2;
    for (int j = 0; j <= nj; ++j) {
        const float ph = PI * j / nj - PI * 0.5f, cp = std::cos(ph), sp = std::sin(ph);
        const float yy = (sp < 0 ? -1.f : 1.f) * std::pow(std::fabs(sp), 2.f / ex);
        const float rr = std::pow(std::fabs(cp), 2.f / ex);
        std::vector<V3> ring;
        for (int i = 0; i < seg; ++i) {
            const float q = 2.f * PI * i / seg, cq = std::cos(q), sq = std::sin(q);
            const float xx = (cq < 0 ? -1.f : 1.f) * std::pow(std::fabs(cq), 2.f / ex), zz = (sq < 0 ? -1.f : 1.f) * std::pow(std::fabs(sq), 2.f / ex);
            ring.push_back(o + X * (xx * rr * h.x) + Y * (yy * h.y) + Z * (zz * rr * h.z));
        }
        R.push_back(ring);
    }
    grid(m, R, true, col);
}

// ---------------------------------------------------------------- palette (sRGB)
const V3 kOlive(0.34f, 0.36f, 0.24f), kGreen(0.41f, 0.46f, 0.29f), kBlue(0.22f, 0.25f, 0.30f), kDark(0.15f, 0.16f, 0.16f),
         kWeb(0.09f, 0.095f, 0.10f), kOrange(0.82f, 0.32f, 0.11f), kRed(0.66f, 0.10f, 0.08f), kSteel(0.60f, 0.61f, 0.63f),
         kTeddy(0.64f, 0.50f, 0.34f), kBlack(0.04f, 0.04f, 0.045f);

struct Layout {
    float yB, yT, zTop, zBot;
    float zp(float y) const { return lerpf(zBot, zTop, clampf((y - yB) / (yT - yB), 0.f, 1.f)); }
    float a(float y) const { const float t = clampf((y - yB) / (yT - yB), 0.f, 1.f); return s * (0.150f + 0.022f * std::sin(PI * std::min(1.f, t * 1.15f))); }
    float b(float y) const { const float t = clampf((y - yB) / (yT - yB), 0.f, 1.f); return s * (0.100f + 0.030f * std::sin(PI * std::pow(t, 0.8f))); }
    float zc(float y) const { return zp(y) - b(y); }
    // front surface z at x (superellipse exponent kE)
    float front(float x, float y) const { const float aa = a(y), bb = b(y); const float u = std::min(0.999f, std::fabs(x) / aa); return zc(y) - bb * std::pow(1.f - std::pow(u, kE), 1.f / kE); }
    float s = 1;
    static constexpr float kE = 3.2f;
};
inline V3 seP(float a, float b, float q, float e)   // superellipse point (x, z) for angle q
{
    const float c = std::cos(q), s = std::sin(q);
    return V3((c < 0 ? -1.f : 1.f) * std::pow(std::fabs(c), 2.f / e) * a, 0, (s < 0 ? -1.f : 1.f) * std::pow(std::fabs(s), 2.f / e) * b);
}

// strap holder for the ice axe (bind-pose model space): origin + axes for the IceAxe mesh (+Y shaft, +Z pick)
struct Frame { V3 o, x, y, z; };

inline Mesh Build(const Fit& f, Frame& axe)
{
    Mesh m;
    const float s = f.s;
    Layout L; L.s = s; L.zTop = f.zP; L.zBot = f.zLow;
    L.yB = f.yW + 0.03f * s; L.yT = f.yS + 0.07f * s;
    const int NU = 56;
    // ---- main body: olive canvas, green front panel, blue-grey lower band, dirt toward the bottom
    {
        std::vector<std::vector<V3>> R; std::vector<float> ys;
        const int NJ = 30;
        // rounded bottom (4 rings) + straight body
        for (int j = 0; j <= NJ + 4; ++j) {
            float y, sc;
            if (j < 4) { const float u = (float)j / 4.f; sc = std::sin(u * PI * 0.5f) * 0.92f + 0.08f * u; y = L.yB - 0.03f * s * std::cos(u * PI * 0.5f); }
            else { const float u = (float)(j - 4) / NJ; sc = 1.f; y = L.yB + (L.yT - L.yB) * u; }
            if (j == 0) sc = 0.02f;
            std::vector<V3> ring;
            const float aa = L.a(y) * sc, bb = L.b(y) * sc, zc = L.zp(y) - L.b(y);
            for (int i = 0; i < NU; ++i) { const V3 q = seP(aa, bb, 2.f * PI * i / NU, Layout::kE); ring.push_back(V3(q.x, y, zc + q.z)); }
            R.push_back(ring); ys.push_back(y);
        }
        grid(m, R, true, [&](int i, int j, V3 p) {
            const float t = (p.y - L.yB) / (L.yT - L.yB);
            const bool frontFace = p.z < L.zc(p.y) - L.b(p.y) * 0.55f;
            V3 c = kOlive;
            if (frontFace && std::fabs(p.x) < L.a(p.y) * 0.78f && t > 0.30f) c = kGreen;
            if (t < 0.12f) c = kBlue * 0.9f;
            if (p.z > L.zp(p.y) - 0.02f * s) c = kDark;                       // back panel against the body
            if (std::fabs(t - 0.30f) < 0.012f || (frontFace && std::fabs(std::fabs(p.x) - L.a(p.y) * 0.78f) < 0.006f && t > 0.3f)) c = c * 0.6f;   // seams
            c = c * (0.82f + 0.18f * clampf(t * 3.f, 0.f, 1.f));          // dirt / AO at the bottom
            (void)i; (void)j;
            return Col{ grime(c, p, 1.3f), 2.12f };
        });
    }
    // ---- top lid (blue-grey, a green patch on one side, overhang)
    {
        std::vector<std::vector<V3>> R;
        const float y0 = L.yT - 0.085f * s, h = 0.075f * s;
        const int NJ = 12;
        for (int j = 0; j <= NJ; ++j) {
            const float u = (float)j / NJ;
            float y, sc;
            if (u < 0.15f) { y = y0 + (u / 0.15f) * 0.012f * s; sc = 1.02f + 0.04f * (u / 0.15f); }
            else { const float v = (u - 0.15f) / 0.85f; y = L.yT + std::sin(v * PI * 0.5f) * h - 0.01f * s * (1 - v); sc = 1.06f * std::cos(v * PI * 0.5f) + (j == NJ ? 0.f : 0.0f); }
            if (j == NJ) sc = 0.01f;
            const float aa = L.a(L.yT) * sc, bb = L.b(L.yT) * sc * 1.04f, zc = L.zc(L.yT) - 0.006f * s;
            std::vector<V3> ring;
            for (int i = 0; i < NU; ++i) { const V3 q = seP(aa, bb, 2.f * PI * i / NU, 2.8f); ring.push_back(V3(q.x, y, zc + q.z)); }
            R.push_back(ring);
        }
        grid(m, R, true, [&](int, int j, V3 p) {
            V3 c = kBlue;
            if (p.x > 0.02f * s && p.z < L.zc(L.yT) && j > 3) c = kGreen * 0.92f;
            if (j <= 2) c = kBlue * 0.7f;
            return Col{ grime(c, p, 1.4f), 2.18f };
        });
        // lid straps down the front (two vertical webbing straps with buckles)
        for (int sd = -1; sd <= 1; sd += 2) {
            const float x = sd * 0.075f * s;
            std::vector<V3> path, nn;
            for (int k = 0; k <= 10; ++k) {
                const float y = L.yT + h * 0.85f - k * 0.016f * s;
                const float zl = y > L.yT ? L.zc(L.yT) - L.b(L.yT) * 1.06f * std::cos(std::asin(clampf((y - L.yT) / h, 0.f, 0.99f))) : L.front(x, y);
                path.push_back(V3(x, y, std::min(zl, L.front(x, std::min(y, L.yT))) - 0.004f * s)); nn.push_back(V3(0, 0.3f, -1));
            }
            tube(m, path, nn, 0.024f * s, 0.004f * s, 6, kWeb, 2.25f);
            const V3 bk = path.back();
            rbox(m, bk + V3(0, -0.012f * s, -0.004f * s), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), V3(0.017f * s, 0.013f * s, 0.005f * s), 4.f,
                 [&](int, int, V3) { return Col{ kBlack, 0.45f }; }, 10);
        }
    }
    // ---- front pocket (blue-grey, zipper line) and side pockets (dark olive)
    {
        const float y0 = L.yB + 0.03f * s, y1 = L.yB + 0.26f * s;
        std::vector<std::vector<V3>> R;
        for (int j = 0; j <= 10; ++j) {
            const float u = (float)j / 10, y = lerpf(y0, y1, u), sc = std::pow(std::sin(PI * u), 0.35f) * 0.98f + 0.02f;
            const float aa = 0.125f * s * sc, bb = 0.032f * s * sc, zc = L.front(0, y) + 0.008f * s;
            std::vector<V3> ring;
            for (int i = 0; i < 32; ++i) { const V3 q = seP(aa, bb, 2.f * PI * i / 32, 3.f); ring.push_back(V3(q.x, y, zc + q.z)); }
            R.push_back(ring);
        }
        grid(m, R, true, [&](int, int j, V3 p) { V3 c = kBlue * 1.05f; if (j == 8) c = kBlack; return Col{ grime(c, p, 1.5f), 2.1f }; });
        for (int sd = -1; sd <= 1; sd += 2) {
            std::vector<std::vector<V3>> S;
            for (int j = 0; j <= 10; ++j) {
                const float u = (float)j / 10, y = lerpf(L.yB + 0.01f * s, L.yB + 0.24f * s, u), sc = std::pow(std::sin(PI * std::min(1.f, u * 1.1f + 0.05f)), 0.4f) * 0.97f + 0.03f;
                const float hz = 0.075f * s * sc, hx = 0.034f * s * sc, x = sd * (L.a(y) - 0.004f * s), zc = L.zc(y) - 0.01f * s;
                std::vector<V3> ring;
                for (int i = 0; i < 24; ++i) { const V3 q = seP(hx, hz, 2.f * PI * i / 24, 2.6f); ring.push_back(V3(x + q.x, y, zc + q.z)); }
                S.push_back(ring);
            }
            grid(m, S, true, [&](int, int j, V3 p) { V3 c = kOlive * 0.75f; if (j == 9) c = kWeb; return Col{ grime(c, p, 1.6f), 2.08f }; });
        }
    }
    // ---- compression straps (dark webbing) with side-release buckles, and orange paracord loops / lacing
    auto loopAt = [&](float y, float grow, std::vector<V3>& path, std::vector<V3>& nn) {
        path.clear(); nn.clear();
        const float aa = L.a(y) + grow, bb = L.b(y) + grow, zc = L.zc(y);
        for (int i = 0; i < NU; ++i) {
            const float q = 2.f * PI * i / NU; const V3 p = seP(aa, bb, q, Layout::kE);
            path.push_back(V3(p.x, y, zc + p.z));
            const V3 p2 = seP(aa, bb, q + 0.01f, Layout::kE);
            nn.push_back(norm(cross(V3(0, 1, 0), p2 - p)) * -1.f);
        }
    };
    for (float t : { 0.40f, 0.66f, 0.86f }) {
        const float y = lerpf(L.yB, L.yT, t);
        std::vector<V3> path, nn; loopAt(y, 0.005f * s, path, nn);
        tube(m, path, nn, 0.022f * s, 0.0045f * s, 6, kWeb, 2.25f, true);
        for (int sd = -1; sd <= 1; sd += 2) {
            const float x = sd * L.a(y) * 0.86f;
            rbox(m, V3(x, y, L.front(x, y) - 0.007f * s), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), V3(0.019f * s, 0.014f * s, 0.006f * s), 4.f,
                 [&](int, int, V3) { return Col{ kBlack, 0.45f }; }, 10);
        }
    }
    for (float t : { 0.52f, 0.76f }) {   // paracord wraps around the whole body
        const float y = lerpf(L.yB, L.yT, t);
        std::vector<V3> path, nn; loopAt(y, 0.008f * s, path, nn);
        tube(m, path, nn, 0.0075f * s, 0.0075f * s, 6, kOrange, 0.25f, true);
    }
    {   // paracord lacing zig-zag over the front panel
        std::vector<V3> path, nn;
        const int nz = 5;
        for (int k = 0; k <= nz * 4; ++k) {
            const float u = (float)k / (nz * 4);
            const float y = lerpf(L.yB + 0.30f * s, L.yT - 0.10f * s, u);
            const float x = ((k / 4) % 2 == 0 ? 1.f : -1.f) * L.a(y) * 0.70f * (1.f - std::fabs(((k % 4) / 2.f) - 1.f) * 0.0f);
            const float xx = lerpf(-1.f, 1.f, std::fabs(std::fmod(u * nz, 2.f) - 1.f)) * L.a(y) * 0.70f; (void)x;
            path.push_back(V3(xx, y, L.front(xx, y) - 0.006f * s)); nn.push_back(V3(0, 0, -1));
        }
        tube(m, path, nn, 0.0065f * s, 0.0065f * s, 5, kOrange * 0.92f, 0.25f);
    }
    // ---- shoulder straps (padded, follow the shoulder contour), lower webbing to the pack, sternum strap
    {
        std::vector<V3> padEnd(2);
        for (int sd = -1; sd <= 1; sd += 2) {
            std::vector<V3> path, nn;
            const float x = sd * f.sx;
            // from the back panel up the back, over the shoulder, down the chest
            for (float th = 10.f; th <= 200.f; th += 6.f) {
                const float r = f.radAt(th) + 0.010f * s;
                const float q = th * PI / 180.f;
                V3 p(x, f.cy + std::sin(q) * r, f.cz - std::cos(q) * r);
                if (th < 60.f) p.z = std::min(p.z, lerpf(L.zp(p.y) + 0.004f, p.z, smooth01((th - 10.f) / 50.f)));
                path.push_back(p); nn.push_back(V3(0, std::sin(q), -std::cos(q)));
            }
            // then straight down the front of the chest
            float y = path.back().y;
            for (int k = 1; k <= 6; ++k) {
                y -= 0.022f * s;
                path.push_back(V3(x * (1.f + 0.04f * k), y, f.at(f.front, y) + 0.012f * s)); nn.push_back(V3(0, 0, 1));
            }
            tube(m, path, nn, 0.058f * s, 0.016f * s, 10, kDark * 1.05f, 2.15f);
            padEnd[sd > 0] = path.back();
            // lower webbing: from the end of the pad around the flank to the bottom side of the pack
            const V3 e = path.back();
            const float ys = e.y - 0.06f * s;
            const float sideX = f.at(f.side, ys) + 0.012f;
            const float zmid = (f.at(f.front, ys) + f.at(f.back, ys)) * 0.5f;
            std::vector<V3> w, wn;
            const V3 A = e, B = V3(sd * (sideX * 0.85f + f.sx * 0.15f), ys, lerpf(f.at(f.front, ys), zmid, 0.55f) + 0.012f), C = V3(sd * sideX, ys - 0.03f * s, zmid - 0.02f),
                     D = V3(sd * (L.a(L.yB + 0.06f * s) - 0.01f), L.yB + 0.05f * s, L.zp(L.yB) - 0.01f * s);
            const V3 pts[4] = { A, B, C, D };
            for (int k = 0; k < 3; ++k)
                for (int u = 0; u < 6; ++u) { const float t = u / 6.f; w.push_back(lerp(pts[k], pts[k + 1], t)); wn.push_back(V3(sd, 0, 0)); }
            w.push_back(D); wn.push_back(V3(sd, 0, 0));
            tube(m, w, wn, 0.024f * s, 0.004f * s, 6, kWeb, 2.25f);
            rbox(m, B, V3(0, 1, 0), V3(1, 0, 0), V3(0, 0, 1), V3(0.016f * s, 0.010f * s, 0.005f * s), 4.f, [&](int, int, V3) { return Col{ kBlack, 0.45f }; }, 8);
        }
        // sternum strap across the chest with a buckle
        const float ys = (padEnd[0].y + padEnd[1].y) * 0.5f + 0.07f * s;
        const float zf = f.at(f.front, ys) + 0.026f * s;
        std::vector<V3> p, n;
        for (int k = 0; k <= 8; ++k) { const float x = lerpf(-f.sx * 1.05f, f.sx * 1.05f, k / 8.f); p.push_back(V3(x, ys, zf + 0.004f * (1 - std::fabs(x) / f.sx))); n.push_back(V3(0, 0, 1)); }
        tube(m, p, n, 0.018f * s, 0.004f * s, 6, kWeb, 2.25f);
        rbox(m, V3(0, ys, zf + 0.007f), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), V3(0.018f * s, 0.011f * s, 0.005f * s), 4.f, [&](int, int, V3) { return Col{ kBlack, 0.45f }; }, 8);
        // padded back panel (two vertical pads where the pack rests on the back)
        for (int sd = -1; sd <= 1; sd += 2)
            rbox(m, V3(sd * 0.065f * s, lerpf(L.yB, L.yT, 0.5f), L.zp(lerpf(L.yB, L.yT, 0.5f)) + 0.002f), V3(1, 0, 0), norm(V3(0, L.yT - L.yB, L.zTop - L.zBot)),
                 norm(cross(V3(1, 0, 0), norm(V3(0, L.yT - L.yB, L.zTop - L.zBot)))), V3(0.045f * s, (L.yT - L.yB) * 0.38f, 0.010f), 3.f,
                 [&](int, int, V3 p) { return Col{ grime(kDark * 0.8f, p), 2.05f }; }, 14);
    }
    // ---- bedroll strapped under the pack: plaid blue / grey blanket roll with spiral ends
    {
        const float r = 0.072f * s, hl = 0.21f * s;
        const float yr = L.yB - 0.06f * s;
        const float zr = std::min(L.zp(L.yB) - 0.115f * s, f.at(f.back, yr) - r - 0.012f);
        const int NA = 28, NX = 40;
        std::vector<std::vector<V3>> R;
        for (int j = 0; j <= NX; ++j) {
            const float x = lerpf(-hl, hl, (float)j / NX);
            std::vector<V3> ring;
            for (int i = 0; i < NA; ++i) {
                const float q = 2.f * PI * i / NA;
                const float rr = r * (1.f + 0.03f * std::sin(q * 3.f + x * 20.f)) * (1.f - 0.10f * std::pow(std::fabs(x / hl), 8.f));
                ring.push_back(V3(x, yr + std::sin(q) * rr, zr + std::cos(q) * rr));
            }
            R.push_back(ring);
        }
        auto plaid = [&](float u, float v) {
            const float a = std::fabs(std::sin(u * 26.f)), b = std::fabs(std::sin(v * 4.f));
            V3 c = lerp(V3(0.42f, 0.46f, 0.52f), V3(0.20f, 0.27f, 0.38f), smooth01((a - 0.55f) * 4.f));
            c = lerp(c, c * 0.62f, smooth01((b - 0.6f) * 4.f));
            if (std::fabs(std::sin(u * 26.f + 0.8f)) > 0.97f) c = V3(0.62f, 0.64f, 0.66f);
            return c;
        };
        grid(m, R, true, [&](int i, int j, V3 p) { return Col{ grime(plaid((float)j / NX * 3.2f, 2.f * PI * i / NA), p, 0.8f), 2.05f }; });
        for (int sd = -1; sd <= 1; sd += 2) {   // spiral rolled ends
            std::vector<std::vector<V3>> E;
            const float x = sd * hl * 0.995f;
            for (int j = 0; j <= 6; ++j) {
                const float rr = r * 0.9f * (1.f - j / 6.f) + 0.001f;
                std::vector<V3> ring;
                for (int i = 0; i < NA; ++i) { const float q = 2.f * PI * i / NA; ring.push_back(V3(x + sd * 0.004f * (1.f - (float)j / 6.f) * 0, yr + std::sin(q) * rr, zr + std::cos(q) * rr)); }
                E.push_back(ring);
            }
            grid(m, E, true, [&](int i, int j, V3 p) {
                const float sp = std::fmod(j * 1.f + i * 1.f / NA + 10.f, 1.f);   // spiral bands
                V3 c = (j + (i * 2 / NA)) % 2 ? V3(0.25f, 0.31f, 0.40f) : V3(0.36f, 0.40f, 0.46f); (void)sp;
                return Col{ grime(c, p), 2.05f };
            });
            // straps around the roll, up to the pack bottom
            std::vector<V3> path, nn;
            const float xs = sd * hl * 0.62f;
            for (int i = 0; i < 24; ++i) { const float q = 2.f * PI * i / 24; path.push_back(V3(xs, yr + std::sin(q) * (r + 0.003f), zr + std::cos(q) * (r + 0.003f))); nn.push_back(V3(0, std::sin(q), std::cos(q))); }
            tube(m, path, nn, 0.022f * s, 0.004f * s, 6, kWeb, 2.25f, true);
            std::vector<V3> up = { V3(xs, yr + r, zr), V3(xs, L.yB - 0.012f * s, L.zc(L.yB) * 0.5f + zr * 0.5f), V3(xs, L.yB + 0.01f * s, L.zc(L.yB)) };
            tube(m, up, { V3(0, 0, -1), V3(0, 0, -1), V3(0, 0, -1) }, 0.02f * s, 0.004f * s, 6, kWeb, 2.25f);
        }
    }
    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    // ---- flashlight in a paracord wrap on the front-left
    {
        const float x = 0.085f * s, y0 = lerpf(L.yB, L.yT, 0.33f), y1 = lerpf(L.yB, L.yT, 0.64f);
        const float z = L.front(x, (y0 + y1) * 0.5f) - 0.024f * s;
        const float hl = (y1 - y0);
        props::lathe(m, V3(x, y0, z), { { 0.f, 0.f }, { 0.017f * s, 0.f }, { 0.017f * s, hl * 0.70f }, { 0.020f * s, hl * 0.78f }, { 0.024f * s, hl * 0.90f },
                                        { 0.024f * s, hl }, { 0.019f * s, hl * 1.002f }, { 0.f, hl * 1.004f } },
                     { kSteel * 0.55f, kSteel * 0.55f, kSteel * 0.8f, kSteel, kSteel, kSteel * 1.1f, V3(0.9f, 0.9f, 0.82f), V3(0.95f, 0.95f, 0.9f) }, 0.75f, 14);
        for (int k = 0; k < 9; ++k) {   // criss-cross cord wrap
            const float y = y0 + hl * (0.06f + k * 0.07f);
            std::vector<V3> path, nn;
            for (int i = 0; i < 14; ++i) { const float q = 2.f * PI * i / 14; path.push_back(V3(x + std::cos(q) * 0.020f * s, y + std::sin(q * 1.f) * 0.006f * s * ((k & 1) ? 1.f : -1.f), z + std::sin(q) * 0.020f * s)); nn.push_back(V3(std::cos(q), 0, std::sin(q))); }
            tube(m, path, nn, 0.006f * s, 0.006f * s, 5, kOrange * 0.85f, 0.25f, true);
        }
        // the lanyard down to the pocket
        tube(m, { V3(x, y0, z), V3(x + 0.01f, y0 - 0.06f * s, z - 0.005f), V3(x + 0.02f, y0 - 0.10f * s, L.front(x, y0 - 0.1f * s) - 0.03f * s) }, {}, 0.004f, 0.004f, 5, kBlack, 0.3f);
    }
    // ---- red first-aid pouch with a white cross
    {
        const float x = -0.035f * s, y = lerpf(L.yB, L.yT, 0.43f);
        const float z = L.front(x, y) - 0.026f * s;
        rbox(m, V3(x, y, z), X, Y, Z, V3(0.066f * s, 0.040f * s, 0.024f * s), 3.2f, [&](int, int, V3 p) { return Col{ grime(kRed, p, 0.8f), 2.25f }; }, 18);
        const float zf = z - 0.0235f * s;
        rbox(m, V3(x - 0.035f * s, y + 0.004f * s, zf), X, Y, Z, V3(0.012f * s, 0.004f * s, 0.002f * s), 6.f, [&](int, int, V3) { return Col{ V3(0.92f, 0.90f, 0.86f), 0.2f }; }, 8);
        rbox(m, V3(x - 0.035f * s, y + 0.004f * s, zf), X, Y, Z, V3(0.004f * s, 0.012f * s, 0.002f * s), 6.f, [&](int, int, V3) { return Col{ V3(0.92f, 0.90f, 0.86f), 0.2f }; }, 8);
        tube(m, { V3(x - 0.064f * s, y + 0.03f * s, z - 0.02f * s), V3(x + 0.064f * s, y + 0.03f * s, z - 0.02f * s) }, {}, 0.003f * s, 0.003f * s, 5, kBlack, 0.6f);   // zipper
    }
    // ---- pins / badges and an embroidered patch on the upper front panel
    {
        const V3 cols[8] = { V3(0.85f, 0.70f, 0.20f), V3(0.70f, 0.15f, 0.12f), V3(0.20f, 0.35f, 0.65f), V3(0.92f, 0.90f, 0.85f), V3(0.30f, 0.55f, 0.30f), V3(0.85f, 0.45f, 0.15f), V3(0.15f, 0.15f, 0.18f), V3(0.65f, 0.30f, 0.55f) };
        for (int k = 0; k < 13; ++k) {
            const float u = hash3(k, 3, 7), v = hash3(k, 11, 5);
            const float x = lerpf(-0.095f, 0.095f, u) * s, y = lerpf(L.yB, L.yT, lerpf(0.58f, 0.90f, v));
            if (std::fabs(x - 0.02f * s) < 0.05f * s && y > lerpf(L.yB, L.yT, 0.80f)) continue;   // the patch is there
            const float r = (0.008f + 0.007f * hash3(k, 1, 1)) * s;
            const float z = L.front(x, y) - 0.003f * s;
            const V3 nrm = norm(V3(x / L.a(y) * 0.6f, 0, -1));
            std::vector<std::vector<V3>> R;
            const V3 tx = norm(cross(V3(0, 1, 0), nrm)), ty = cross(nrm, tx);
            for (int j = 0; j <= 3; ++j) {
                const float rr = j == 3 ? 0.f : r * (j == 0 ? 1.f : j == 1 ? 0.97f : 0.7f), dz = j == 0 ? 0.f : j == 1 ? 0.003f : 0.0042f;
                std::vector<V3> ring;
                for (int i = 0; i < 12; ++i) { const float q = 2.f * PI * i / 12; ring.push_back(V3(x, y, z) + tx * (std::cos(q) * rr) + ty * (std::sin(q) * rr) + nrm * (dz * s)); }
                R.push_back(ring);
            }
            const V3 c = cols[k % 8], c2 = cols[(k * 3 + 1) % 8];
            grid(m, R, true, [&](int, int j, V3) { return Col{ j >= 2 ? c2 : c, 0.8f }; });
        }
        // patch: rounded, khaki with a dark border
        const float x = 0.02f * s, y = lerpf(L.yB, L.yT, 0.86f);
        rbox(m, V3(x, y, L.front(x, y) - 0.001f), X, Y, Z, V3(0.045f * s, 0.026f * s, 0.003f * s), 2.6f, [&](int, int, V3 p) {
            const float ex = std::fabs(p.x - x) / (0.045f * s), ey = std::fabs(p.y - y) / (0.026f * s);
            V3 c = (ex > 0.86f || ey > 0.80f) ? V3(0.20f, 0.22f, 0.15f) : V3(0.70f, 0.64f, 0.45f);
            if (ex < 0.7f && std::fabs(ey - 0.1f) < 0.18f) c = V3(0.55f, 0.20f, 0.12f);   // the stitched lettering band
            return Col{ c, 2.05f }; }, 16);
    }
    // ---- knife in a sheath on the right of the front panel (opposite side of the flashlight)
    {
        const float x = -0.112f * s, y0 = lerpf(L.yB, L.yT, 0.56f), y1 = lerpf(L.yB, L.yT, 0.80f);
        const float z = L.front(x, (y0 + y1) * 0.5f) - 0.012f * s;
        rbox(m, V3(x, (y0 + y1) * 0.5f - 0.02f * s, z), X, Y, Z, V3(0.013f * s, (y1 - y0) * 0.36f, 0.007f * s), 3.f, [&](int, int, V3 p) { return Col{ grime(V3(0.10f, 0.09f, 0.08f), p), 2.3f }; }, 12);
        rbox(m, V3(x, y1 - 0.02f * s, z), X, Y, Z, V3(0.009f * s, 0.032f * s, 0.008f * s), 3.f, [&](int, int, V3) { return Col{ V3(0.15f, 0.30f, 0.55f), 0.55f }; }, 12);
    }
    // ---- tin mug clipped at the bottom front-left, orange carabiner at the bottom right
    {
        const float x = 0.10f * s, y = L.yB - 0.02f * s;
        const float z = L.front(x, L.yB + 0.02f * s) - 0.03f * s;
        const V3 o(x, y, z);
        props::lathe(m, o, { { 0.f, -0.045f * s }, { 0.036f * s, -0.045f * s }, { 0.038f * s, -0.04f * s }, { 0.040f * s, 0.035f * s }, { 0.041f * s, 0.04f * s },
                             { 0.036f * s, 0.04f * s }, { 0.035f * s, -0.035f * s }, { 0.f, -0.035f * s } },
                     { kSteel * 0.8f, kSteel * 0.8f, kSteel, kSteel * 1.05f, kSteel * 1.1f, kSteel * 0.6f, kSteel * 0.45f, kSteel * 0.4f }, 0.7f, 18);
        std::vector<V3> h;
        for (int k = 0; k <= 8; ++k) { const float q = PI * k / 8; h.push_back(o + V3(0.04f * s + std::sin(q) * 0.024f * s, std::cos(q) * 0.024f * s, 0)); }
        tube(m, h, {}, 0.006f * s, 0.006f * s, 6, kSteel * 0.9f, 0.6f);
        // carabiner
        const V3 c(-0.12f * s, L.yB - 0.01f * s, L.front(-0.12f * s, L.yB + 0.03f * s) - 0.012f * s);
        std::vector<V3> k;
        for (int i = 0; i < 16; ++i) { const float q = 2.f * PI * i / 16; k.push_back(c + V3(std::cos(q) * 0.012f * s, std::sin(q) * 0.028f * s - 0.02f * s, 0)); }
        tube(m, k, {}, 0.005f * s, 0.005f * s, 6, kOrange * 1.05f, 0.7f, true);
    }
    // ---- teddy bear hanging on the left side by a cord
    {
        const float yH = lerpf(L.yB, L.yT, 0.42f);
        const float xs = L.a(yH) + 0.045f * s;
        const V3 o(xs, yH - 0.06f * s, L.zc(yH) - 0.02f * s);
        const float k = s * 1.0f;
        auto fur = [&](V3 p) { return grime(kTeddy, p * 3.f, 1.4f); };
        // body, head, ears, muzzle, arms, legs
        sphere(m, o, V3(0.040f, 0.050f, 0.034f) * k, fur(o), 2.02f, 14);
        const V3 hd = o + V3(0.004f, 0.068f, -0.004f) * k;
        sphere(m, hd, V3(0.036f, 0.033f, 0.032f) * k, fur(hd), 2.02f, 14);
        sphere(m, hd + V3(0.022f, 0.028f, 0) * k, V3(0.012f, 0.012f, 0.007f) * k, kTeddy * 0.8f, 2.02f, 8);
        sphere(m, hd + V3(-0.022f, 0.028f, 0) * k, V3(0.012f, 0.012f, 0.007f) * k, kTeddy * 0.8f, 2.02f, 8);
        sphere(m, hd + V3(0.0f, -0.008f, -0.028f) * k, V3(0.015f, 0.012f, 0.012f) * k, kTeddy * 1.15f, 2.02f, 8);
        sphere(m, hd + V3(0.0f, -0.002f, -0.039f) * k, V3(0.005f, 0.004f, 0.003f) * k, kBlack, 0.6f, 6);
        sphere(m, hd + V3(0.013f, 0.010f, -0.029f) * k, V3(0.004f, 0.004f, 0.003f) * k, kBlack, 0.8f, 6);
        sphere(m, hd + V3(-0.013f, 0.010f, -0.029f) * k, V3(0.004f, 0.004f, 0.003f) * k, kBlack, 0.8f, 6);
        for (int sd = -1; sd <= 1; sd += 2) {
            sphere(m, o + V3(sd * 0.040f, 0.012f, -0.012f) * k, V3(0.014f, 0.032f, 0.014f) * k, fur(o + V3(sd * 0.04f, 0, 0)), 2.02f, 10);
            sphere(m, o + V3(sd * 0.022f, -0.050f, -0.018f) * k, V3(0.016f, 0.020f, 0.026f) * k, fur(o + V3(0, -0.05f, sd * 0.02f)), 2.02f, 10);
        }
        // the cord from the head to a strap loop on the pack side
        tube(m, { hd + V3(0, 0.03f, 0) * k, V3(L.a(yH + 0.08f * s) + 0.01f, yH + 0.06f * s, L.zc(yH) - 0.02f * s), V3(L.a(yH + 0.1f * s) + 0.004f, yH + 0.10f * s, L.zc(yH) - 0.02f * s) },
             {}, 0.0045f, 0.0045f, 5, kOrange * 0.9f, 0.25f);
    }
    // ---- ice axe holder: shaft down the right front edge, head up by the lid, pick pointing out to the side
    {
        const float x = -L.a(lerpf(L.yB, L.yT, 0.6f)) * 0.80f;
        const float yHead = L.yT + 0.035f * s;
        axe.y = norm(V3(-0.06f, 1, -0.05f));
        axe.z = V3(-1, 0, 0); axe.z = norm(axe.z - axe.y * dot(axe.z, axe.y));
        axe.x = norm(cross(axe.y, axe.z));
        axe.o = V3(x, yHead, L.front(x, L.yT - 0.02f * s) - 0.026f * s) - axe.y * 0.43f;
        // two small webbing loops that hold it
        for (float t : { 0.50f, 0.80f }) {
            const V3 p = axe.o + axe.y * lerpf(-0.10f, 0.40f, t);
            std::vector<V3> k;
            for (int i = 0; i < 12; ++i) { const float q = 2.f * PI * i / 12; k.push_back(p + V3(std::cos(q) * 0.020f, 0, std::sin(q) * 0.020f)); }
            tube(m, k, {}, 0.015f, 0.003f, 5, kWeb, 2.25f, true);
        }
    }
    return m;
}

}   // namespace pack
