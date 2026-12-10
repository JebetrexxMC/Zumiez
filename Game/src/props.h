// Zumiez - procedural item models (held in the hands, lying on the ground).
// Every item is built in its own frame: origin = where the palm grips it, +Y = the item's long axis
// (thumb direction for bottles / cans / apples, toward the head for the ice axe), +Z = away from the palm.
#pragma once
#include <vector>
#include <cmath>
#include "zmath.h"

namespace props {

struct Vtx { float p[3], n[3], c[4]; };   // c.a = shininess 0..1
struct Mesh { std::vector<Vtx> v; std::vector<uint16_t> i; };

inline void push(Mesh& m, V3 p, V3 n, V3 c, float sh)
{
    n = norm(n);
    m.v.push_back({ { p.x, p.y, p.z }, { n.x, n.y, n.z }, { c.x, c.y, c.z, sh } });
}

// lathe: profile of (radius, y) points around the axis Y through `o`, colour per profile ring
inline void lathe(Mesh& m, V3 o, const std::vector<std::pair<float, float>>& prof, const std::vector<V3>& cols, float sh, int seg = 18)
{
    const uint16_t base = (uint16_t)m.v.size();
    const int n = (int)prof.size();
    for (int k = 0; k < n; ++k) {
        // normal from the neighbouring profile points
        const int a = std::max(0, k - 1), b = std::min(n - 1, k + 1);
        const float dr = prof[b].first - prof[a].first, dy = prof[b].second - prof[a].second;
        for (int s = 0; s <= seg; ++s) {
            const float t = 2.f * PI * s / seg, cs = std::cos(t), sn = std::sin(t);
            const V3 radial(cs, 0, sn);
            V3 nn = radial * dy + V3(0, -dr, 0);
            if (len(nn) < 1e-6f) nn = V3(0, dr > 0 ? -1.f : 1.f, 0);
            push(m, o + V3(cs * prof[k].first, prof[k].second, sn * prof[k].first), nn, cols[std::min(k, (int)cols.size() - 1)], sh);
        }
    }
    for (int k = 0; k + 1 < n; ++k)
        for (int s = 0; s < seg; ++s) {
            const uint16_t a = base + k * (seg + 1) + s, b = a + 1, c = a + (seg + 1), d = c + 1;
            m.i.insert(m.i.end(), { a, c, b, b, c, d });
        }
}

// box with corners lo..hi in the frame (o, ax, ay, az)
inline void box(Mesh& m, V3 o, V3 ax, V3 ay, V3 az, V3 lo, V3 hi, V3 col, float sh)
{
    const V3 Ns[6] = { ax, -ax, ay, -ay, az, -az };
    for (int f = 0; f < 6; ++f) {
        const uint16_t base = (uint16_t)m.v.size();
        const int axis = f / 2; const bool pos = (f & 1) == 0;
        for (int k = 0; k < 4; ++k) {
            float c[3];
            const int u = (axis + 1) % 3, w = (axis + 2) % 3;
            const float L[3] = { lo.x, lo.y, lo.z }, H[3] = { hi.x, hi.y, hi.z };
            c[axis] = pos ? H[axis] : L[axis];
            const bool bu = (k == 1 || k == 2), bw = (k >= 2);
            c[u] = bu ? H[u] : L[u]; c[w] = bw ? H[w] : L[w];
            push(m, o + ax * c[0] + ay * c[1] + az * c[2], Ns[f], col, sh);
        }
        if (pos) m.i.insert(m.i.end(), { base, (uint16_t)(base + 1), (uint16_t)(base + 2), base, (uint16_t)(base + 2), (uint16_t)(base + 3) });
        else m.i.insert(m.i.end(), { base, (uint16_t)(base + 2), (uint16_t)(base + 1), base, (uint16_t)(base + 3), (uint16_t)(base + 2) });
    }
}

inline Mesh Apple()
{
    Mesh m;
    std::vector<std::pair<float, float>> prof; std::vector<V3> cols;
    const float R = 0.038f;
    for (int k = 0; k <= 14; ++k) {
        const float a = PI * k / 14.f;                    // 0 bottom .. PI top
        float r = R * std::sin(a) * (1.f + 0.08f * std::sin(a * 2.f));
        float y = -R * 0.92f * std::cos(a);
        if (k == 14 || k == 0) r = 0.f;
        if (k >= 13 || k <= 1) y *= 0.86f;                // dimples at the stem and the bottom
        prof.push_back({ r, y });
        cols.push_back(lerp(V3(0.55f, 0.04f, 0.03f), V3(0.78f, 0.12f, 0.05f), std::sin(a)) + V3(0.05f, 0.1f, 0.f) * (k > 10 ? 1.f : 0.f));
    }
    lathe(m, V3(0, 0, 0.040f), prof, cols, 0.7f);
    lathe(m, V3(0, 0.026f, 0.040f), { { 0.0035f, 0.f }, { 0.003f, 0.012f }, { 0.002f, 0.020f } }, { V3(0.25f, 0.16f, 0.07f) }, 0.1f, 6);   // stem
    return m;
}

inline Mesh Bottle()
{
    Mesh m;
    const V3 plastic(0.55f, 0.72f, 0.82f), water(0.30f, 0.52f, 0.70f), cap(0.12f, 0.35f, 0.70f), label(0.85f, 0.88f, 0.92f);
    lathe(m, V3(0, -0.02f, 0.034f),
          { { 0.f, -0.10f }, { 0.031f, -0.10f }, { 0.033f, -0.09f }, { 0.033f, -0.03f }, { 0.033f, 0.02f }, { 0.031f, 0.05f },
            { 0.018f, 0.085f }, { 0.012f, 0.095f }, { 0.012f, 0.10f }, { 0.013f, 0.10f }, { 0.013f, 0.118f }, { 0.f, 0.118f } },
          { water, water, water, label, label, plastic, plastic, plastic, cap, cap, cap, cap }, 0.8f);
    return m;
}

inline Mesh Can()
{
    Mesh m;
    const V3 tin(0.62f, 0.62f, 0.60f), lab(0.62f, 0.10f, 0.06f), band(0.88f, 0.76f, 0.30f);
    lathe(m, V3(0, 0, 0.040f),
          { { 0.f, -0.055f }, { 0.036f, -0.055f }, { 0.038f, -0.050f }, { 0.037f, -0.045f }, { 0.037f, -0.015f }, { 0.037f, 0.f },
            { 0.037f, 0.015f }, { 0.037f, 0.045f }, { 0.038f, 0.050f }, { 0.036f, 0.055f }, { 0.f, 0.055f } },
          { tin, tin, tin, lab, lab, band, lab, tin, tin, tin, tin }, 0.6f);
    return m;
}

inline Mesh Bandage()
{
    Mesh m;
    const V3 w(0.92f, 0.90f, 0.85f), e(0.80f, 0.78f, 0.72f);
    lathe(m, V3(0, 0, 0.030f), { { 0.f, -0.030f }, { 0.026f, -0.030f }, { 0.028f, -0.026f }, { 0.028f, 0.026f }, { 0.026f, 0.030f }, { 0.f, 0.030f } },
          { e, e, w, w, e, e }, 0.05f, 16);
    return m;
}

// ice axe: shaft along +Y from the grip (-0.12 below to the head at +0.46), pick toward +Z, adze toward -Z
inline Mesh IceAxe()
{
    Mesh m;
    const V3 shaft(0.10f, 0.12f, 0.18f), grip(0.05f, 0.05f, 0.06f), steel(0.58f, 0.60f, 0.64f), band(0.85f, 0.45f, 0.10f);
    lathe(m, V3(0, 0, 0), { { 0.f, -0.20f }, { 0.004f, -0.19f }, { 0.012f, -0.165f }, { 0.014f, -0.15f }, { 0.016f, -0.10f }, { 0.016f, 0.05f },
                            { 0.0145f, 0.10f }, { 0.0145f, 0.40f }, { 0.0145f, 0.42f }, { 0.f, 0.42f } },
          { steel, steel, steel, grip, grip, shaft, shaft, band, band, band }, 0.5f, 10);
    // head: pick (long, curving down toward +Z) and adze (flat, toward -Z)
    const V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    box(m, V3(0, 0.43f, 0), X, Y, Z, V3(-0.008f, -0.02f, -0.025f), V3(0.008f, 0.02f, 0.03f), steel, 0.6f);
    for (int k = 0; k < 4; ++k) {   // pick: overlapping tapered segments drooping down toward the point
        const float a0 = 0.025f + k * 0.035f, ang = 0.10f + k * 0.12f;
        const V3 fz = norm(V3(0, -std::sin(ang), std::cos(ang))), fy = norm(cross(fz, X));
        const float hh = 0.011f - k * 0.002f;
        box(m, V3(0, 0.43f - 0.004f * k * k, a0), X, fy, fz, V3(-0.005f, -hh, -0.004f), V3(0.005f, hh, 0.04f), steel, 0.6f);
    }
    box(m, V3(0, 0.43f, -0.025f), X, Y, Z, V3(-0.018f, -0.004f, -0.075f), V3(0.018f, 0.006f, 0.f), steel, 0.6f);
    return m;
}

}   // namespace props
