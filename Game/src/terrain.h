// Zumiez - procedural terrain (no trees, terrain only). The same height function is used for the mesh and for
// putting the characters' feet on the ground.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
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
struct MapData {
    int w = 0, h = 0; float cell = 20.f, x0 = 0, z0 = 0;
    std::vector<float> m, blur;   // heights (m); blur = smoothed copy used for the continuation past the edges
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
    // separable box blur (radius 8 cells, twice) for the edge continuation
    std::vector<float> t(d.m.size()); d.blur = d.m;
    const int R = 8;
    for (int pass = 0; pass < 2; ++pass) {
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
            float s = 0; for (int k = -R; k <= R; ++k) s += d.blur[(size_t)j * w + std::clamp(i + k, 0, w - 1)];
            t[(size_t)j * w + i] = s / (2 * R + 1);
        }
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) {
            float s = 0; for (int k = -R; k <= R; ++k) s += t[(size_t)std::clamp(j + k, 0, h - 1) * w + i];
            d.blur[(size_t)j * w + i] = s / (2 * R + 1);
        }
    }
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
    const float mtn = ridged(x * 0.0024f + 5.f, z * 0.0024f + 9.f, 5) * 140.f * smooth01((fbm(x * 0.0007f + 3.7f, z * 0.0007f - 8.2f, 3) + 0.05f) / 0.3f);
    return hills + mtn;
}
// Islands out in the sea past the map edges: small scattered ones (from 1.6 km out) and one bigger island
// (about 6 x 4.5 km, hills up to ~150 m) well off the south coast, with open water between it and the mainland.
inline float islandHeight(float x, float z, float out, float edgeLand)
{
    const MapData& d = map();
    float best = -1e9f;
    {   // scattered islands: peaks of a broad noise, only well away from the mainland
        const float n = fbm(x * 0.00042f + 7.1f, z * 0.00042f - 3.3f, 4) + 0.12f * fbm(x * 0.002f, z * 0.002f, 2);
        (void)edgeLand;
        const float far = smooth01((out - 1300.f) / 1000.f);
        const float core = (n - 0.43f) * 2600.f - (1.f - far) * 3000.f;   // ~ metres inside the coast
        if (core > -400.f) best = std::max(best, core * 0.045f + (wildHeight(x, z) * 0.45f) * smooth01(core / 350.f));
    }
    {   // the big island
        const float bx = d.x0 + (d.w - 1) * d.cell * 0.58f, bz = d.z0 + (d.h - 1) * d.cell + 6300.f;
        const float wx = fbm(x * 0.0006f + 2.2f, z * 0.0006f + 9.4f, 3) * 900.f, wz = fbm(x * 0.0006f - 5.1f, z * 0.0006f + 1.7f, 3) * 900.f;
        const float dx = (x + wx - bx) / 2900.f, dz = (z + wz - bz) / 2100.f;
        const float r = std::sqrt(dx * dx + dz * dz);
        const float core = (1.f - r) * 2000.f + fbm(x * 0.0025f + 4.f, z * 0.0025f, 3) * 260.f;   // metres inside the coast
        if (core > -600.f) best = std::max(best, core * 0.04f + (wildHeight(x, z) * 0.75f + 25.f) * smooth01(core / 600.f));
    }
    return best;
}
// Height (metres, sea level 0).
inline float heightAt(float x, float z)
{
    const MapData& d = map();
    const float detail = fbm(x * 0.035f + 11.f, z * 0.035f - 7.f, 3) * 1.4f + fbm(x * 0.011f - 4.f, z * 0.011f + 2.f, 3) * 3.0f;
    if (d.w == 0) return wildHeight(x, z) + detail;
    const float gx = (x - d.x0) / d.cell, gz = (z - d.z0) / d.cell;
    const float W = (float)(d.w - 1), Hh = (float)(d.h - 1);
    const float cx = clampf(gx, 0.f, W), cz = clampf(gz, 0.f, Hh);
    float h = sampleGrid(d.m, cx, cz);
    const float out = std::sqrt((gx - cx) * (gx - cx) + (gz - cz) * (gz - cz)) * d.cell;   // metres past the map edge
    // the export is a rectangle: where its land reaches the edge, cut bays into it and leave capes, so the coast
    // there is ragged instead of a straight line (the cut depth varies along the edge, 0 - 1.9 km)
    auto edgeCut = [&](float ex, float ez) { return 420.f + 300.f * fbm(ex * 0.003f - 2.f, ez * 0.003f + 5.f, 3) + 1500.f * clampf(0.45f + 2.0f * fbm(ex * 0.0006f + 3.f, ez * 0.0006f - 6.f, 4), 0.f, 1.f); };
    {
        const float inD = std::min(std::min(cx, W - cx), std::min(cz, Hh - cz)) * d.cell;
        if (inD < 2600.f) {
            const float e = smooth01((edgeCut(d.x0 + cx * d.cell, d.z0 + cz * d.cell) - inD) / 450.f);
            if (e > 0.f) h = lerpf(h, std::min(h, -9.f), e);
        }
    }
    if (out > 0.f) {
        // past the edge the land ends in a rounded coast a short way out (capes, 150 - 800 m) instead of the edge
        // heights running on outward as long strips; then open sea with separate islands
        const float ex = d.x0 + cx * d.cell, ez = d.z0 + cz * d.cell;
        float he = sampleGrid(d.blur, cx, cz);
        he = lerpf(he, std::min(he, -9.f), smooth01(edgeCut(ex, ez) / 450.f));
        const float landy = smooth01(he / 20.f + 0.2f);
        const float reach = 150.f + 650.f * clampf(0.5f + 1.4f * fbm(x * 0.0011f + 1.3f, z * 0.0011f - 4.1f, 4), 0.f, 1.f);
        const float t = smooth01(out / reach);
        const float land = he + (wildHeight(x, z) - 30.f) * 0.3f * landy * (1.f - t);
        float seaFloor = std::max(-14.f - out * 0.025f, -48.f - 12.f * fbm(x * 0.002f, z * 0.002f, 2));
        if (he < 0.f) seaFloor = std::min(seaFloor, std::max(he, -60.f));
        float c = lerpf(land, seaFloor, t);
        c = std::max(c, islandHeight(x, z, out, landy));
        h = lerpf(h, c, smooth01(out / 260.f));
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
inline V3 normalAt(float x, float z)
{
    const float e = 0.35f;
    return norm(V3(groundAt(x - e, z) - groundAt(x + e, z), 2.f * e, groundAt(x, z - e) - groundAt(x, z + e)));
}

} // namespace terrain
