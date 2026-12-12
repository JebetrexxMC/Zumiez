// Zumiez - grass: instanced clumps of curved blades in 7 height variants, streamed in 16 m tiles around the player.
// Each tile holds a random (shuffled) sequence of clumps; near the player every clump is drawn, further away only the
// first part of the sequence (with wider blades), so the density falls off smoothly without popping.
#pragma once
#include <cstdint>
#include <vector>
#include "terrain.h"

namespace grass {

constexpr float kTile = 16.f;                 // metres, multiple of the terrain spacing (2 m)
constexpr int kVariants = 7;
// height (m) of each variant: short lawn ... tall seeded meadow grass
constexpr float kHeights[kVariants] = { 0.12f, 0.20f, 0.30f, 0.42f, 0.58f, 0.78f, 1.05f };

struct Quality { float density, nearR; };      // clumps per m2 at full density, radius of full density
inline Quality QualityFor(int q)
{
    static const Quality t[5] = { { 0, 0 }, { 1.9f, 8.f }, { 3.6f, 12.f }, { 5.6f, 16.f }, { 8.4f, 22.f } };   // 0.11.0: ~55 % of the old density (lighter meadows)
    return t[q < 0 ? 0 : q > 4 ? 4 : q];
}
inline float DistanceFor(int d) { static const float t[4] = { 30.f, 60.f, 100.f, 150.f }; return t[d < 0 ? 0 : d > 3 ? 3 : d]; }
// fraction of the tile sequence that is visible at distance d
inline float Fraction(float d, float nearR) { return d <= nearR ? 1.f : std::pow(nearR / d, 1.5f); }

struct Tile { int tx = 0, tz = 0; unsigned vbo = 0; int count = 0, full = 0; V3 center; float radius = 0; bool used = false; };

// Clump mesh: 5 blades, 3 segments + tip. Vertex = a0 (baseX, baseZ, t, side) + a1 (facing, lean, heightMul, widthMul).
inline void BuildClump(std::vector<float>& v, std::vector<uint16_t>& idx)
{
    v.clear(); idx.clear();
    const int blades = 5, segs = 3;
    for (int b = 0; b < blades; ++b) {
        const float h0 = terrain::hash2(b, 17), h1 = terrain::hash2(b, 91), h2 = terrain::hash2(b, 53);
        const float ang = b * 2.39996f + h0 * 0.6f;          // golden-angle spread
        const float r = 0.04f + 0.10f * std::sqrt((b + 0.5f) / blades);
        const float bx = std::cos(ang) * r, bz = std::sin(ang) * r;
        const float facing = ang + 1.2f + h1;                // blade plane direction
        const float lean = 0.25f + 0.5f * h2;                // outward lean amount
        const float hm = 0.75f + 0.5f * terrain::hash2(b, 7), wm = 0.8f + 0.4f * terrain::hash2(b, 3);
        const uint16_t base = (uint16_t)(v.size() / 8);
        for (int s = 0; s <= segs; ++s) {
            const float t = (float)s / (segs + 1);
            for (int side = -1; side <= 1; side += 2) {
                const float a[8] = { bx, bz, t, (float)side, facing, ang * 0.f + lean, hm, wm };
                v.insert(v.end(), a, a + 8);
            }
        }
        const float tip[8] = { bx, bz, 1.f, 0.f, facing, lean, hm, wm };
        v.insert(v.end(), tip, tip + 8);
        for (int s = 0; s < segs; ++s) {
            const uint16_t l0 = base + s * 2, r0 = l0 + 1, l1 = l0 + 2, r1 = l0 + 3;
            idx.insert(idx.end(), { l0, r0, l1, r0, r1, l1 });
        }
        const uint16_t l = base + segs * 2, rr = l + 1, tp = base + (segs + 1) * 2;
        idx.insert(idx.end(), { l, rr, tp });
    }
}

// Clump instances of a tile: x, y, z, w (variant + rotation fraction, or -1 when the spot has no grass), dy/dx, dy/dz.
// The first `count` of the `full` sequence are generated; the sequence is the same for any count.
inline void BuildTile(int tx, int tz, int full, int count, std::vector<float>& out, float& ymin, float& ymax)
{
    using namespace terrain;
    const float ox = tx * kTile, oz = tz * kTile;
    const int G = (int)(kTile / kSpacing) + 1;               // 9 corners per side
    float hg[11][11];                                         // corners + one ring for slopes
    for (int j = -1; j <= G; ++j) for (int i = -1; i <= G; ++i) hg[j + 1][i + 1] = heightAt(ox + i * kSpacing, oz + j * kSpacing);
    auto H = [&](int i, int j) { return hg[j + 1][i + 1]; };
    out.resize((size_t)count * 6);
    ymin = 1e9f; ymax = -1e9f;
    uint32_t seed = (uint32_t)tx * 73856093u ^ (uint32_t)tz * 19349663u ^ 0x9e3779b9u;
    auto rnd = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed & 0xffffff) / 16777216.f; };
    for (int k = 0; k < count; ++k) {
        const float lx = rnd() * kTile, lz = rnd() * kTile, rr = rnd(), rv = rnd(), rg = rnd();
        const float gx = lx / kSpacing, gz = lz / kSpacing;
        int i = (int)gx, j = (int)gz; if (i > G - 2) i = G - 2; if (j > G - 2) j = G - 2;
        const float fx = gx - i, fz = gz - j;
        const float ha = H(i, j), hb = H(i + 1, j), hc = H(i, j + 1), hd = H(i + 1, j + 1);
        const float y = fx + fz <= 1.f ? ha + (hb - ha) * fx + (hc - ha) * fz : hd + (hc - hd) * (1.f - fx) + (hb - hd) * (1.f - fz);
        // slope from the surrounding corners (same as the terrain normals)
        const float sx = (H(i + 2, j) - H(i - 1, j)) / (3.f * kSpacing), sz = (H(i, j + 2) - H(i, j - 1)) / (3.f * kSpacing);
        const float slope = 1.f - 1.f / std::sqrt(1.f + sx * sx + sz * sz);
        const float wx = ox + lx, wz = oz + lz;
        // where the terrain shader paints dirt / rock / snow there is no grass
        const float n1 = fbm(wx * 0.05f, wz * 0.05f, 2);
        // soft edges (random per clump) so the bare areas never form straight lines
        const bool bare = slope > 0.13f + n1 * 0.05f + (rg - 0.5f) * 0.05f || y + n1 * 18.f + (rg - 0.5f) * 4.f > 250.f
                          || y + n1 * 0.8f + (rg - 0.5f) * 0.7f < 2.3f;   // sand beach / sea floor
        // patches: meadow patches grow tall seeded grass, between them short grass and some bare spots
        const float patch = fbm(wx * 0.045f + 7.f, wz * 0.045f - 3.f, 3) * 0.5f + 0.5f;
        const float tallness = clampf(patch * 1.25f - 0.1f + (rv - 0.5f) * 0.55f, 0.f, 0.999f);
        // thinner grass in some spots: a smooth, light thinning (the old hard 70 % cut drew blocky bands / stripes)
        const float gn = fbm(wx * 0.07f - 2.f, wz * 0.07f + 5.f, 3);
        const float thin = clampf((-0.22f - gn) / 0.3f, 0.f, 1.f) * 0.4f;
        const bool gap = rg < thin;
        float* o = &out[(size_t)k * 6];
        o[0] = wx; o[1] = y; o[2] = wz;
        o[3] = (bare || gap) ? -1.f : (float)(int)(tallness * kVariants) + rr * 0.999f;
        // ground gradient of the triangle under the clump: blade roots follow the slope (no floating on the downhill side)
        if (fx + fz <= 1.f) { o[4] = (hb - ha) / kSpacing; o[5] = (hc - ha) / kSpacing; }
        else { o[4] = (hd - hc) / kSpacing; o[5] = (hd - hb) / kSpacing; }
        ymin = std::min(ymin, y); ymax = std::max(ymax, y);
    }
    if (count == 0) { ymin = ymax = H(0, 0); }
}

} // namespace grass
