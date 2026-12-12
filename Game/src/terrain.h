// Zumiez - procedural terrain (no trees, terrain only). The same height function is used for the mesh and for
// putting the characters' feet on the ground.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <cstdlib>
#include "zmath.h"

namespace terrain {

// The world is endless: square chunks are generated around the player (streaming) with coarser grids further away.
constexpr int kGrid = 129;            // vertices per chunk side at full detail
constexpr float kSpacing = 2.0f;      // metres between vertices at full detail
constexpr float kChunkSize = (kGrid - 1) * kSpacing;    // 256 m
constexpr int kStrides[5] = { 1, 2, 4, 8, 16 };       // detail levels

inline float hash2(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.f;
}
inline float vnoise(float x, float y)
{
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10); fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float a = hash2(ix, iy), b = hash2(ix + 1, iy), c = hash2(ix, iy + 1), d = hash2(ix + 1, iy + 1);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy) * 2.f - 1.f;
}
inline float fbm(float x, float y, int oct)
{
    float s = 0, a = 0.5f;
    for (int i = 0; i < oct; ++i) { s += a * vnoise(x, y); float nx = x * 1.6f - y * 1.2f, ny = x * 1.2f + y * 1.6f; x = nx; y = ny; a *= 0.5f; }
    return s;
}
inline float ridged(float x, float y, int oct)
{
    float s = 0, a = 0.5f, w = 1;
    for (int i = 0; i < oct; ++i) {
        float n = 1.f - std::fabs(vnoise(x, y)); n *= n; n *= w; w = clampf(n * 1.6f, 0, 1);
        s += a * n; float nx = x * 1.7f - y * 1.1f, ny = x * 1.1f + y * 1.7f; x = nx + 3.1f; y = ny - 1.7f; a *= 0.5f;
    }
    return s;
}
// ---------------------------------------------------------------------------------------------------------------
// The world map: a real elevation model of the Chukotka coast (Russia, across the Bering Strait from Alaska), exported
// with terrain2stl and converted by Tools/map/make_map.py into a 20 m grid (sea floor and beaches baked in, sea level
// = 0 m). The export is a square selection, so past its edges the land is continued procedurally: the edge heights
// carry on outward, fall gently toward the sea and break up into a noisy coastline, then the open Bering / Chukchi
// sea goes on to the horizon.
constexpr float kSeaLevel = 0.f;
// 0.12.0: a small world. The whole map (coastline, mountains, valleys, rivers, the big island) is scaled down
// uniformly, so every shape stays natural: the mainland is about 1.5 x 1.4 km instead of about 20 x 18 km.
// Heights shrink less than the ground plan (land x0.16, sea floor x0.4), so the hills keep some relief and the sea
// stays deep enough to swim and dive. Everything inside the map functions below works in "source" metres
// (the old big map); heightAt() converts.
constexpr float kMapK = 1.f / 13.f;   // world metres per source metre
constexpr float kLandV = 0.16f, kSeaV = 0.40f;
constexpr float kCoastX = 0.975f, kCoastZ = 0.76f;   // the coast drawn a little tighter (north-south most) around the same relief
inline float vScale(float h) { return h > 0.f ? h * kLandV : h * kSeaV; }
struct RiverSeg { float ax, az, bx, bz, hw; };   // world metres
struct MapData {
    int w = 0, h = 0; float cell = 20.f, x0 = 0, z0 = 0;
    struct Mouth { float x, z, dx, dz, hw; };
    std::vector<Mouth> mouths;   // 0.11.0: river mouths on the old coast; their channel runs on to the new coast
    std::vector<RiverSeg> rsegs;                          // 0.12.0: all river channels in world metres
    std::vector<std::vector<int>> rgrid; int rgW = 0, rgH = 0; float rgX = 0, rgZ = 0;   // 16 m cells -> segments
    std::vector<float> m, blur, ocean;   // ocean: 0.11.0 blurred open-sea mask of the export   // heights (m); blur = smoothed copy used for the continuation past the edges
};
inline MapData& map() { static MapData d; return d; }
inline bool loadMap(const uint8_t* p, size_t n)
{
    MapData& d = map();
    if (n < 24 || (std::memcmp(p, "ZHM1", 4) && std::memcmp(p, "ZHM2", 4))) return false;
    float sc = 0.01f; size_t hdr = 24;   // ZHM1: centimetres; ZHM2: + float metres per step (taller peaks)
    if (!std::memcmp(p, "ZHM2", 4)) { if (n < 28) return false; std::memcpy(&sc, p + 24, 4); hdr = 28; }
    int32_t w, h; float c, x0, z0;
    std::memcpy(&w, p + 4, 4); std::memcpy(&h, p + 8, 4); std::memcpy(&c, p + 12, 4); std::memcpy(&x0, p + 16, 4); std::memcpy(&z0, p + 20, 4);
    if (w < 4 || h < 4 || n < hdr + (size_t)w * h * 2) return false;
    d.w = w; d.h = h; d.cell = c; d.x0 = x0; d.z0 = z0;
    d.m.resize((size_t)w * h);
    for (size_t k = 0; k < d.m.size(); ++k) { int16_t v; std::memcpy(&v, p + hdr + k * 2, 2); d.m[k] = v * sc; }
    // 0.11.0: lower mountains (heights above 140 m compressed to 78 %: the main peak ~420 m instead of ~490 m)
    for (float& v : d.m) if (v > 140.f) v = 140.f + (v - 140.f) * 0.78f;
    // 0.11.0: only the mainland (plus the big offshore island, which is procedural): small islets in the map are
    // sunk to shallow sea. Land = above -3.2 m so river beds (carved to -2.8 m) keep the mainland connected.
    {
        std::vector<int> comp((size_t)w * h, -1); std::vector<int> size; std::vector<int> stack;
        for (int s0 = 0; s0 < w * h; ++s0) {
            if (comp[s0] >= 0 || d.m[s0] <= -3.2f) continue;
            const int id = (int)size.size(); size.push_back(0);
            stack.push_back(s0); comp[s0] = id;
            while (!stack.empty()) {
                const int q = stack.back(); stack.pop_back(); size[id]++;
                const int qi = q % w, qj = q / w;
                const int nb[4][2] = { { qi - 1, qj }, { qi + 1, qj }, { qi, qj - 1 }, { qi, qj + 1 } };
                for (auto& b : nb) {
                    if (b[0] < 0 || b[1] < 0 || b[0] >= w || b[1] >= h) continue;
                    const int r = b[1] * w + b[0];
                    if (comp[r] < 0 && d.m[r] > -3.2f) { comp[r] = id; stack.push_back(r); }
                }
            }
        }
        int main = 0; for (int i = 1; i < (int)size.size(); ++i) if (size[i] > size[main]) main = i;
        for (size_t k = 0; k < d.m.size(); ++k) if (comp[k] >= 0 && comp[k] != main) d.m[k] = std::min(d.m[k], -4.5f);
    }
    // 0.11.0: open-ocean mask (sea connected to the export's border, deeper than the river beds), blurred so the
    // procedural land that replaces it blends in; the organic coastline is then carved in heightAt
    d.ocean.assign(d.m.size(), 0.f);
    {
        std::vector<int> st;
        auto push = [&](int i, int j) { const size_t k = (size_t)j * w + i; if (d.ocean[k] == 0.f && d.m[k] < -3.2f) { d.ocean[k] = 1.f; st.push_back((int)k); } };
        for (int i = 0; i < w; ++i) { push(i, 0); push(i, h - 1); }
        for (int j = 0; j < h; ++j) { push(0, j); push(w - 1, j); }
        while (!st.empty()) {
            const int q = st.back(); st.pop_back(); const int qi = q % w, qj = q / w;
            if (qi > 0) push(qi - 1, qj); if (qi < w - 1) push(qi + 1, qj); if (qj > 0) push(qi, qj - 1); if (qj < h - 1) push(qi, qj + 1);
        }
    }
    // separable box blurs (twice): heights radius 8 cells (edge continuation), ocean mask radius 14
    std::vector<float> t(d.m.size()); d.blur = d.m;
    auto boxBlur = [&](std::vector<float>& g, int R) {
        for (int pass = 0; pass < 2; ++pass) {
            for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
                float s = 0; for (int k = -R; k <= R; ++k) s += g[(size_t)j * w + std::clamp(i + k, 0, w - 1)];
                t[(size_t)j * w + i] = s / (2 * R + 1);
            }
            for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
                float s = 0; for (int k = -R; k <= R; ++k) s += t[(size_t)std::clamp(j + k, 0, h - 1) * w + i];
                g[(size_t)j * w + i] = s / (2 * R + 1);
            }
        }
    };
    boxBlur(d.blur, 8); boxBlur(d.ocean, 14);
    return true;
}
// Catmull-Rom bicubic sample of a grid (clamped at the borders)
inline float sampleGrid(const std::vector<float>& g, float gx, float gz)
{
    const MapData& d = map();
    const int ix = (int)std::floor(gx), iz = (int)std::floor(gz);
    const float fx = gx - ix, fz = gz - iz;
    auto at = [&](int i, int j) { return g[(size_t)std::clamp(j, 0, d.h - 1) * d.w + std::clamp(i, 0, d.w - 1)]; };
    auto cr = [](float a, float b, float c, float e, float t) {
        return b + 0.5f * t * (c - a + t * (2.f * a - 5.f * b + 4.f * c - e + t * (3.f * (b - c) + e - a)));
    };
    float r[4];
    for (int k = 0; k < 4; ++k) r[k] = cr(at(ix - 1, iz - 1 + k), at(ix, iz - 1 + k), at(ix + 1, iz - 1 + k), at(ix + 2, iz - 1 + k), fx);
    return cr(r[0], r[1], r[2], r[3], fz);
}
// procedural hills / mountains used past the map edges
inline float wildHeight(float x, float z)
{
    const float hills = fbm(x * 0.0035f, z * 0.0035f, 5) * 45.f;
    const float mtn = ridged(x * 0.0024f + 5.f, z * 0.0024f + 9.f, 5) * 110.f * smooth01((fbm(x * 0.0007f + 3.7f, z * 0.0007f - 8.2f, 3) + 0.05f) / 0.3f);
    return hills + mtn;
}
// Islands out in the sea past the map edges: one bigger island
// (about 6 x 4.5 km, hills up to ~150 m) well off the south coast, with open water between it and the mainland.
inline float islandHeight(float x, float z, float out, float edgeLand)
{
    const MapData& d = map();
    float best = -1e9f;
    // 0.11.0: the small scattered islands are gone: only the mainland and the big island
    (void)out; (void)edgeLand;
    {   // the big island
        const float bx = d.x0 + (d.w - 1) * d.cell * 0.58f, bz = d.z0 + (d.h - 1) * d.cell + 8600.f;
        const float wx = fbm(x * 0.0006f + 2.2f, z * 0.0006f + 9.4f, 3) * 1300.f, wz = fbm(x * 0.0006f - 5.1f, z * 0.0006f + 1.7f, 3) * 1300.f;
        const float dx = (x + wx - bx) / 2900.f, dz = (z + wz - bz) / 2100.f;
        const float r = std::sqrt(dx * dx + dz * dz);
        const float th = std::atan2(dz, dx);
        const float lobes = 0.45f * fbm(std::cos(th) * 1.5f + 6.f, std::sin(th) * 1.5f - 4.f, 3) + 0.18f * fbm(std::cos(th) * 4.f - 2.f, std::sin(th) * 4.f + 3.f, 3);
        const float core = (1.f + lobes - r) * 2000.f + fbm(x * 0.0025f + 4.f, z * 0.0025f, 3) * 300.f;   // 0.11.0: lobed, irregular outline   // metres inside the coast
        if (core > -600.f) best = std::max(best, core * 0.04f + (wildHeight(x, z) * 0.75f + 25.f) * smooth01(core / 600.f));
    }
    return best;
}
inline float mainlandCoast(float x, float z);
// 0.12.0: the run-on channels of the river mouths (source metres, same centre line as in srcHeight) become world
// segments too, then every segment goes into a 16 m grid for the distance lookups
inline void buildRiverGrid()
{
    MapData& d = map();
    for (const auto& mo : d.mouths) {
        float px = mo.x, pz = mo.z;
        for (float t = 16.f; t <= 7000.f; t += 16.f) {
            const float c = -420.f * fbm(t * 0.0009f + mo.x * 0.001f, 3.f, 3) * smooth01(t / 800.f);
            const float cx = mo.x + mo.dx * t + mo.dz * c, cz = mo.z + mo.dz * t - mo.dx * c;
            const float w = clampf(mo.hw * (0.8f + t * 0.00012f) * kMapK * 2.2f, 1.6f, 5.5f);
            d.rsegs.push_back({ px * kMapK, pz * kMapK, cx * kMapK, cz * kMapK, w });
            px = cx; pz = cz;
            if (mainlandCoast(cx, cz) < -60.f) break;   // reached the open sea
        }
    }
    if (d.rsegs.empty()) return;
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (const auto& r : d.rsegs) { x0 = std::min({ x0, r.ax, r.bx }); z0 = std::min({ z0, r.az, r.bz }); x1 = std::max({ x1, r.ax, r.bx }); z1 = std::max({ z1, r.az, r.bz }); }
    const float C = 16.f, M = 24.f;
    d.rgX = x0 - M; d.rgZ = z0 - M;
    d.rgW = (int)((x1 - x0 + 2 * M) / C) + 1; d.rgH = (int)((z1 - z0 + 2 * M) / C) + 1;
    d.rgrid.assign((size_t)d.rgW * d.rgH, {});
    for (int i = 0; i < (int)d.rsegs.size(); ++i) {
        const RiverSeg& r = d.rsegs[i]; const float m = r.hw + 14.f;
        const int i0 = std::max(0, (int)((std::min(r.ax, r.bx) - m - d.rgX) / C)), i1 = std::min(d.rgW - 1, (int)((std::max(r.ax, r.bx) + m - d.rgX) / C));
        const int j0 = std::max(0, (int)((std::min(r.az, r.bz) - m - d.rgZ) / C)), j1 = std::min(d.rgH - 1, (int)((std::max(r.az, r.bz) + m - d.rgZ) / C));
        for (int j = j0; j <= j1; ++j) for (int k = i0; k <= i1; ++k) d.rgrid[(size_t)j * d.rgW + k].push_back(i);
    }
}
// distance (world m) from the nearest river bank, < 0 inside the channel; 99 when none is near
inline float riverDist(float x, float z)
{
    const MapData& d = map();
    if (d.rgrid.empty()) return 99.f;
    const int i = (int)((x - d.rgX) / 16.f), j = (int)((z - d.rgZ) / 16.f);
    if (i < 0 || j < 0 || i >= d.rgW || j >= d.rgH) return 99.f;
    float best = 99.f;
    for (int k : d.rgrid[(size_t)j * d.rgW + i]) {
        const RiverSeg& r = d.rsegs[k];
        const float dx = r.bx - r.ax, dz = r.bz - r.az, l2 = dx * dx + dz * dz;
        const float t = l2 > 0 ? clampf(((x - r.ax) * dx + (z - r.az) * dz) / l2, 0.f, 1.f) : 0.f;
        const float ex = r.ax + dx * t - x, ez = r.az + dz * t - z;
        best = std::min(best, std::sqrt(ex * ex + ez * ez) - r.hw);
    }
    return best;
}
// 0.11.0: rivers that met the export's old coast keep a channel through the new land out to the sea.
// Called with map/rivers.txt after loadMap (R hw depth n, then n lines "x z [hw]"; the last point is the mouth).
inline void setRiverMouths(const std::string& txt)
{
    MapData& d = map(); d.mouths.clear(); d.rsegs.clear(); d.rgrid.clear();
    if (d.w == 0) return;
    const char* p = txt.c_str(); char* e = nullptr;
    while (*p) {
        while (*p && *p != 'R') ++p;
        if (!*p) break;
        ++p;
        const float hw = std::strtof(p, &e); p = e; std::strtof(p, &e); p = e;
        const int n = (int)std::strtol(p, &e, 10); p = e;
        std::vector<float> xs, zs;
        for (int k = 0; k < n; ++k) {
            xs.push_back(std::strtof(p, &e)); p = e; zs.push_back(std::strtof(p, &e)); p = e;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p && *p != '\n' && *p != '\r') { std::strtof(p, &e); p = e; }
        }
        if (n < 2) continue;
        {   // 0.12.0: the river in world metres; the channel is widened to a stream the small world can show
            const float w = clampf(hw * kMapK * 2.2f, 1.6f, 4.5f);
            for (int k = 1; k < n; ++k) d.rsegs.push_back({ xs[k - 1] * kMapK, zs[k - 1] * kMapK, xs[k] * kMapK, zs[k] * kMapK, w });
        }
        if (n < 6) continue;
        const float mx = xs[n - 1], mz = zs[n - 1];
        const float oc = sampleGrid(d.ocean, clampf((mx - d.x0) / d.cell, 0.f, d.w - 1.f), clampf((mz - d.z0) / d.cell, 0.f, d.h - 1.f));
        if (oc < 0.15f) continue;   // ends in a lake
        float dx = mx - xs[n - 6], dz = mz - zs[n - 6]; const float l = std::sqrt(dx * dx + dz * dz) + 1e-3f; dx /= l; dz /= l;
        d.mouths.push_back({ mx, mz, dx, dz, hw });
    }
    buildRiverGrid();
}
// Signed distance (m, approx.) inside the mainland coast. Star-shaped around the map centre, so it is one piece.
inline float mainlandCoast(float x, float z)
{
    const MapData& d = map();
    // centred on the export's land (it sits in a sea border), about its size
    const float hx = 9800.f * kCoastX, hz = 9000.f * kCoastZ;   // 0.12.0: trimmed to a ~1.5 x 1.4 km mainland
    const float mx = d.x0 + (d.w - 1) * d.cell * 0.56f, mz = d.z0 + (d.h - 1) * d.cell * 0.55f;
    // gentle domain warp for a wiggly (not purely radial) outline
    const float wx = fbm(x * 0.00035f + 4.4f, z * 0.00035f - 1.9f, 3) * 0.10f, wz = fbm(x * 0.00035f - 7.3f, z * 0.00035f + 2.6f, 3) * 0.10f;
    const float u = (x - mx) / hx + wx, v = (z - mz) / hz + wz;
    const float re = std::pow(std::pow(std::fabs(u), 2.1f) + std::pow(std::fabs(v), 2.1f), 1.f / 2.1f);
    const float th = std::atan2(v, u), c = std::cos(th), sn = std::sin(th);
    // the radius varies with direction: big lobes (peninsulas / bays) and smaller headlands
    const float R = 1.02f + 0.6f * fbm(c * 1.3f + 3.1f, sn * 1.3f - 2.2f, 3) + 0.22f * fbm(c * 4.2f + 8.f, sn * 4.2f + 1.f, 3);
    return (R - re) * std::min(hx, hz) + 160.f * fbm(x * 0.0024f - 3.f, z * 0.0024f + 6.f, 3);
}
// Height of the big source map (source metres in and out), before the small-world scaling.
inline float srcHeight(float x, float z)
{
    const MapData& d = map();
    const float gx = (x - d.x0) / d.cell, gz = (z - d.z0) / d.cell;
    const float W = (float)(d.w - 1), Hh = (float)(d.h - 1);
    const float cx = clampf(gx, 0.f, W), cz = clampf(gz, 0.f, Hh);
    float h = sampleGrid(d.m, cx, cz);
    const float out = std::sqrt((gx - cx) * (gx - cx) + (gz - cz) * (gz - cz)) * d.cell;   // metres past the map edge
    // 0.11.0: the mainland is an organic, irregular landmass instead of the export's rectangle: a rounded blob
    // (about the same area) whose radius wobbles with the direction (peninsulas, broad bays) plus km-scale wiggle.
    // The export's open sea (and everything past its edges) is filled with procedural hills, then everything
    // outside the organic coast sinks into the sea; inside it the map heights are kept.
    const float coast = mainlandCoast(x, z);   // metres inside the coast (< 0 = sea)
    if (coast > -700.f) {
        const float oc = std::max(clampf(sampleGrid(d.ocean, cx, cz), 0.f, 1.f), smooth01(out / 500.f));   // past the edge: always procedural
        const float fill = std::max(wildHeight(x, z) * 0.7f + 22.f, 6.f);
        h = lerpf(h, fill, smooth01(oc * 1.25f));
        for (const auto& m : d.mouths) {   // the river runs on through the filled land (widening estuary)
            const float rx = x - m.x, rz = z - m.z, t = rx * m.dx + rz * m.dz;
            if (t < -200.f || t > 7000.f) continue;
            const float tc = std::max(t, 0.f);
            const float side = std::fabs(rx * m.dz - rz * m.dx + 420.f * fbm(t * 0.0009f + m.x * 0.001f, 3.f, 3) * smooth01(t / 800.f));   // meanders
            const float wdt = m.hw * (0.8f + tc * 0.00012f), bed = -2.8f - tc * 0.0008f;
            const float k = smooth01((side - wdt) / (40.f + tc * 0.02f));
            h = lerpf(std::min(h, bed), h, std::max(k, 1.f - smooth01((t + 200.f) / 200.f)));
        }
    } else h = std::min(h, -9.f);
    {   // sink everything outside the coast into the sea (a 650 m shore belt so mountains slope down, no cliffs)
        const float e = smooth01((250.f - coast) / 650.f);
        if (e > 0.f) {
            float seaFloor = std::max(-14.f - std::max(-coast, 0.f) * 0.02f, -48.f - 12.f * fbm(x * 0.002f, z * 0.002f, 2));
            h = lerpf(h, std::min(h, seaFloor), e);
        }
    }
    (void)out;
    if (coast < 400.f) h = std::max(h, islandHeight(x, z, 0.f, 0.f));
    return h;
}
// Height (world metres, sea level 0).
inline float heightAt(float x, float z)
{
    const MapData& d = map();
    // fine detail at world scale (the ground keeps its small bumps and hollows)
    const float detail = fbm(x * 0.035f + 11.f, z * 0.035f - 7.f, 3) * 1.4f + fbm(x * 0.011f - 4.f, z * 0.011f + 2.f, 3) * 1.6f;
    if (d.w == 0) return wildHeight(x, z) + detail;
    float h = vScale(srcHeight(x / kMapK, z / kMapK));
    {   // 0.12.0: the river channels carved at world scale (stream beds below sea level, soft banks)
        const float rd = riverDist(x, z);
        if (rd < 10.f) {
            const float bed = -0.9f - 0.12f * std::max(0.f, -rd);
            const float k = smooth01((rd + 0.6f) / 7.f);
            h = lerpf(std::min(h, bed), h, k);
        }
    }
    if (h < -0.8f) {   // 0.11.0: small trenches / runnels in the sandy sea floor and the river beds, here and there
        const float uw = smooth01((-0.8f - h) / 1.8f);
        const float mask = smooth01((fbm(x * 0.0011f - 5.f, z * 0.0011f + 8.f, 2) + 0.02f) / 0.18f);
        if (mask > 0.f) {
            const float n = fbm(x * 0.011f + 13.f + 0.3f * fbm(x * 0.03f, z * 0.03f, 2), z * 0.011f - 21.f, 3);
            const float tr = 1.f - smooth01(std::fabs(n) / 0.028f);
            h -= tr * tr * (3.f - 2.f * tr) * mask * uw * 1.3f;
        }
    }
    {   // 0.11.0: gentle beaches: flatten the ground around sea level (about 1:10 instead of 1:4 at the water line)
        // so the waves have room to wash up the sand; monotonic in h, so no ledges or steps
        const float b = 1.f - smooth01(std::fabs(h) / 3.f);
        h *= 1.f - 0.65f * b;
    }
    // fine detail on land; smooth sandy beaches and sea floor
    const float landK = smooth01((h - 1.5f) / 6.f);
    return h + detail * (0.15f + 0.85f * landK);
}
// water depth at a point (m, > 0 = under water)
inline float waterDepth(float ground) { return kSeaLevel - ground; }

struct Chunk { int cx = 0, cz = 0, level = 0; unsigned vbo = 0; V3 center; float radius = 0; bool used = false; };

inline int verts1D(int level) { return (kGrid - 1) / kStrides[level] + 1; }

// Vertex: pos[3], normal[3]. Grid of verts1D^2, then a skirt ring (4 * verts1D) hanging down to hide seams between levels.
inline void buildChunk(int cx, int cz, int level, std::vector<float>& out, float& ymin, float& ymax)
{
    const int st = kStrides[level], N = verts1D(level);
    const float sp = kSpacing * st, ox = cx * kChunkSize, oz = cz * kChunkSize;
    std::vector<float> h((N + 2) * (N + 2));
    for (int j = -1; j <= N; ++j)
        for (int i = -1; i <= N; ++i) h[(j + 1) * (N + 2) + (i + 1)] = heightAt(ox + i * sp, oz + j * sp);
    auto H = [&](int a, int b) { return h[(b + 1) * (N + 2) + (a + 1)]; };
    out.resize((size_t)(N * N + 4 * N) * 6);
    ymin = 1e9f; ymax = -1e9f;
    auto put = [&](size_t k, int i, int j, float drop) {
        V3 n = norm(V3(H(i - 1, j) - H(i + 1, j), 2.f * sp, H(i, j - 1) - H(i, j + 1)));
        float* v = &out[k * 6];
        v[0] = ox + i * sp; v[1] = H(i, j) - drop; v[2] = oz + j * sp;
        v[3] = n.x; v[4] = n.y; v[5] = n.z;
        ymin = std::min(ymin, v[1]); ymax = std::max(ymax, v[1]);
    };
    for (int j = 0; j < N; ++j) for (int i = 0; i < N; ++i) put((size_t)j * N + i, i, j, 0.f);
    const float drop = 2.f + sp * 1.5f;
    size_t k = (size_t)N * N;
    for (int i = 0; i < N; ++i) put(k++, i, 0, drop);          // south edge
    for (int i = 0; i < N; ++i) put(k++, i, N - 1, drop);      // north edge
    for (int j = 0; j < N; ++j) put(k++, 0, j, drop);          // west edge
    for (int j = 0; j < N; ++j) put(k++, N - 1, j, drop);      // east edge
}
// Indices for a level, counter-clockwise seen from above; skirts are two-sided (culling is off for terrain skirts via winding both ways).
inline void buildIndices(int level, std::vector<uint32_t>& out)
{
    out.clear();
    const int N = verts1D(level);
    for (int j = 0; j + 1 < N; ++j)
        for (int i = 0; i + 1 < N; ++i) {
            uint32_t a = j * N + i, b = j * N + i + 1, c = (j + 1) * N + i, d = (j + 1) * N + i + 1;
            out.insert(out.end(), { a, c, b, b, c, d });
        }
    const uint32_t base = N * N;
    auto strip = [&](uint32_t topStart, uint32_t topStep, uint32_t skirtStart) {
        for (int i = 0; i + 1 < N; ++i) {
            uint32_t t0 = topStart + i * topStep, t1 = topStart + (i + 1) * topStep, s0 = skirtStart + i, s1 = skirtStart + i + 1;
            out.insert(out.end(), { t0, s0, t1, t1, s0, s1, t0, t1, s0, t1, s1, s0 });   // both windings
        }
    };
    strip(0, 1, base);                       // south: row 0
    strip((N - 1) * N, 1, base + N);         // north: row N-1
    strip(0, N, base + 2 * N);               // west: column 0
    strip(N - 1, N, base + 3 * N);           // east: column N-1
}
// Height matching the full-detail rendered triangles (grid corners + same diagonal split). Chunks near the player are
// always full detail, so the feet and the shadow sit exactly on the drawn ground.
inline float groundAt(float x, float z)
{
    const float gx = x / kSpacing, gz = z / kSpacing;
    const float fx0 = std::floor(gx), fz0 = std::floor(gz);
    const float fx = gx - fx0, fz = gz - fz0;
    const float x0 = fx0 * kSpacing, z0 = fz0 * kSpacing;
    const float ha = heightAt(x0, z0), hb = heightAt(x0 + kSpacing, z0), hc = heightAt(x0, z0 + kSpacing), hd = heightAt(x0 + kSpacing, z0 + kSpacing);
    // triangles (a,c,b) and (b,c,d): diagonal from b to c
    if (fx + fz <= 1.f) return ha + (hb - ha) * fx + (hc - ha) * fz;
    return hd + (hc - hd) * (1.f - fx) + (hb - hd) * (1.f - fz);
}
// Height of the rendered triangles at a coarser detail level (stride 1, 2, 4 ... grid steps; chunk grids line up)
inline float groundAtStride(float x, float z, int st)
{
    const float sp = kSpacing * (float)st;
    const float gx = x / sp, gz = z / sp;
    const float fx0 = std::floor(gx), fz0 = std::floor(gz);
    const float fx = gx - fx0, fz = gz - fz0;
    const float x0 = fx0 * sp, z0 = fz0 * sp;
    const float ha = heightAt(x0, z0), hb = heightAt(x0 + sp, z0), hc = heightAt(x0, z0 + sp), hd = heightAt(x0 + sp, z0 + sp);
    if (fx + fz <= 1.f) return ha + (hb - ha) * fx + (hc - ha) * fz;
    return hd + (hc - hd) * (1.f - fx) + (hb - hd) * (1.f - fz);
}
// Lowest ground under a round footprint (centre + 8 points on the rim): objects sit IN the slope instead of
// floating on its downhill side
inline float groundUnder(float x, float z, float r)
{
    float m = groundAt(x, z);
    for (int k = 0; k < 8; ++k) { const float a = (float)k * 0.785398f; m = std::min(m, groundAt(x + std::cos(a) * r, z + std::sin(a) * r)); }
    return m;
}
inline V3 normalAt(float x, float z)
{
    const float e = 0.35f;
    return norm(V3(groundAt(x - e, z) - groundAt(x + e, z), 2.f * e, groundAt(x, z - e) - groundAt(x, z + e)));
}

} // namespace terrain
