// Zumiez - procedural terrain (no trees, terrain only). The same height function is used for the mesh and for
// putting the characters' feet on the ground.
#pragma once
#include <cstdint>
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
// Analytic height (metres). Gentle meadow at the spawn, rolling hills everywhere, ridged mountain ranges (a ring around
// the spawn valley plus ranges placed by low-frequency noise, so the horizon always has mountains on it).
inline float heightAt(float x, float z)
{
    const float d = std::sqrt(x * x + z * z);
    const float hills = fbm(x * 0.0045f, z * 0.0045f, 5) * 26.f;
    const float detail = fbm(x * 0.035f + 11.f, z * 0.035f - 7.f, 3) * 1.6f;
    const float ring = smooth01((d - 140.f) / 260.f) * (1.f - 0.45f * smooth01((d - 700.f) / 500.f));
    const float region = smooth01((fbm(x * 0.0009f + 3.7f, z * 0.0009f - 8.2f, 3) + 0.02f) / 0.30f) * smooth01((d - 300.f) / 400.f);
    const float mtnMask = std::max(ring, region);
    const float mtn = ridged(x * 0.0028f + 5.f, z * 0.0028f + 9.f, 6) * 230.f * mtnMask;
    const float meadow = 1.f - smooth01((d - 15.f) / 60.f);
    return (hills + detail) * (1.f - meadow * 0.8f) + mtn;
}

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
