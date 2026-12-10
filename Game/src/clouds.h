// Zumiez - volumetric cloud noise: a tileable 64^3 RGBA8 3D texture built once at start-up.
//   R: Perlin-Worley (value fbm eroded by low-frequency Worley) - the base cloud shape
//   G, B, A: inverted Worley noise at 4, 8 and 16 cells per tile - billows and detail erosion
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace clouds {

constexpr int kNoise = 64;

inline uint32_t hash3(int x, int y, int z, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u + s * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(uint32_t h) { return (h & 0xffffff) / 16777216.f; }
inline int wrap(int i, int n) { i %= n; return i < 0 ? i + n : i; }

// tileable value noise with period p (lattice cells per tile)
inline float valueNoise(float x, float y, float z, int p, uint32_t seed)
{
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    float fx = x - ix, fy = y - iy, fz = z - iz;
    auto q = [](float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); };
    fx = q(fx); fy = q(fy); fz = q(fz);
    float v[8];
    for (int k = 0; k < 8; ++k) v[k] = hf(hash3(wrap(ix + (k & 1), p), wrap(iy + ((k >> 1) & 1), p), wrap(iz + (k >> 2), p), seed));
    const float a = v[0] + (v[1] - v[0]) * fx, b = v[2] + (v[3] - v[2]) * fx, c = v[4] + (v[5] - v[4]) * fx, d = v[6] + (v[7] - v[6]) * fx;
    const float e = a + (b - a) * fy, f = c + (d - c) * fy;
    return e + (f - e) * fz;
}

// tileable Worley F1 (distance to the nearest feature point), `cells` per tile, coordinates in [0,1)
inline float worley(float u, float v, float w, int cells, uint32_t seed)
{
    const float x = u * cells, y = v * cells, z = w * cells;
    const int ix = (int)std::floor(x), iy = (int)std::floor(y), iz = (int)std::floor(z);
    float best = 9.f;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int cx = ix + dx, cy = iy + dy, cz = iz + dz;
                const uint32_t h = hash3(wrap(cx, cells), wrap(cy, cells), wrap(cz, cells), seed);
                const float px = cx + hf(h), py = cy + hf(h * 747796405u + 1u), pz = cz + hf(h * 2891336453u + 7u);
                const float d = (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z);
                if (d < best) best = d;
            }
    return std::sqrt(best);
}

inline void Build(std::vector<uint8_t>& out)
{
    const int N = kNoise;
    out.resize((size_t)N * N * N * 4);
    auto to8 = [](float f) { f = f < 0 ? 0 : f > 1 ? 1 : f; return (uint8_t)(f * 255.f + 0.5f); };
    for (int z = 0; z < N; ++z)
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const float u = (x + 0.5f) / N, v = (y + 0.5f) / N, w = (z + 0.5f) / N;
                // value fbm, 4 octaves from 4 cells per tile
                float fbm = 0, amp = 0.5f, norm = 0;
                for (int o = 0; o < 4; ++o) {
                    const int p = 4 << o;
                    fbm += amp * valueNoise(u * p, v * p, w * p, p, 11u + o);
                    norm += amp; amp *= 0.5f;
                }
                fbm /= norm;
                const float w1 = 1.f - worley(u, v, w, 4, 3u), w2 = 1.f - worley(u, v, w, 8, 5u), w3 = 1.f - worley(u, v, w, 16, 9u);
                const float wfbm = w1 * 0.625f + w2 * 0.25f + w3 * 0.125f;
                // Perlin-Worley: remap the fbm with the Worley fbm (billowy, connected blobs)
                float pw = (fbm - (wfbm - 1.f)) / (1.f - (wfbm - 1.f));
                pw = (pw - 0.35f) / 0.6f;
                uint8_t* o = &out[(((size_t)z * N + y) * N + x) * 4];
                o[0] = to8(pw); o[1] = to8(w1); o[2] = to8(w2); o[3] = to8(w3);
            }
}

} // namespace clouds
