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

// 0.12.7: photo grass. A clump is 3 crossed, alpha-tested cards (60 degrees apart, slightly off centre) showing photo
// scanned grass clumps / tufts from assets/grass/clumps.png (Poly Haven CC0 scans, Tools: Game/tools/grass), 3 rows
// high so they bend. Vertex = a0 (card x -0.5..0.5, t 0 root .. 1 top, card index, 0) + a1 (angle, offset x, offset z, u flip).
constexpr int kCards = 3, kRows = 3;
inline void BuildClump(std::vector<float>& v, std::vector<uint16_t>& idx)
{
    v.clear(); idx.clear();
    for (int k = 0; k < kCards; ++k) {
        const float ang = k * 1.0471976f + (terrain::hash2(k, 17) - 0.5f) * 0.3f;
        const float ox = (terrain::hash2(k, 91) - 0.5f) * 0.3f, oz = (terrain::hash2(k, 53) - 0.5f) * 0.3f;
        const float flip = (k & 1) ? 1.f : 0.f;
        const uint16_t base = (uint16_t)(v.size() / 8);
        for (int r = 0; r <= kRows; ++r)
            for (int c = 0; c < 2; ++c) {
                const float a[8] = { c - 0.5f, (float)r / kRows, (float)k, 0.f, ang, ox, oz, flip };
                v.insert(v.end(), a, a + 8);
            }
        for (int r = 0; r < kRows; ++r) {
            const uint16_t l0 = base + r * 2, r0 = l0 + 1, l1 = l0 + 2, r1 = l0 + 3;
            idx.insert(idx.end(), { l0, r0, l1, r0, r1, l1 });
        }
    }
}
// a card clump covers far more ground than the old 5 blade clump: only this part of the instance sequence is drawn
constexpr float kCardShare = 0.6f;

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
        // 0.12.8: natural, uneven grass. A spot is drawn, then kept with the local density, up to 4 tries, so the
        // clumps gather where the ground is lush: big regions (lush meadow / sparse field), 4-6 m patches with gaps,
        // and tight groups of tufts (part of the spots snap to a group centre in a 2.5 m cell). Hills are tuftier.
        float lx = 0, lz = 0; bool keep = false;
        for (int tr = 0; tr < 4 && !keep; ++tr) {
            lx = rnd() * kTile; lz = rnd() * kTile;
            const float wx0 = ox + lx, wz0 = oz + lz;
            const float region = fbm(wx0 * 0.011f + 31.f, wz0 * 0.011f - 17.f, 2) * 0.5f + 0.5f;    // ~90 m
            const float kind = fbm(wx0 * 0.02f - 53.f, wz0 * 0.02f + 11.f, 2) * 0.5f + 0.5f;      // clumpy or even
            const float hill = clampf((H((int)(lx / kSpacing + 0.5f), (int)(lz / kSpacing + 0.5f)) - 18.f) / 60.f, 0.f, 1.f);
            const float clumpy = clampf(0.25f + kind * 0.75f + hill * 0.35f, 0.f, 1.f);
            if (rnd() < 0.55f * clumpy) {   // into a group: the centre of this 2.5 m cell, within ~0.8 m
                const int cxI = (int)std::floor(wx0 / 2.5f), czI = (int)std::floor(wz0 / 2.5f);
                const float gcx = (cxI + 0.2f + 0.6f * hash2(cxI, czI * 7 + 3)) * 2.5f, gcz = (czI + 0.2f + 0.6f * hash2(cxI * 5 + 1, czI)) * 2.5f;
                const float a = rnd() * 6.2831853f, rad = std::sqrt(rnd()) * (0.35f + 0.5f * (1.f - clumpy));
                lx = clampf(gcx + std::cos(a) * rad - ox, 0.f, kTile - 0.001f); lz = clampf(gcz + std::sin(a) * rad - oz, 0.f, kTile - 0.001f);
            }
            const float wx1 = ox + lx, wz1 = oz + lz;
            const float blob = fbm(wx1 * 0.17f - 9.f, wz1 * 0.17f + 4.f, 2) * 0.5f + 0.5f;          // ~5 m patches
            const float grp = hash2((int)std::floor(wx1 / 2.5f) * 3 + 1, (int)std::floor(wz1 / 2.5f) * 3 + 2);   // some groups missing
            float dens = 0.22f + 0.78f * smooth01((region - 0.25f) / 0.45f);
            dens *= 1.f - clumpy * 0.85f * (1.f - smooth01((blob - 0.36f) / 0.26f));
            dens *= grp < 0.18f * clumpy ? 0.15f : 1.f;
            keep = rnd() < clampf(dens * 1.15f, 0.f, 1.f);
        }
        const float rr = rnd(), rv = rnd(), rg = rnd();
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
        // flat fields: mostly short lawn with tall patches; hills and lush regions: taller, mixed tufts
        const float hillT = clampf((y - 18.f) / 60.f, 0.f, 1.f) * 0.25f + clampf(slope / 0.1f, 0.f, 1.f) * 0.15f;
        const float tallness = clampf(patch * 1.25f - 0.15f + hillT + (rv - 0.5f) * 0.65f + (keep ? 0.f : -0.3f), 0.f, 0.999f);
        // thinner grass in some spots: a smooth, light thinning (the old hard 70 % cut drew blocky bands / stripes)
        const float gn = fbm(wx * 0.07f - 2.f, wz * 0.07f + 5.f, 3);
        const float thin = clampf((-0.22f - gn) / 0.3f, 0.f, 1.f) * 0.4f;
        const bool gap = rg < thin || !keep;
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
