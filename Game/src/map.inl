// ============================================================================ map (0.10.0)
// The map and the minimap are drawn from the same terrain rules as the world: the grass / dirt / rock / snow / sand
// mix of the terrain shader, the forests of scatter::ForestAt as tree crowns, the rock fields of the rock layer
// (river banks, scree, boulders on slopes), the flower meadows, the rivers and the coral reefs under the sea.
// Tiles of 128 x 128 px are built a few rows per frame (nearest first) and cached:
//   level 0: 256 m per tile (2 m per pixel)  - close up, single trees and rocks
//   level 1: 2048 m per tile (16 m per pixel) - the region
namespace zmap {

constexpr int kPx = 128;
static const float kSpan[2] = { 256.f, 2048.f };

struct Tile { GLuint tex = 0; std::vector<uint8_t> px; double used = 0; bool done = false; };
static std::unordered_map<int64_t, Tile> tiles;
static int64_t Key(int lv, int tx, int tz) { return ((int64_t)lv << 60) ^ ((int64_t)(uint32_t)(tx + (1 << 27)) << 28) ^ (int64_t)(uint32_t)(tz + (1 << 27)); }

// the tile being built (a few rows per frame)
struct Job { bool on = false; int lv = 0, tx = 0, tz = 0, row = 0; std::vector<float> h; std::vector<uint8_t> px; };
static Job job;
static int builtCount = 0;   // bumps when a tile finishes (the minimap re-assembles)

static float Hash(int x, int z, int s) { return terrain::hash2(x * 7 + s * 131, z * 13 - s * 71); }
static float Disp1(float x)
{
    x = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);   // ACES, as the game
    return std::pow(clampf(x, 0.f, 1.f), 1.f / 2.2f);
}
static V3 Disp(V3 c) { return V3(Disp1(c.x), Disp1(c.y), Disp1(c.z)); }
static float SStep(float a, float b, float x) { const float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }

// one map pixel at (x, z): height h and gradient (gx, gz) from the height grid. Returns display sRGB 0..1.
static V3 PixelColor(int lv, float x, float z, float h, float gx, float gz, int ix, int iz)
{
    const float mpp = kSpan[lv] / kPx;
    const float grad = std::sqrt(gx * gx + gz * gz);
    const V3 n = norm(V3(-gx, 1.f, -gz));
    const float slope = 1.f - n.y;
    const V3 Ld = norm(V3(-0.6f, 0.7f, -0.4f));
    const float shade = 0.55f + 0.62f * std::max(0.f, dot(n, Ld));
    const float n1 = terrain::vnoise(x * 0.11f, z * 0.11f), n2 = terrain::vnoise(x * 0.037f + 3.f, z * 0.037f - 1.f);
    V3 col;
    if (h < terrain::kSeaLevel) {
        const float depth = -h;
        col = mixc(V3(0.20f, 0.42f, 0.50f), V3(0.05f, 0.16f, 0.30f), smooth01(depth / 10.f));
        col = mixc(col, V3(0.62f, 0.56f, 0.42f) * 0.8f, smooth01((1.2f - depth) / 1.2f) * 0.5f);   // shallows over the sand
        // coral reef (same rule as the coral layer): coloured patches seen through the water
        if (depth > 1.2f && depth < 6.4f) {
            const float reef = terrain::fbm(x * 0.012f - 13.f, z * 0.012f + 4.f, 3);
            const float dens = smooth01((reef + 0.12f) / 0.3f) * 0.38f;
            if (dens > 0.f && scatter::RiverDist(x, z) > 30.f) {
                static const V3 cc[6] = { { 0.95f, 0.45f, 0.55f }, { 0.97f, 0.56f, 0.22f }, { 0.62f, 0.36f, 0.82f },
                                          { 0.96f, 0.86f, 0.30f }, { 0.30f, 0.80f, 0.74f }, { 0.86f, 0.26f, 0.22f } };
                const float through = 0.75f * std::exp(-depth * 0.08f);
                if (lv == 0) {
                    if (Hash(ix, iz, 5) < dens * 1.9f) col = mixc(col, cc[(int)(Hash(ix, iz, 6) * 5.99f)], through);
                } else col = mixc(col, V3(0.80f, 0.50f, 0.55f), dens * 1.2f * through);
            }
        }
        return col;
    }
    // ---- land: the terrain shader's material mix (linear albedo)
    V3 grass = mixc(V3(0.060f, 0.095f, 0.028f), V3(0.135f, 0.150f, 0.055f), n1);
    grass = grass * (0.85f + 0.3f * n2);
    const V3 dirt = mixc(V3(0.20f, 0.15f, 0.10f), V3(0.30f, 0.24f, 0.17f), n2);
    const V3 rock = mixc(V3(0.23f, 0.22f, 0.21f), V3(0.38f, 0.36f, 0.33f), n1);
    const V3 snow = V3(0.74f, 0.77f, 0.83f);
    const float tDirt = SStep(0.12f, 0.22f, slope + (n2 - 0.5f) * 0.12f);
    const float tRock = SStep(0.26f, 0.40f, slope + (n1 - 0.5f) * 0.15f);
    const float tAlp = SStep(33.f, 41.f, h + n1 * 5.6f);   // 0.12.0: small-world altitudes
    float tSnow = SStep(48.f, 57.f, h + n1 * 7.2f + (n2 - 0.5f) * 3.5f) * (1.f - SStep(0.30f, 0.48f, slope + (n2 - 0.5f) * 0.16f));
    V3 alb = mixc(grass, dirt, std::max(tDirt, tAlp * 0.6f));
    alb = mixc(alb, rock, std::max(tRock, tAlp * SStep(0.08f, 0.2f, slope)));
    alb = mixc(alb, snow, tSnow);
    const float tSand = (1.f - SStep(1.4f, 2.6f, h)) * (1.f - SStep(0.30f, 0.50f, slope));
    alb = mixc(alb, mixc(V3(0.30f, 0.26f, 0.19f), V3(0.42f, 0.37f, 0.28f), n2), tSand);

    const float rd = scatter::RiverDist(x, z);
    // flower meadows (the flower layer's rule): flat fields, no forest, away from the water
    if (h > 2.6f && h < 40.f && grad < 0.075f && rd > 6.f) {
        const float patch = terrain::fbm(x * 0.022f + 5.f, z * 0.022f - 7.f, 3);
        const float dens = smooth01((patch + 0.1f) / 0.35f) * 0.7f + 0.05f;
        if (dens > 0.2f) {
            static const V3 fc[5] = { { 0.55f, 0.06f, 0.04f }, { 0.60f, 0.48f, 0.05f }, { 0.62f, 0.62f, 0.58f }, { 0.30f, 0.12f, 0.45f }, { 0.55f, 0.25f, 0.30f } };
            const int cx = (int)std::floor(x / 14.f), cz = (int)std::floor(z / 14.f);
            const V3 c = fc[(int)(terrain::hash2(cx * 7 + 3, cz * 13 - 1) * 4.99f)];
            if (lv == 0) { if (Hash(ix, iz, 3) < (dens - 0.2f) * 0.9f) alb = mixc(alb, c, 0.85f); }
            else alb = mixc(alb, c, (dens - 0.2f) * 0.35f);
        }
    }
    // forest: tree crowns (a crown every ~5 m where the forest is dense; shade under the canopy)
    if (h > 2.5f && h < 48.f) {
        const float f = scatter::ForestAt(x, z, h, grad);
        if (f > 0.02f) {
            const V3 crown = mixc(V3(0.020f, 0.042f, 0.018f), V3(0.035f, 0.060f, 0.025f), n2);
            if (lv == 0) {
                const float cs = 5.f;
                const int cx = (int)std::floor(x / cs), cz = (int)std::floor(z / cs);
                float best = 1e9f, bh = 0;
                for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
                    const int qx = cx + dx, qz = cz + dz;
                    if (Hash(qx, qz, 11) > f * 0.9f) continue;
                    const float px = (qx + 0.2f + 0.6f * Hash(qx, qz, 12)) * cs, pz = (qz + 0.2f + 0.6f * Hash(qx, qz, 13)) * cs;
                    const float r = 1.6f + 1.4f * Hash(qx, qz, 14);
                    const float d = std::sqrt((x - px) * (x - px) + (z - pz) * (z - pz)) / r;
                    if (d < best) { best = d; bh = (x - px) * -0.6f + (z - pz) * -0.4f; }
                }
                alb = mixc(alb, V3(0.07f, 0.065f, 0.04f), f * 0.5f);          // needle litter, shade
                if (best < 1.f) alb = crown * (1.f + 0.35f * clampf(bh * 0.5f, -1.f, 1.f));   // the crown, lit from the north-west
            } else alb = mixc(alb, crown, f * 0.8f);
        }
    }
    // rocks (the rock layer's rule): river stones, scree above the tree line, boulders on slopes, beach stones
    {
        float p = 0.f;
        if (rd < -3.f) p = 0.16f; else if (rd < 9.f) p = 0.2f;
        else if (h > 37.6f) p = 0.03f; else if (grad > 0.35f && h > 3.2f) p = 0.012f; else if (h > 0.2f && h < 2.4f) p = 0.004f;
        if (p > 0.f) {
            const V3 rc = V3(0.30f, 0.29f, 0.28f) * (rd < 9.f ? 0.85f : 1.1f);
            if (lv == 0) { if (Hash(ix, iz, 21) < p * (mpp * mpp) / (3.6f * 3.6f) * 9.f) alb = rc * (0.9f + 0.3f * Hash(ix, iz, 22)); }
            else alb = mixc(alb, rc, std::min(0.5f, p * 2.f));
        }
    }
    col = alb * (shade * 2.5f);
    // rivers
    if (rd < 0.f) return mixc(V3(0.16f, 0.36f, 0.46f), V3(0.08f, 0.22f, 0.36f), smooth01(-rd / 12.f));
    col = Disp(col);
    if (rd < 1.5f) col = col * 0.8f;   // wet bank
    return col;
}

static void StartJob(int lv, int tx, int tz)
{
    job.on = true; job.lv = lv; job.tx = tx; job.tz = tz; job.row = 0;
    const float mpp = kSpan[lv] / kPx, x0 = tx * kSpan[lv], z0 = tz * kSpan[lv];
    job.h.assign((kPx + 2) * (kPx + 2), 0.f);
    job.px.assign((size_t)kPx * kPx * 4, 0);
    for (int j = -1; j <= kPx; ++j) for (int i = -1; i <= kPx; ++i)
        job.h[(j + 1) * (kPx + 2) + i + 1] = terrain::heightAt(x0 + (i + 0.5f) * mpp, z0 + (j + 0.5f) * mpp);
}
static void FinishJob()
{
    Tile& t = tiles[Key(job.lv, job.tx, job.tz)];
    t.px = std::move(job.px); t.done = true; t.used = Now();
    if (!t.tex) {
        glGenTextures(1, &t.tex);
        glBindTexture(GL_TEXTURE_2D, t.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kPx, kPx, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.px.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    job.on = false; ++builtCount;
    // keep the cache to ~240 tiles (the least recently used go)
    if (tiles.size() > 240) {
        auto old = tiles.end(); double ot = 1e18;
        for (auto it = tiles.begin(); it != tiles.end(); ++it) if (it->second.used < ot) { ot = it->second.used; old = it; }
        if (old != tiles.end()) { if (old->second.tex) glDeleteTextures(1, &old->second.tex); tiles.erase(old); }
    }
}
// work on the current tile until the time budget is spent; returns true when it finished
static bool RunJob(double until)
{
    if (!job.on) return false;
    const float mpp = kSpan[job.lv] / kPx, x0 = job.tx * kSpan[job.lv], z0 = job.tz * kSpan[job.lv];
    auto H = [&](int i, int j) { return job.h[(j + 1) * (kPx + 2) + i + 1]; };
    const int gx0 = (int)std::floor(x0 / mpp), gz0 = (int)std::floor(z0 / mpp);
    while (job.row < kPx) {
        const int j = job.row++;
        for (int i = 0; i < kPx; ++i) {
            const float y = H(i, j);
            const float gx = (H(i + 1, j) - H(i - 1, j)) / (2 * mpp), gz = (H(i, j + 1) - H(i, j - 1)) / (2 * mpp);
            V3 c = PixelColor(job.lv, x0 + (i + 0.5f) * mpp, z0 + (j + 0.5f) * mpp, y, gx, gz, gx0 + i, gz0 + j);
            // contour lines: every 10 m close up (index line every 50 m), every 50 m on the region map
            const float ci = job.lv == 0 ? 10.f : 50.f;
            const float c0 = std::floor(y / ci);
            if (y > 0.f && (std::floor(H(i + 1, j) / ci) != c0 || std::floor(H(i, j + 1) / ci) != c0))
                c = c * (std::fmod(c0 + 1000.f, 5.f) < 0.5f ? 0.62f : 0.82f);
            uint8_t* o = &job.px[((size_t)j * kPx + i) * 4];
            o[0] = (uint8_t)clampf(c.x * 255.f, 0, 255); o[1] = (uint8_t)clampf(c.y * 255.f, 0, 255); o[2] = (uint8_t)clampf(c.z * 255.f, 0, 255); o[3] = 255;
        }
        if (Now() > until) break;
    }
    if (job.row >= kPx) { FinishJob(); return true; }
    return false;
}
static Tile* Find(int lv, int tx, int tz)
{
    auto it = tiles.find(Key(lv, tx, tz));
    return it != tiles.end() && it->second.done ? &it->second : nullptr;
}
// build the wanted tiles (nearest to (cx, cz) first) for up to `ms` milliseconds
static void Pump(int lv, float cx, float cz, float radius, double ms)
{
    const double until = Now() + ms * 0.001;
    while (Now() < until) {
        if (job.on) { RunJob(until); continue; }
        const float S = kSpan[lv];
        const int r = (int)std::ceil(radius / S) + 1;
        const int ctx = (int)std::floor(cx / S), ctz = (int)std::floor(cz / S);
        int bx = 0, bz = 0; float bd = 1e18f; bool any = false;
        for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) {
            const int tx = ctx + dx, tz = ctz + dz;
            const float mx = std::max(0.f, std::fabs((tx + 0.5f) * S - cx) - S * 0.5f), mz = std::max(0.f, std::fabs((tz + 0.5f) * S - cz) - S * 0.5f);
            const float d = mx * mx + mz * mz;
            if (d > radius * radius) continue;
            if (Find(lv, tx, tz)) continue;
            if (d < bd) { bd = d; bx = tx; bz = tz; any = true; }
        }
        if (!any) return;
        StartJob(lv, bx, bz);
    }
}
// the minimap texture: 256 x 256 px at 2 m (512 m) around (cx, cz), assembled from the level 0 tiles
constexpr int kMiniPx = 256; constexpr float kMiniSpan = 512.f;
static int miniBuilt = -1;
static void AssembleMini(GLuint& tex, float cx, float cz)
{
    static std::vector<uint8_t> px((size_t)kMiniPx * kMiniPx * 4);
    const float x0 = cx - kMiniSpan * 0.5f, z0 = cz - kMiniSpan * 0.5f, mpp = kSpan[0] / kPx;
    for (int j = 0; j < kMiniPx; ++j) {
        const float z = z0 + (j + 0.5f) * mpp;
        const int tz = (int)std::floor(z / kSpan[0]); const int pj = std::min(kPx - 1, (int)((z - tz * kSpan[0]) / mpp));
        for (int i = 0; i < kMiniPx; ++i) {
            const float x = x0 + (i + 0.5f) * mpp;
            const int tx = (int)std::floor(x / kSpan[0]); const int pi = std::min(kPx - 1, (int)((x - tx * kSpan[0]) / mpp));
            uint8_t* o = &px[((size_t)j * kMiniPx + i) * 4];
            const Tile* t = Find(0, tx, tz);
            if (t) std::memcpy(o, &t->px[((size_t)pj * kPx + pi) * 4], 4);
            else { o[0] = 30; o[1] = 34; o[2] = 30; o[3] = 255; }
        }
    }
    if (!tex) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kMiniPx, kMiniPx, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    miniBuilt = builtCount;
}

} // namespace zmap
