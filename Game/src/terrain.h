// Zumiez - procedural terrain (no trees, terrain only). The same height function is used for the mesh and for
// putting the characters' feet on the ground.
#pragma once
#include <cstdint>
#include <vector>
#include "zmath.h"

namespace terrain {

constexpr int kChunks = 4;            // kChunks x kChunks chunks
constexpr int kGrid = 129;            // vertices per chunk side
constexpr float kSpacing = 2.0f;      // metres between vertices
constexpr float kChunkSize = (kGrid - 1) * kSpacing;    // 256 m
constexpr float kHalfWorld = kChunks * kChunkSize * 0.5f;  // 512 m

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
// Analytic height (metres). Gentle meadow near the spawn, rolling hills, ridged mountains toward the edges.
inline float heightAt(float x, float z)
{
    const float d = std::sqrt(x * x + z * z);
    const float hills = fbm(x * 0.0045f, z * 0.0045f, 5) * 26.f;
    const float detail = fbm(x * 0.035f + 11.f, z * 0.035f - 7.f, 3) * 1.6f;
    const float mtnMask = smooth01((d - 140.f) / 260.f);
    const float mtn = ridged(x * 0.0028f + 5.f, z * 0.0028f + 9.f, 6) * 230.f * mtnMask;
    const float rim = smooth01((d - 380.f) / 140.f) * 60.f;    // raise the outer rim so the world edge is hidden
    const float meadow = 1.f - smooth01((d - 15.f) / 60.f) * 1.f;
    return (hills + detail) * (1.f - meadow * 0.8f) + mtn + rim;
}

struct Chunk { float ox, oz; unsigned vbo = 0; V3 center; float radius = 0; };

// Vertex: pos[3], normal[3]
inline void buildChunk(float ox, float oz, std::vector<float>& out)
{
    const int G = kGrid;
    std::vector<float> h((G + 2) * (G + 2));
    for (int j = -1; j <= G; ++j)
        for (int i = -1; i <= G; ++i) h[(j + 1) * (G + 2) + (i + 1)] = heightAt(ox + i * kSpacing, oz + j * kSpacing);
    out.resize((size_t)G * G * 6);
    for (int j = 0; j < G; ++j)
        for (int i = 0; i < G; ++i) {
            auto H = [&](int a, int b) { return h[(b + 1) * (G + 2) + (a + 1)]; };
            V3 n = norm(V3(H(i - 1, j) - H(i + 1, j), 2.f * kSpacing, H(i, j - 1) - H(i, j + 1)));
            float* v = &out[((size_t)j * G + i) * 6];
            v[0] = ox + i * kSpacing; v[1] = H(i, j); v[2] = oz + j * kSpacing;
            v[3] = n.x; v[4] = n.y; v[5] = n.z;
        }
}
// Indices with a stride (1 = full, 2 = half resolution), counter-clockwise seen from above.
inline void buildIndices(int stride, std::vector<uint32_t>& out)
{
    out.clear();
    const int G = kGrid;
    for (int j = 0; j + stride < G; j += stride)
        for (int i = 0; i + stride < G; i += stride) {
            uint32_t a = j * G + i, b = j * G + i + stride, c = (j + stride) * G + i, d = (j + stride) * G + i + stride;
            out.insert(out.end(), { a, c, b, b, c, d });
        }
}
// Height matching the rendered triangles (grid corners + same diagonal split).
inline float groundAt(float x, float z)
{
    const float gx = (x + kHalfWorld) / kSpacing, gz = (z + kHalfWorld) / kSpacing;
    const float fx0 = std::floor(gx), fz0 = std::floor(gz);
    const float fx = gx - fx0, fz = gz - fz0;
    const float x0 = fx0 * kSpacing - kHalfWorld, z0 = fz0 * kSpacing - kHalfWorld;
    const float ha = heightAt(x0, z0), hb = heightAt(x0 + kSpacing, z0), hc = heightAt(x0, z0 + kSpacing), hd = heightAt(x0 + kSpacing, z0 + kSpacing);
    // triangles (a,c,b) and (b,c,d): diagonal from b to c
    if (fx + fz <= 1.f) return ha + (hb - ha) * fx + (hc - ha) * fz;
    return hd + (hc - hd) * (1.f - fx) + (hb - hd) * (1.f - fz);
}

} // namespace terrain
