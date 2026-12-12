// Zumiez - world scatter (included by main.cpp after birds.inl): taiga forest, wild flowers, rocks and corals.
// Everything is instanced and streamed in square tiles around the player; the placement is a deterministic hash of
// the tile, so the same tree / flower / rock always stands in the same spot.
//   trees    spruce, fir and golden larch (look of the forest reference photo), on hill and mountain slopes and rough
//            ground up to the tree line, only now and then a small grove on the flat fields; never on the beach or in
//            the rivers. Near tiles draw the full trees, far tiles a light silhouette model. Trunks block the player.
//   flowers  meadow flowers on the flat fields only: red poppy, yellow arctic poppy, wild rose, daisy / chamomile,
//            buttercup, forget-me-not, fireweed, lupine, cotton grass and harebell, growing in patches of one kind
//   rocks    boulders and stones in the river beds and on their banks, a few on the slopes, beaches and screes
//   corals   staghorn, sea fan, brain coral and tube sponges on the sea floor (2 - 16 m deep) around the coasts
// The rivers come from map/rivers.txt (centre lines written by Tools/map/make_map.py).

#include <map>

namespace scatter {

enum Kind {
    SPRUCE = 0, PINE, LARCH, OAK, STUMP, LOG,
    // 0.12.6: more shapes of every tree (own branching, height and crown) and bushes / juniper (no collisions)
    SPRUCE2, SPRUCE3, PINE2, LARCH2, OAK2, LINDEN, BUSH, BUSH2, JUNIPER,
    FL_POPPY, FL_ARCTIC, FL_ROSE, FL_DAISY, FL_BUTTERCUP, FL_FORGETMENOT, FL_FIREWEED, FL_LUPINE, FL_COTTON, FL_HAREBELL,
    ROCK, ROCK_LAST = ROCK + 15, CO_BRANCH, CO_FAN, CO_BRAIN, CO_TUBE, KIND_N
};
constexpr int kFlowerN = FL_HAREBELL - FL_POPPY + 1;
// 0.11.0: 16 rock types from the 3 scanned rocks: each type has its own proportions, a noise-sculpted surface and
// mud. Types 0-11 are stones / rocks, 12-15 big boulders (placed larger). Base scan = type % 3.
constexpr int kRockN = 16;
struct RockType { float sx, sy, sz, bump, freq, mud; };
static const RockType kRockT[kRockN] = {
    { 1.00f, 1.00f, 1.00f, 0.00f, 1.0f, 0.25f }, { 1.00f, 1.00f, 1.00f, 0.00f, 1.0f, 0.30f }, { 1.00f, 1.00f, 1.00f, 0.00f, 1.0f, 0.35f },
    { 1.25f, 0.70f, 1.10f, 0.08f, 2.2f, 0.55f }, { 0.85f, 1.35f, 0.90f, 0.07f, 2.6f, 0.20f }, { 1.40f, 0.55f, 1.30f, 0.06f, 1.8f, 0.70f },
    { 1.10f, 0.90f, 1.45f, 0.10f, 3.0f, 0.45f }, { 0.90f, 0.80f, 0.75f, 0.12f, 2.0f, 0.60f }, { 1.30f, 1.05f, 0.95f, 0.09f, 3.4f, 0.15f },
    { 0.75f, 0.60f, 1.20f, 0.07f, 2.4f, 0.80f }, { 1.15f, 1.20f, 1.15f, 0.11f, 1.6f, 0.40f }, { 1.50f, 0.45f, 1.00f, 0.05f, 2.8f, 0.90f },
    { 1.20f, 1.10f, 1.30f, 0.09f, 1.4f, 0.35f }, { 1.35f, 0.85f, 1.15f, 0.08f, 1.9f, 0.50f }, { 1.05f, 1.30f, 1.20f, 0.10f, 1.5f, 0.25f },
    { 1.45f, 0.75f, 1.50f, 0.07f, 2.1f, 0.65f },
};

struct Inst { float a[4], b[4], c[4]; };
static bool keepFlowerCpu = false;   // tests: keep the flower instances on the CPU   // (x y z scale) (yaw sway squashY 0) (tint rgb gloss)

// ---- rivers ------------------------------------------------------------------------------------------------------
struct RiverSeg { float ax, az, bx, bz, hw; };
static std::vector<RiverSeg> rsegs;
static std::unordered_map<int64_t, std::vector<int>> rcells;   // 128 m cells -> segments within reach
static int64_t CellKey(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }
static void LoadRivers()
{
    // 0.12.0: the river channels come from terrain (map/rivers.txt scaled to the small world + the run-on
    // channels to the coast), the same segments the ground is carved with
    rsegs.clear(); rcells.clear();
    for (const auto& r : terrain::map().rsegs) rsegs.push_back({ r.ax, r.az, r.bx, r.bz, r.hw });
    ZLOG("rivers: %d segments", (int)rsegs.size());
}
// distance to the nearest river bank (negative inside the water channel); 99 when no river is within ~60 m
static float RiverDist(float x, float z) { return terrain::riverDist(x, z); }

// ---- models ------------------------------------------------------------------------------------------------------
// vertex colour alpha > 0.9 marks parts tinted per instance (foliage, petals, rock, coral); others keep their colour
constexpr float kTint = 0.95f;
static uint32_t mseed = 1;
static float mr() { mseed ^= mseed << 13; mseed ^= mseed >> 17; mseed ^= mseed << 5; return (mseed & 0xffffff) / 16777216.f; }

static void TriUp(props::Mesh& m, V3 a, V3 b, V3 c, V3 col, float sh, V3 colTip = V3(-1, 0, 0))
{
    V3 n = cross(b - a, c - a); if (len(n) < 1e-12f) n = V3(0, 1, 0);
    if (n.y < 0) { n = n * -1.f; std::swap(b, c); }   // counter-clockwise seen from above: the upper side is the front
    const uint16_t i = (uint16_t)m.v.size();
    props::push(m, a, n, col, sh); props::push(m, b, n, col, sh); props::push(m, c, n, colTip.x >= 0 ? colTip : col, sh);
    m.i.insert(m.i.end(), { i, (uint16_t)(i + 1), (uint16_t)(i + 2) });
}
// tube from a to b (radii ra, rb), `seg` sides
static void Tube(props::Mesh& m, V3 a, V3 b, float ra, float rb, V3 ca, V3 cb, float sh, int seg)
{
    const V3 ax = norm(b - a);
    const V3 t1 = norm(cross(ax, std::fabs(ax.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0))), t2 = cross(ax, t1);
    const uint16_t base = (uint16_t)m.v.size();
    for (int r = 0; r < 2; ++r)
        for (int s = 0; s <= seg; ++s) {
            const float t = 2.f * PI * s / seg;
            const V3 rad = t1 * std::cos(t) + t2 * std::sin(t);
            props::push(m, (r ? b : a) + rad * (r ? rb : ra), rad, r ? cb : ca, sh);
        }
    for (int s = 0; s < seg; ++s) {
        const uint16_t p = base + s, q = p + 1, u = p + seg + 1, w = u + 1;
        m.i.insert(m.i.end(), { p, u, q, q, u, w });
    }
}
// jagged foliage: push the rim of a lathe ring in and out around the tree (branch tips)
static void Jag(props::Mesh& m, size_t from, float amt, float phase, int lobes)
{
    for (size_t k = from; k < m.v.size(); ++k) {
        float* p = m.v[k].p;
        const float r = std::sqrt(p[0] * p[0] + p[2] * p[2]);
        if (r < 0.25f) continue;
        const float a = std::atan2(p[2], p[0]);
        const float f = 1.f + amt * std::sin(a * lobes + phase) + amt * 0.5f * std::sin(a * (lobes * 2 + 1) + phase * 2.3f);
        p[0] *= f; p[2] *= f;
    }
}
// ---- trees: photo textured models -----------------------------------------------------------------------------------
// Built here from the CC0 Poly Haven photo assets packed by Tools/trees/make_tree_textures.py: every branch is an
// alpha-tested card showing a whole photographed needle / leaf spray (assets/trees/foliage.png), the trunks and limbs
// carry the photo bark (bark.jpg + normal map bark_n.jpg). Stumps and fallen logs are decimated Poly Haven scans.
// Three detail levels per tree: near (every branch), mid (fewer, bigger cards) and far (a few big cards).
struct TVtx { float p[3], n[3], uv[2], m[4]; };   // m = (texture, ambient occlusion, sway weight, -)
struct TMesh { std::vector<TVtx> v; std::vector<uint16_t> i; };
enum { BK_SPRUCE = 0, BK_PINE, BK_OAK, BK_STUMP, BK_LOG };
enum { LF_SPRUCE = 10, LF_PINE, LF_OAK, LF_LARCH };
constexpr int kTreeKinds = JUNIPER + 1, kLods = 3;
static bool IsShrub(int k) { return k == BUSH || k == BUSH2 || k == JUNIPER; }
static bool IsOakLike(int k) { return k == OAK || k == OAK2 || k == LINDEN; }

static void TPush(TMesh& m, V3 p, V3 n, float u, float v, float tex, float ao, float sway)
{
    n = norm(n);
    m.v.push_back({ { p.x, p.y, p.z }, { n.x, n.y, n.z }, { u, v }, { tex, ao, sway, 0 } });
}
// bark tube from a to b, radii ra / rb; the bark texture tiles every `tile` metres along and around
static void BarkTube(TMesh& m, V3 a, V3 b, float ra, float rb, int seg, float tex, float tile, float aoA, float aoB, float swayA, float swayB, float v0 = 0)
{
    const V3 ax = norm(b - a);
    const V3 t1 = norm(cross(ax, std::fabs(ax.y) < 0.9f ? V3(0, 1, 0) : V3(1, 0, 0))), t2 = cross(ax, t1);
    const float L = len(b - a), circ = 2.f * PI * std::max(ra, 0.02f);
    const float ur = std::max(1.f, std::round(circ / tile));
    const int rings = std::max(1, (int)std::ceil(L / 1.6f));
    const uint16_t base = (uint16_t)m.v.size();
    for (int r = 0; r <= rings; ++r) {
        const float t = r / (float)rings, rad = ra + (rb - ra) * t;
        const V3 c = a + (b - a) * t;
        for (int s = 0; s <= seg; ++s) {
            const float an = 2.f * PI * s / seg;
            const V3 d = t1 * std::cos(an) + t2 * std::sin(an);
            TPush(m, c + d * rad, d + ax * ((ra - rb) / std::max(L, 0.01f)), ur * s / seg, v0 + t * L / tile, tex, aoA + (aoB - aoA) * t, swayA + (swayB - swayA) * t);
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < seg; ++s) {
            const uint16_t p = base + r * (seg + 1) + s, q = p + 1, u = p + seg + 1, w = u + 1;
            m.i.insert(m.i.end(), { p, q, u, q, w, u });
        }
}
// a branch card: the photo spray starts at `base` and runs along `dir` for L metres (texture u), W wide (v); it droops
// and is folded a little along its stem (an umbrella shape, so it does not vanish edge-on). Normals blend toward
// "outward from the crown centre" so the crown is lit as one soft volume.
static void Card(TMesh& m, V3 base, V3 dir, float L, float W, float rise, float droop, float roll, float fold, int seg, float tex,
                 V3 crownC, float aoIn, float aoOut, float sway, float vC = 0.5f, float u0 = 0.015f)
{
    const V3 d = norm(dir);
    V3 side = cross(d, V3(0, 1, 0)); if (len(side) < 1e-3f) side = V3(1, 0, 0); side = norm(side);
    V3 up = cross(side, d);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const V3 s2 = side * cr + up * sr; up = norm(cross(s2, d)); side = s2;
    const uint16_t base0 = (uint16_t)m.v.size();
    for (int i = 0; i <= seg; ++i) {
        const float t = i / (float)seg;
        const V3 c = base + d * (L * t) + up * (L * (rise * t - droop * t * t));
        for (int j = 0; j < 3; ++j) {
            const float vv = j == 0 ? 0.f : j == 1 ? vC : 1.f;
            const float off = (vv - vC) * W;
            const V3 p = c + side * off - up * (std::fabs(off) * fold);
            V3 out = p - crownC; out.y *= 0.6f;
            V3 n = norm(up) * (up.y >= 0 ? 1.f : -1.f);
            n = norm(n * 0.35f + norm(out) * 0.65f);
            TPush(m, p, n, u0 + (0.985f - u0) * t, vv, tex, aoIn + (aoOut - aoIn) * t, sway * (0.3f + 0.7f * t));
        }
    }
    for (int i = 0; i < seg; ++i)
        for (int j = 0; j < 2; ++j) {
            const uint16_t a = base0 + i * 3 + j, b = a + 1, c = a + 3, e = c + 1;
            m.i.insert(m.i.end(), { a, c, b, b, c, e });
        }
}
// conifers: spruce (dense drooping whorls), larch (open, airy), pine (tall bare trunk, crown on top)
struct ConiferSpec { float H, rBase, crownLo, crownR, whorl, perWhorl, droop, rise, cardW; float bark, leaf; };
static TMesh MakeConifer(const ConiferSpec& c, int lod, uint32_t seed)
{
    TMesh m;
    mseed = seed;
    const int seg = lod == 0 ? 9 : lod == 1 ? 6 : 4;
    BarkTube(m, V3(0, -0.4f, 0), V3(0, c.H * 0.97f, 0), c.rBase, 0.03f, seg, c.bark, 1.1f, 0.55f, 0.85f, 0.f, 0.3f);
    if (lod == 0) {   // root flare
        for (int k = 0; k < 4; ++k) {
            const float a = k * 1.57f + 0.4f;
            BarkTube(m, V3(0, 0.55f, 0), V3(std::cos(a) * c.rBase * 2.6f, -0.12f, std::sin(a) * c.rBase * 2.6f), c.rBase * 0.55f, c.rBase * 0.15f, 5, c.bark, 1.1f, 0.5f, 0.45f, 0, 0);
        }
    }
    // every branch is a flat spray (seen from above / below) crossed with an upright one along the same stem (seen
    // from the side), so the crown looks full from every angle; the far levels have fewer, bigger branches
    const float step = c.whorl * (lod == 0 ? 1.f : lod == 1 ? 1.9f : 3.2f);
    const int per = std::max(3, (int)std::round(c.perWhorl * (lod == 0 ? 1.f : lod == 1 ? 0.8f : 0.7f)));
    const float scaleL = lod == 0 ? 1.f : lod == 1 ? 1.08f : 1.15f;
    const float wMul = lod == 0 ? 1.f : lod == 1 ? 1.35f : 1.9f;
    const int segs = lod == 0 ? 3 : lod == 1 ? 2 : 1;
    const V3 crownC(0, c.crownLo + (c.H - c.crownLo) * 0.4f, 0);
    float rot = mr() * 6.28f;
    for (float y = c.crownLo; y < c.H - 0.5f; y += step * (0.8f + 0.4f * mr())) {
        const float t = (y - c.crownLo) / (c.H - c.crownLo);
        const float R = c.crownR * std::pow(1.f - t, 0.85f) * (0.85f + 0.3f * mr()) + 0.35f;
        rot += 2.4f;   // golden angle between the whorls
        for (int k = 0; k < per; ++k) {
            const float a = rot + 6.283f * k / per + (mr() - 0.5f) * 0.6f;
            const V3 dir(std::cos(a), 0, std::sin(a));
            const float L = R * scaleL * (0.85f + 0.3f * mr());
            const float dro = c.droop * (1.f - 0.6f * t) * (0.8f + 0.4f * mr());
            const float ao0 = 0.18f + 0.35f * t, ao1 = 0.55f + 0.45f * t;
            const float W = L * 0.5f * c.cardW * wMul;
            Card(m, V3(0, y, 0) + dir * 0.05f, dir, L, W, c.rise, dro, (mr() - 0.5f) * 0.8f, 0.3f, segs, c.leaf, crownC, ao0, ao1, 1.f);
            if (lod < 2 || (k & 1) == 0)
                Card(m, V3(0, y, 0) + dir * 0.05f, dir, L * 0.95f, W * 0.8f, c.rise, dro, 1.571f + (mr() - 0.5f) * 0.5f, 0.1f, segs, c.leaf, crownC, ao0, ao1, 1.f);
        }
    }
    // leader: crossed upright sprays at the top
    for (int k = 0; k < (lod == 2 ? 1 : 2); ++k) {
        const float a = k * 1.571f + 0.3f;
        Card(m, V3(0, c.H - 1.6f, 0), V3(std::cos(a) * 0.08f, 1, std::sin(a) * 0.08f), 1.9f, 0.9f, 0.f, 0.f, 1.571f, 0.f, 2, c.leaf, crownC, 0.8f, 1.f, 1.f);
    }
    if (lod == 0 && c.crownLo > 4.f) {   // dead branch stubs on the bare trunk
        for (float y = 1.8f; y < c.crownLo; y += 0.9f + mr()) {
            const float a = mr() * 6.28f;
            BarkTube(m, V3(0, y, 0), V3(std::cos(a) * (0.5f + mr() * 0.6f), y - 0.15f + mr() * 0.3f, std::sin(a) * (0.5f + mr() * 0.6f)), 0.035f, 0.01f, 3, c.bark, 0.6f, 0.5f, 0.6f, 0, 0);
        }
    }
    return m;
}
// pine: Scots pine, crown of up-curved limbs with needle tufts at their ends
static TMesh MakePine(int lod, uint32_t seed = 4242u, float H = 19.f, float lift = 1.f)
{
    TMesh m;
    mseed = seed;
    const int seg = lod == 0 ? 9 : lod == 1 ? 6 : 4;
    BarkTube(m, V3(0, -0.4f, 0), V3(0, H * 0.96f, 0), 0.36f, 0.04f, seg, BK_PINE, 1.2f, 0.6f, 0.9f, 0.f, 0.3f);
    const float hs = H / 19.f, y0c = 9.5f * hs * lift;   // crown base (lift < 1: a lower, fuller crown)
    const V3 crownC(0, y0c + (H - 1.f - y0c) * 0.65f, 0);
    const int limbs = (lod == 0 ? 32 : lod == 1 ? 18 : 11) + (int)(mr() * 5.f);
    const float ga = 2.2f + 0.5f * mr();   // own spiral of limbs per variant
    for (int k = 0; k < limbs; ++k) {
        const float t = k / (float)(limbs - 1);
        const float y = y0c + (H - 1.f - y0c) * t + mr() * 0.6f, a = k * ga + mr() * 0.9f;
        const float L = (3.4f * (1.f - t) + 1.0f) * (0.7f + 0.6f * mr()) * (0.85f + 0.3f * (1.f - lift));
        const V3 dir = norm(V3(std::cos(a), 0.2f + 0.65f * t * mr() + 0.2f * t, std::sin(a)));
        const V3 tip = V3(0, y, 0) + dir * L;
        if (lod < 2) BarkTube(m, V3(0, y, 0), tip, 0.09f * (1.f - t * 0.5f), 0.03f, 4, BK_PINE, 0.6f, 0.6f, 0.85f, 0.3f, 0.6f);
        // needle tufts: only the needled end of the photo spray (u from 0.45), several crossed around the limb end
        const int cards = lod == 0 ? 10 : lod == 1 ? 6 : 3;
        for (int c = 0; c < cards; ++c) {
            const float b = a + (mr() - 0.5f) * 2.2f;
            const V3 d2 = norm(dir * 0.8f + V3(std::cos(b), 0.3f + 0.6f * mr(), std::sin(b)) * 0.7f);
            const float cl = (lod == 0 ? 2.6f : lod == 1 ? 3.1f : 3.8f) * (0.8f + 0.4f * mr());
            Card(m, tip - d2 * (cl * 0.45f), d2, cl, cl * 0.95f, 0.1f, 0.12f, mr() * 3.14f, 0.15f, lod == 2 ? 1 : 2, LF_PINE, crownC, 0.45f, 1.f, 1.f, 0.5f, 0.45f);
        }
    }
    Card(m, V3(0, H - 1.5f, 0), V3(0.05f, 1, 0), 2.2f, 1.9f, 0, 0, 1.57f, 0, 2, LF_PINE, crownC, 0.8f, 1.f, 1.f, 0.5f, 0.45f);
    if (lod == 0)
        for (float y = 2.f; y < y0c + 1.f; y += 1.0f + mr()) {
            const float a = mr() * 6.28f;
            BarkTube(m, V3(0, y, 0), V3(std::cos(a) * 0.6f, y - 0.1f, std::sin(a) * 0.6f), 0.035f, 0.01f, 3, BK_PINE, 0.6f, 0.5f, 0.6f, 0, 0);
        }
    return m;
}
// oak: short thick trunk, crooked limbs splitting twice, a broad round crown of photo leaf sprays at the limb ends
static void OakLimb(TMesh& m, V3 a, V3 dir, float L, float r, int depth, int lod, V3 crownC, std::vector<std::pair<V3, V3>>& ends)
{
    V3 b = a + dir * L;
    BarkTube(m, a, b, r, r * 0.68f, depth == 0 ? (lod == 0 ? 8 : 5) : (lod == 0 ? 6 : 4), BK_OAK, 1.2f, 0.45f, 0.65f, 0.05f * depth, 0.05f * (depth + 1));
    if (depth >= (lod == 0 ? 2 : 1)) { ends.push_back({ b, dir }); return; }
    const int n = depth == 0 ? 3 : 2 + (mr() < 0.5f);
    for (int k = 0; k < n; ++k) {
        const float az = std::atan2(dir.z, dir.x) + (k - (n - 1) * 0.5f) * 0.9f + (mr() - 0.5f) * 0.6f;
        const float el = 0.25f + 0.5f * mr() - depth * 0.15f;
        V3 d2 = norm(V3(std::cos(az), el, std::sin(az)));
        OakLimb(m, b, d2, L * (0.6f + 0.15f * mr()), r * 0.62f, depth + 1, lod, crownC, ends);
        if (depth == 1) ends.push_back({ b + d2 * (L * 0.3f), d2 });   // sprays along the limbs too
    }
}
// trunkH: height of the fork, spread: limb length, nLimb: main limbs, up: how upright the limbs grow (linden: tall, narrow)
static TMesh MakeOak(int lod, uint32_t seed = 9091u, float trunkH = 3.6f, float spread = 1.f, int nLimb = 4, float up = 0.9f, float rT = 0.62f)
{
    TMesh m;
    mseed = seed;
    const V3 crownC(0, trunkH + 4.9f * spread * (0.6f + 0.45f * up), 0);
    BarkTube(m, V3(0, -0.4f, 0), V3(0.15f, trunkH, 0.05f), rT, rT * 0.74f, lod == 0 ? 10 : 6, BK_OAK, 1.2f, 0.5f, 0.6f, 0, 0.02f);
    if (lod == 0)
        for (int k = 0; k < 5; ++k) {
            const float a = k * 1.26f + 0.2f;
            BarkTube(m, V3(0, 0.8f, 0), V3(std::cos(a) * 1.5f, -0.15f, std::sin(a) * 1.5f), 0.32f, 0.08f, 5, BK_OAK, 1.2f, 0.45f, 0.4f, 0, 0);
        }
    std::vector<std::pair<V3, V3>> ends;
    for (int k = 0; k < nLimb; ++k) {
        const float a = k * (6.283f / nLimb) * 1.05f + 0.3f + (mr() - 0.5f) * 0.9f;
        const float hh = trunkH - 0.3f + k * 0.35f * (0.6f + 0.8f * mr());
        OakLimb(m, V3(0.15f, hh, 0.05f), norm(V3(std::cos(a), up + 0.35f * mr(), std::sin(a))), (3.0f + 1.4f * mr()) * spread, rT * (0.42f + 0.12f * mr()), 0, lod, crownC, ends);
    }
    OakLimb(m, V3(0.15f, trunkH - 0.1f, 0.05f), norm(V3(0.1f + (mr() - 0.5f) * 0.3f, 1, -0.1f)), (3.0f + mr()) * spread * (0.8f + 0.5f * up), rT * 0.45f, 0, lod, crownC, ends);
    const int perEnd = lod == 0 ? 14 : lod == 1 ? 11 : 6;   // 0.12.6: fuller, bushier crowns
    const float cl = lod == 0 ? 2.9f : lod == 1 ? 3.6f : 4.8f;
    for (auto& e : ends) {
        for (int k = 0; k < perEnd; ++k) {
            V3 d = norm(e.second * 0.6f + V3(mr() - 0.5f, mr() * 0.9f - 0.3f, mr() - 0.5f) * 1.6f);
            V3 out = norm(e.first - crownC);
            const float ao = clampf(0.35f + 0.65f * (len(e.first - crownC) / 6.f), 0.3f, 1.f) * (0.75f + 0.25f * std::max(0.f, out.y));
            Card(m, e.first - d * (cl * 0.25f), d, cl * (0.8f + 0.4f * mr()), cl * 0.55f, 0.05f, 0.2f, (mr() - 0.5f) * 2.f, 0.12f, 2, LF_OAK, crownC, ao * 0.7f, ao, 1.f, 0.62f);
        }
    }
    return m;
}
// decimated scans (stump.zms / log.zms)
static TMesh LoadScan(const char* path, float tex)
{
    TMesh m;
    const std::vector<uint8_t> d = LoadAsset(path);
    if (d.size() < 12 || std::memcmp(d.data(), "ZMS1", 4)) { ZERR("%s: load failed", path); return m; }
    uint32_t nv, ni; std::memcpy(&nv, d.data() + 4, 4); std::memcpy(&ni, d.data() + 8, 4);
    if (d.size() < 12 + nv * 32 + ni * 2) return m;
    const float* f = (const float*)(d.data() + 12);
    for (uint32_t k = 0; k < nv; ++k, f += 8) {
        const float ao = clampf(0.55f + f[1] * 0.9f, 0.5f, 1.f);
        m.v.push_back({ { f[0], f[1], f[2] }, { f[3], f[4], f[5] }, { f[6], f[7] }, { tex, ao, 0, 0 } });
    }
    m.i.resize(ni); std::memcpy(m.i.data(), d.data() + 12 + nv * 32, ni * 2);
    return m;
}
// 0.12.6: bushes. A clump of thin stems from one root, leafy sprays (oak leaf / spruce needle photo cards) crowded
// into a rounded, a bit lopsided mound; the cards point outward and upward so the bush is full from every side.
static TMesh MakeBush(int lod, uint32_t seed, float R, float H, float leaf, float bark, int stems)
{
    TMesh m;
    mseed = seed;
    const V3 crownC(0, H * 0.45f, 0);
    const int nS = lod == 2 ? std::max(2, stems / 2) : stems;
    for (int k = 0; k < nS; ++k) {
        const float a = k * 2.4f + mr() * 0.8f, lean = 0.25f + 0.45f * mr();
        const V3 tip(std::cos(a) * R * lean, H * (0.6f + 0.35f * mr()), std::sin(a) * R * lean);
        if (lod < 2) BarkTube(m, V3(std::cos(a) * 0.05f, -0.1f, std::sin(a) * 0.05f), tip, 0.035f, 0.012f, 4, bark, 0.5f, 0.35f, 0.7f, 0, 0.3f);
    }
    const int cards = lod == 0 ? 52 : lod == 1 ? 28 : 12;
    const float cl0 = (lod == 0 ? 1.0f : lod == 1 ? 1.25f : 1.7f) * std::max(0.7f, R * 0.75f);
    const float squash = 0.8f + 0.4f * mr(), skew = (mr() - 0.5f) * 0.5f;
    for (int k = 0; k < cards; ++k) {
        // a point on the mound (upper half sphere, flattened), the spray grows out of it
        const float a = k * 2.399f + mr() * 0.6f, el = std::asin(std::min(1.f, mr() * 1.05f)) * 0.95f;
        const V3 d0(std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el));
        const float rr = R * (0.45f + 0.35f * mr());
        const V3 at(d0.x * rr * squash + skew * d0.y, H * 0.18f + d0.y * (H * 0.55f) * (0.7f + 0.3f * mr()), d0.z * rr / squash);
        const V3 dir = norm(V3(d0.x, d0.y * 0.8f + 0.35f, d0.z) + V3(mr() - 0.5f, 0, mr() - 0.5f) * 0.5f);
        const float cl = cl0 * (0.75f + 0.5f * mr());
        const float ao = clampf(0.35f + 0.65f * d0.y + 0.15f * (rr / R), 0.3f, 1.f);
        Card(m, at - dir * (cl * 0.3f), dir, cl, cl * 0.6f, 0.08f, 0.25f, (mr() - 0.5f) * 2.4f, 0.15f, lod == 2 ? 1 : 2, leaf, crownC, ao * 0.6f, ao, 1.f, 0.55f);
    }
    if (leaf == LF_OAK)   // m.w 0.3 on the leaves: a bush (turns red in autumn)
        for (TVtx& v : m.v) if (v.m[0] > 9.5f) v.m[3] = 0.3f;
    return m;
}
static TMesh MakeTree(int kind, int lod)
{
    // conifers: H, rBase, crownLo, crownR, whorl, perWhorl, droop, rise, cardW (0.12.6: fuller crowns, cardW 1.0 -> 1.15)
    static const ConiferSpec spruce{ 16.f, 0.34f, 0.9f, 3.0f, 0.42f, 6.f, 0.32f, 0.08f, 1.15f, (float)BK_SPRUCE, (float)LF_SPRUCE };
    static const ConiferSpec spruce2{ 21.f, 0.38f, 2.6f, 2.35f, 0.50f, 6.f, 0.42f, 0.04f, 1.1f, (float)BK_SPRUCE, (float)LF_SPRUCE };   // tall, narrow, hanging boughs
    static const ConiferSpec spruce3{ 8.5f, 0.20f, 0.25f, 2.7f, 0.34f, 6.f, 0.22f, 0.12f, 1.25f, (float)BK_SPRUCE, (float)LF_SPRUCE };  // young, bushy to the ground
    static const ConiferSpec larch{ 17.f, 0.32f, 3.2f, 2.6f, 0.62f, 5.f, 0.12f, 0.12f, 1.1f, (float)BK_SPRUCE, (float)LF_LARCH };
    static const ConiferSpec larch2{ 13.f, 0.28f, 1.8f, 3.3f, 0.55f, 5.f, 0.20f, 0.18f, 1.15f, (float)BK_SPRUCE, (float)LF_LARCH };   // shorter, broad
    switch (kind) {
    case SPRUCE: return MakeConifer(spruce, lod, 12345u);
    case SPRUCE2: return MakeConifer(spruce2, lod, 40961u);
    case SPRUCE3: return MakeConifer(spruce3, lod, 5150u);
    case LARCH: return MakeConifer(larch, lod, 777u);
    case LARCH2: return MakeConifer(larch2, lod, 31337u);
    case PINE: return MakePine(lod);
    case PINE2: return MakePine(lod, 90210u, 15.5f, 0.72f);
    case OAK: return MakeOak(lod);
    case OAK2: return MakeOak(lod, 2718u, 2.7f, 1.2f, 5, 0.55f, 0.7f);          // broad, low spreading oak
    case LINDEN: return MakeOak(lod, 1618u, 4.8f, 0.85f, 3, 1.6f, 0.42f);       // tall slender broadleaf, narrow crown
    case BUSH: return MakeBush(lod, 606u, 1.6f, 1.9f, LF_OAK, BK_OAK, 8);
    case BUSH2: return MakeBush(lod, 7331u, 2.3f, 2.9f, LF_OAK, BK_OAK, 10);    // big hazel-like shrub
    case JUNIPER: return MakeBush(lod, 4040u, 1.3f, 1.6f, LF_SPRUCE, BK_SPRUCE, 7);
    case STUMP: return LoadScan("trees/stump.zms", BK_STUMP);
    default: return LoadScan("trees/log.zms", BK_LOG);
    }
}

struct FlowerLook { V3 petal, centre; float h, petalL, petalW, cup; int petals, heads; int style; };   // style 0 cup, 1 spike, 2 tuft, 3 bell
static const FlowerLook kFl[kFlowerN] = {
    { { 0.86f, 0.10f, 0.07f }, { 0.10f, 0.08f, 0.05f }, 0.48f, 0.045f, 0.036f, 0.55f, 4, 3, 0 },   // corn / field poppy
    { { 0.98f, 0.86f, 0.26f }, { 0.55f, 0.60f, 0.22f }, 0.26f, 0.032f, 0.026f, 0.6f, 4, 4, 0 },    // arctic (yellow) poppy
    { { 0.95f, 0.52f, 0.64f }, { 0.96f, 0.82f, 0.30f }, 0.55f, 0.034f, 0.030f, 0.22f, 5, 5, 0 },   // wild (dog) rose bush
    { { 0.97f, 0.97f, 0.94f }, { 0.96f, 0.76f, 0.10f }, 0.42f, 0.040f, 0.0085f, 0.05f, 14, 4, 0 }, // ox-eye daisy / chamomile
    { { 1.00f, 0.84f, 0.08f }, { 0.90f, 0.70f, 0.10f }, 0.36f, 0.021f, 0.019f, 0.6f, 5, 5, 0 },    // buttercup
    { { 0.46f, 0.64f, 0.97f }, { 0.97f, 0.92f, 0.45f }, 0.24f, 0.012f, 0.010f, 0.1f, 5, 9, 0 },    // forget-me-not
    { { 0.86f, 0.26f, 0.62f }, { 0.86f, 0.26f, 0.62f }, 0.95f, 0.016f, 0.013f, 0.2f, 4, 2, 1 },    // fireweed
    { { 0.47f, 0.42f, 0.88f }, { 0.85f, 0.84f, 0.95f }, 0.62f, 0.015f, 0.013f, 0.4f, 3, 3, 1 },    // lupine
    { { 0.97f, 0.97f, 0.96f }, { 0.97f, 0.97f, 0.96f }, 0.46f, 0.0f, 0.0f, 0.f, 0, 6, 2 },         // cotton grass
    { { 0.52f, 0.52f, 0.92f }, { 0.52f, 0.52f, 0.92f }, 0.36f, 0.0f, 0.0f, 0.f, 0, 4, 3 },         // harebell
};
static void FlowerHead(props::Mesh& m, V3 c, const FlowerLook& f, float sc)
{
    const V3 up(0, 1, 0);
    const float a0 = mr() * 6.283f;
    for (int p = 0; p < f.petals; ++p) {
        const float a = a0 + p * 6.283f / f.petals;
        const V3 u(std::cos(a), 0, std::sin(a)), s(-std::sin(a), 0, std::cos(a));
        const float L = f.petalL * sc, W = f.petalW * sc;
        const V3 tip = c + u * L + up * (f.cup * L), mid = c + u * (L * 0.5f) + up * (f.cup * L * 0.35f);
        TriUp(m, c, mid + s * W, tip, f.petal, kTint);
        TriUp(m, c, tip, mid - s * W, f.petal, kTint);
    }
    // centre (a small pyramid)
    const float r = std::max(0.004f, f.petalL * sc * 0.22f);
    TriUp(m, c + V3(r, 0.002f, 0), c + V3(-r * 0.5f, 0.002f, r * 0.87f), c + V3(0, r * 0.9f, 0), f.centre, kTint);
    TriUp(m, c + V3(-r * 0.5f, 0.002f, r * 0.87f), c + V3(-r * 0.5f, 0.002f, -r * 0.87f), c + V3(0, r * 0.9f, 0), f.centre, kTint);
    TriUp(m, c + V3(-r * 0.5f, 0.002f, -r * 0.87f), c + V3(r, 0.002f, 0), c + V3(0, r * 0.9f, 0), f.centre, kTint);
}
static props::Mesh MakeFlower(int sp)
{
    props::Mesh m;
    mseed = 977u + sp * 7919u;
    const FlowerLook& f = kFl[sp];
    const V3 stem(0.30f, 0.46f, 0.16f), leaf(0.30f, 0.48f, 0.16f);
    for (int h = 0; h < f.heads; ++h) {
        const float ang = mr() * 6.283f, off = h ? 0.03f + mr() * 0.11f : 0.f;
        const V3 base(std::cos(ang) * off, 0, std::sin(ang) * off);
        const float H = f.h * (h ? 0.62f + mr() * 0.36f : 1.f);
        const V3 lean(std::cos(ang) * H * 0.12f + (mr() - 0.5f) * 0.05f, 0, std::sin(ang) * H * 0.12f + (mr() - 0.5f) * 0.05f);
        const V3 top = base + lean + V3(0, H, 0);
        Tube(m, base, top, f.style == 1 ? 0.006f : 0.0035f, 0.0025f, stem, stem, 0.05f, 3);
        // two leaves near the base
        for (int l = 0; l < 2; ++l) {
            const float la = ang + l * 3.1f + mr();
            const V3 d(std::cos(la), 0, std::sin(la)), s(-std::sin(la), 0, std::cos(la));
            const V3 b = base + V3(0, H * 0.08f, 0);
            const float LL = std::min(0.08f, H * 0.22f);
            TriUp(m, b + s * 0.01f, b - s * 0.01f, b + d * LL + V3(0, LL * 0.5f, 0), leaf, 0.08f);
        }
        if (sp == FL_ROSE)   // the rose is a small bush: extra leaves along the stem
            for (int l = 0; l < 5; ++l) {
                const float t = 0.3f + l * 0.12f, la = mr() * 6.283f;
                const V3 b = base + (top - base) * t, d(std::cos(la), 0, std::sin(la)), s(-std::sin(la), 0, std::cos(la));
                TriUp(m, b + s * 0.018f, b - s * 0.018f, b + d * 0.06f + V3(0, 0.015f, 0), leaf, 0.12f);
            }
        if (f.style == 0) FlowerHead(m, top, f, 1.f);
        else if (f.style == 1) {   // spike: small flowers along the top third of the stem, opening upward
            const int n = sp == FL_LUPINE ? 16 : 11;
            for (int k = 0; k < n; ++k) {
                const float t = 0.62f + 0.38f * k / (float)n;
                const V3 c = base + (top - base) * t;
                const float a = k * 2.4f;
                const V3 o(std::cos(a) * 0.014f, 0, std::sin(a) * 0.014f);
                FlowerHead(m, c + o * (1.2f - t), f, 1.15f - t * 0.6f);
            }
        } else if (f.style == 2) {   // cotton grass: a white fluffy tuft
            props::lathe(m, top, { { 0.001f, -0.01f }, { 0.018f, 0.0f }, { 0.024f, 0.022f }, { 0.016f, 0.042f }, { 0.001f, 0.05f } }, { f.petal }, kTint, 6);
        } else {   // harebell: the stem bends over, the bell hangs down
            const V3 hook = top + V3(std::cos(ang) * 0.03f, -0.012f, std::sin(ang) * 0.03f);
            Tube(m, top, hook, 0.0025f, 0.002f, stem, stem, 0.05f, 3);
            props::lathe(m, hook, { { 0.003f, 0.f }, { 0.012f, -0.006f }, { 0.016f, -0.02f }, { 0.024f, -0.03f } }, { f.petal }, kTint, 6);
        }
    }
    return m;
}
// ---- 0.12.7: photo flowers -----------------------------------------------------------------------------------------
// Real photographed flower heads, petals, leaves and stems (assets/trees/flowers.png, cut from Poly Haven CC0 plant
// scans by Game/tools/flowers/make_flower_atlas.py) on alpha-tested cards, built into 3D plants: stems as crossed
// cards, leaves bending out from the base, heads tilted toward the sky, spikes of petals for fireweed / lupine.
// Drawn with the tree program (photo foliage path, m.w = 2 marks flower cards: no leaf colouring / fall).
enum { FP_POPPY = 0, FP_ARCTIC, FP_ROSE, FP_DAISY, FP_BUTTER, FP_DANDE, FP_FORGET, FP_COTTON, FP_HAREBELL, FP_FIREWEED, FP_LUPINE,
       FP_LEAFJAG, FP_LEAFJAG2, FP_LEAFGAZ, FP_LEAFPERI, FP_LEAFSHRUB, FP_BLADE, FP_CLOVER, FP_STEM, FP_STEM2, FP_N };
static const float kFP[FP_N][5] = {   // u0 v0 u1 v1 (v0 = top of the photo), width / height
    { 0.0023f, 0.0049f, 0.1977f, 0.2451f, 1.016f },   // poppy
    { 0.2078f, 0.0029f, 0.3922f, 0.2471f, 0.944f },   // arctic
    { 0.4039f, 0.0029f, 0.5953f, 0.2471f, 0.980f },   // rose
    { 0.6023f, 0.0215f, 0.7977f, 0.2285f, 1.179f },   // daisy
    { 0.8070f, 0.0029f, 0.9930f, 0.2471f, 0.952f },   // butter
    { 0.0211f, 0.2529f, 0.1781f, 0.4971f, 0.804f },   // dande
    { 0.2039f, 0.2529f, 0.3953f, 0.4971f, 0.980f },   // forget
    { 0.4039f, 0.2529f, 0.5953f, 0.4971f, 0.980f },   // cotton
    { 0.6047f, 0.2529f, 0.7953f, 0.4971f, 0.976f },   // harebell
    { 0.8281f, 0.2529f, 0.9719f, 0.4971f, 0.736f },   // fireweed
    { 0.0281f, 0.5029f, 0.1719f, 0.7471f, 0.736f },   // lupine
    { 0.2617f, 0.5029f, 0.3375f, 0.7471f, 0.388f },   // leafJag
    { 0.4797f, 0.5029f, 0.5195f, 0.7471f, 0.204f },   // leafJag2
    { 0.6656f, 0.5029f, 0.7336f, 0.7471f, 0.348f },   // leafGaz
    { 0.8438f, 0.5029f, 0.9563f, 0.7471f, 0.576f },   // leafPeri
    { 0.0437f, 0.7529f, 0.1562f, 0.9971f, 0.576f },   // leafShrub
    { 0.2883f, 0.7529f, 0.3109f, 0.9971f, 0.116f },   // blade
    { 0.4023f, 0.7646f, 0.5977f, 0.9854f, 1.106f },   // clover
    { 0.6953f, 0.7529f, 0.7039f, 0.9971f, 0.044f },   // stem
    { 0.8828f, 0.7529f, 0.9164f, 0.9971f, 0.172f },   // stem2
};
static void FCard(TMesh& m, V3 b, V3 r, V3 u, int part, V3 n, float ao0, float ao1, float droop = 0.f, int rows = 1)
{
    // card from the bottom centre b: half width r, full height u; the top bends down by `droop` (metres, along -y)
    const float* q = kFP[part];
    const uint16_t base = (uint16_t)m.v.size();
    for (int k = 0; k <= rows; ++k) {
        const float t = (float)k / rows;
        const V3 c = b + u * t - V3(0, droop * t * t, 0);
        const float v = q[3] + (q[1] - q[3]) * t, ao = ao0 + (ao1 - ao0) * t;
        TPush(m, c - r, n, q[0], v, 10.f, ao, 0.f);
        TPush(m, c + r, n, q[2], v, 10.f, ao, 0.f);
    }
    for (int k = 0; k < rows; ++k) {
        const uint16_t a = base + k * 2;
        m.i.insert(m.i.end(), { a, (uint16_t)(a + 1), (uint16_t)(a + 2), (uint16_t)(a + 1), (uint16_t)(a + 3), (uint16_t)(a + 2) });
    }
}
// flat card centred at c, facing f (a flower head seen from the front), size = diameter
static void FHead(TMesh& m, V3 c, V3 f, float size, int part, float ao, float spin)
{
    f = norm(f);
    V3 e1 = norm(cross(f, std::fabs(f.y) < 0.95f ? V3(0, 1, 0) : V3(1, 0, 0))), e2 = cross(f, e1);
    const float cs = std::cos(spin), sn = std::sin(spin);
    const V3 a1 = e1 * cs + e2 * sn, a2 = e2 * cs - e1 * sn;
    const float asp = kFP[part][4];
    const V3 r = a1 * (size * 0.5f * std::min(1.f, asp)), u = a2 * (size / std::max(1.f, asp));
    FCard(m, c - u * 0.5f, r, u, part, norm(f + V3(0, 0.3f, 0)), ao, ao);
}
static void FStem(TMesh& m, V3 a, V3 b, float w, int part)
{
    const V3 ax = b - a, d = norm(ax);
    const V3 s1 = norm(cross(d, V3(0, 0, 1))) * (w * 0.5f), s2 = norm(cross(d, V3(1, 0, 0))) * (w * 0.5f);
    FCard(m, a, s1, ax, part, V3(0, 1, 0), 0.45f, 0.95f, 0.f, 2);
    FCard(m, a, s2, ax, part, V3(0, 1, 0), 0.45f, 0.95f, 0.f, 2);
}
static void FLeaf(TMesh& m, V3 b, float ang, float L, float rise, int part, float droop)
{
    const V3 d(std::cos(ang), 0, std::sin(ang)), s(-std::sin(ang), 0, std::cos(ang));
    const V3 u = norm(d * std::cos(rise) + V3(0, std::sin(rise), 0)) * L;
    const float W = L * kFP[part][4] * 0.5f;
    FCard(m, b, s * W, u, part, norm(V3(0, 1, 0) + d * 0.25f), 0.5f, 1.f, droop * L, 3);
}
struct PhotoFlower { int head, leaf, stem; float h, hs; int heads, style; };   // style 0 heads, 1 spike, 2 pompom, 3 bell, 4 bush
static const PhotoFlower kPF[kFlowerN] = {
    { FP_POPPY, FP_LEAFJAG, FP_STEM, 0.48f, 0.085f, 3, 0 },   // corn poppy
    { FP_ARCTIC, FP_BLADE, FP_STEM, 0.26f, 0.060f, 4, 0 },    // arctic (yellow) poppy
    { FP_ROSE, FP_LEAFPERI, FP_STEM2, 0.55f, 0.065f, 5, 4 },  // wild rose bush
    { FP_DAISY, FP_LEAFJAG2, FP_STEM, 0.42f, 0.070f, 4, 0 },  // ox-eye daisy
    { FP_BUTTER, FP_LEAFGAZ, FP_STEM, 0.36f, 0.042f, 5, 0 },  // buttercup / dandelion
    { FP_FORGET, FP_LEAFSHRUB, FP_STEM, 0.24f, 0.022f, 9, 0 },// forget-me-not
    { FP_FIREWEED, FP_LEAFJAG2, FP_STEM, 0.95f, 0.030f, 2, 1 },// fireweed
    { FP_LUPINE, FP_CLOVER, FP_STEM, 0.62f, 0.026f, 3, 1 },   // lupine
    { FP_COTTON, FP_BLADE, FP_STEM, 0.46f, 0.040f, 6, 2 },    // cotton grass
    { FP_HAREBELL, FP_BLADE, FP_STEM, 0.36f, 0.036f, 4, 3 },  // harebell
};
static TMesh MakePhotoFlower(int sp)
{
    TMesh m;
    mseed = 977u + sp * 7919u;
    const PhotoFlower& f = kPF[sp];
    // basal leaves
    const int nl = f.style == 2 || f.style == 3 ? 5 : f.leaf == FP_CLOVER ? 4 : 5;
    for (int l = 0; l < nl; ++l) {
        const float a = l * 2.39996f + mr() * 0.6f;
        const float L = f.leaf == FP_BLADE ? f.h * (0.45f + 0.3f * mr()) : f.leaf == FP_CLOVER ? 0.05f + 0.02f * mr() : std::min(0.16f, f.h * 0.38f) * (0.75f + 0.4f * mr());
        FLeaf(m, V3(std::cos(a) * 0.01f, 0.f, std::sin(a) * 0.01f), a, L, f.leaf == FP_BLADE ? 1.05f + 0.3f * mr() : 0.45f + 0.35f * mr(), f.leaf, f.leaf == FP_BLADE ? 0.35f : 0.25f);
    }
    for (int h = 0; h < f.heads; ++h) {
        const float ang = mr() * 6.283f, off = h ? 0.03f + mr() * 0.11f : 0.f;
        const V3 base(std::cos(ang) * off, 0, std::sin(ang) * off);
        const float H = f.h * (h ? 0.62f + mr() * 0.36f : 1.f);
        const V3 lean(std::cos(ang) * H * 0.12f + (mr() - 0.5f) * 0.05f, 0, std::sin(ang) * H * 0.12f + (mr() - 0.5f) * 0.05f);
        const V3 top = base + lean + V3(0, H, 0);
        FStem(m, base, top, f.style == 1 ? 0.010f : 0.007f, f.stem);
        if (f.style == 4 || f.style == 1)   // leaves along the stem (rose bush, fireweed, lupine)
            for (int l = 0; l < (f.style == 4 ? 5 : 3); ++l) {
                const float t = 0.25f + l * (f.style == 4 ? 0.12f : 0.14f);
                FLeaf(m, base + (top - base) * t, mr() * 6.283f, f.style == 4 ? 0.055f : 0.07f, 0.35f + 0.3f * mr(), f.leaf, 0.2f);
            }
        const V3 face = norm(V3(0, 1, 0) + lean * (2.f / std::max(H, 0.05f)) + V3(mr() - 0.5f, 0, mr() - 0.5f) * 0.9f);
        if (f.style == 0 || f.style == 4) {
            int part = f.head;
            if (sp == FL_BUTTERCUP - FL_POPPY && mr() < 0.4f) part = FP_DANDE;
            const float sz = f.hs * (0.85f + 0.3f * mr());
            if (sp == FL_FORGETMENOT - FL_POPPY)   // forget-me-not: a little cluster of tiny flowers
                for (int k = 0; k < 4; ++k) { const float a = k * 1.7f + mr(); FHead(m, top + V3(std::cos(a), 0.4f, std::sin(a)) * (k ? 0.016f : 0.f), face, sz, part, 1.f, mr() * 6.283f); }
            else FHead(m, top, face, sz, part, 1.f, mr() * 6.283f);
        } else if (f.style == 1) {   // spike: photo petals around the top third of the stem, opening up and out
            const int n = sp == FL_LUPINE - FL_POPPY ? 22 : 16;
            for (int k = 0; k < n; ++k) {
                const float t = 0.6f + 0.4f * k / (float)n, a = k * 2.39996f;
                const V3 c = base + (top - base) * t;
                const V3 o(std::cos(a), 0, std::sin(a));
                const float sz = f.hs * (1.2f - 0.6f * (t - 0.6f) / 0.4f);
                const V3 up = norm(o * 0.65f + V3(0, 0.8f, 0)) * sz, r = V3(-o.z, 0, o.x) * (sz * kFP[f.head][4] * 0.5f);
                FCard(m, c, r, up, f.head, norm(o + V3(0, 0.6f, 0)), 0.85f, 1.f);
            }
        } else if (f.style == 2) {   // cotton grass: a fluffy white tuft (crossed cards + one from above)
            const float sz = f.hs * (0.85f + 0.3f * mr());
            for (int k = 0; k < 2; ++k) { const float a = ang + k * 1.5708f; FHead(m, top, V3(std::cos(a), 0, std::sin(a)), sz, f.head, 1.f, mr()); }
            FHead(m, top, V3(0, 1, 0), sz * 0.9f, f.head, 1.f, mr() * 6.283f);
        } else {   // harebell: the stem bends over, the bell hangs facing down and out
            const V3 o(std::cos(ang), 0, std::sin(ang));
            const V3 hook = top + o * 0.03f - V3(0, 0.012f, 0);
            FStem(m, top, hook, 0.005f, f.stem);
            FHead(m, hook - V3(0, f.hs * 0.2f, 0), norm(o * 0.8f - V3(0, 0.6f, 0)), f.hs, f.head, 0.9f, mr() * 6.283f);
        }
    }
    for (TVtx& v : m.v) v.m[3] = 2.f;   // flower card (photo colours kept, no leaf fall)
    return m;
}

static void CoralBranch(props::Mesh& m, V3 a, V3 dir, float L, float r, int depth, bool flat)
{
    const V3 b = a + dir * L;
    Tube(m, a, b, r, r * 0.72f, V3(0.85f, 0.85f, 0.85f), V3(1, 1, 1), kTint, flat ? 3 : 5);
    if (depth == 0) { props::lathe(m, b, { { r * 0.72f, 0.f }, { r * 0.9f, r * 0.6f }, { 0.001f, r * 1.4f } }, { V3(1, 1, 1) }, kTint, 4); return; }
    const int n = flat ? 2 : 2 + (mr() < 0.5f);
    for (int k = 0; k < n; ++k) {
        V3 d;
        if (flat) { const float a2 = std::atan2(dir.y, dir.x) + (k ? 0.45f : -0.45f) + (mr() - 0.5f) * 0.3f; d = V3(std::cos(a2), std::sin(a2), (mr() - 0.5f) * 0.08f); }
        else { const float az = mr() * 6.283f, tilt = 0.35f + mr() * 0.4f; d = norm(dir * std::cos(tilt) + norm(V3(std::cos(az), 0.f, std::sin(az))) * std::sin(tilt)); if (d.y < 0.15f) d.y = 0.15f; d = norm(d); }
        CoralBranch(m, b, d, L * (0.7f + mr() * 0.15f), r * 0.72f, depth - 1, flat);
    }
}
static props::Mesh MakeCoral(int k)
{
    props::Mesh m;
    mseed = 4111u + k * 104729u;
    if (k == 0) {   // staghorn: a bush of branching antlers
        for (int s = 0; s < 4; ++s) { const float a = s * 1.57f + mr(); CoralBranch(m, V3(std::cos(a) * 0.08f, 0, std::sin(a) * 0.08f), norm(V3(std::cos(a) * 0.4f, 1.f, std::sin(a) * 0.4f)), 0.22f, 0.035f, 3, false); }
    } else if (k == 1) {   // sea fan: a flat lattice of thin branches in one plane
        for (int s = 0; s < 3; ++s) CoralBranch(m, V3((s - 1) * 0.04f, 0, 0), norm(V3((s - 1) * 0.5f, 1.f, 0)), 0.2f, 0.016f, 5, true);
    } else if (k == 2) {   // brain coral: a dome with meandering grooves
        const size_t from = m.v.size();
        std::vector<std::pair<float, float>> prof; std::vector<V3> cols;
        for (int i = 0; i <= 8; ++i) { const float a = i / 8.f * 1.5708f; prof.push_back({ std::cos(a) * 0.45f + 0.001f, std::sin(a) * 0.36f - 0.04f }); cols.push_back(i & 1 ? V3(0.78f, 0.78f, 0.76f) : V3(1, 1, 1)); }
        props::lathe(m, V3(), prof, cols, kTint, 16);
        for (size_t q = from; q < m.v.size(); ++q) { float* p = m.v[q].p; const float g = 1.f + 0.05f * std::sin(p[0] * 38.f + std::sin(p[2] * 25.f) * 2.f); p[0] *= g; p[2] *= g; p[1] *= g; }
    } else {   // tube sponges / soft corals: open tubes of different heights
        for (int s = 0; s < 6; ++s) {
            const float a = mr() * 6.283f, o = s ? 0.05f + mr() * 0.12f : 0.f, h = 0.18f + mr() * 0.32f, r = 0.03f + mr() * 0.025f;
            props::lathe(m, V3(std::cos(a) * o, 0, std::sin(a) * o), { { r * 0.8f, 0.f }, { r, h * 0.5f }, { r * 1.25f, h }, { r * 0.9f, h * 0.97f }, { r * 0.5f, h * 0.7f } },
                         { V3(0.8f, 0.8f, 0.8f), V3(0.92f, 0.92f, 0.92f), V3(1, 1, 1), V3(0.55f, 0.55f, 0.55f), V3(0.35f, 0.35f, 0.35f) }, kTint, 8);
        }
    }
    return m;
}

struct GpuMesh { GLuint vbo = 0, ibo = 0; GLsizei n = 0; };
static GpuMesh mesh[KIND_N];
static GLuint vao = 0, prog = 0;

// ---- placement ---------------------------------------------------------------------------------------------------
enum LayerId { L_TREE = 0, L_FLOWER, L_ROCK, L_CORAL, LAYER_N };
struct Tile { int tx, tz; GLuint vbo = 0; int first[KIND_N] = {}, count[KIND_N] = {}; int sub[kTreeKinds][17] = {}; V3 center; float radius = 0; std::vector<Inst> cpu; };   // sub: tree instances per 32 m cell (4 x 4)
struct Layer { float size, radius; int kLo, kHi; std::unordered_map<int64_t, Tile> tiles; };
static Layer layers[LAYER_N] = {
    { 128.f, 1000.f, SPRUCE, JUNIPER + 1, {} },
    { 24.f, 62.f, FL_POPPY, FL_HAREBELL + 1, {} },
    { 64.f, 380.f, ROCK, ROCK_LAST + 1, {} },
    { 32.f, 90.f, CO_BRANCH, CO_TUBE + 1, {} },
};
static float qualityMul = 1.f;

struct Rng { uint32_t s; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xffffff) / 16777216.f; } };
static Inst MakeInst(float x, float y, float z, float s, float yaw, float sway, float squash, V3 tint, float gloss)
{
    return Inst{ { x, y, z, s }, { yaw, sway, squash, gloss }, { tint.x, tint.y, tint.z, gloss } };   // b.w: tree kind (collisions)
}
static V3 Mix3(V3 a, V3 b, float t) { return a + (b - a) * t; }

// forest density 0..1 at a spot (also used to keep flowers out of the woods)
static float ForestAt(float x, float z, float h, float slope)
{
    if (h < 2.5f) return 0.f;   // 0.12.0: altitudes follow the small world (x kLandV)
    const float tl = (230.f + 40.f * terrain::fbm(x * 0.0021f + 11.f, z * 0.0021f, 2)) * terrain::kLandV;   // tree line
    if (h > tl) return 0.f;
    const float rough = std::fabs(terrain::heightAt(x + 35.f, z) + terrain::heightAt(x - 35.f, z) + terrain::heightAt(x, z + 35.f) + terrain::heightAt(x, z - 35.f) - 4.f * h) * 0.03f;
    float f = smooth01((slope - 0.07f) / 0.16f) * 0.9f + smooth01(rough - 0.25f) * 0.5f + smooth01((h - 11.f) / 14.f) * 0.35f;
    // groves now and then on the flat fields
    f = std::max(f, smooth01((terrain::fbm(x * 0.006f - 4.f, z * 0.006f + 9.f, 3) - 0.30f) / 0.12f) * 0.75f);
    // clearings and forest edges
    f *= smooth01((terrain::fbm(x * 0.0032f + 2.f, z * 0.0032f - 5.f, 3) + 0.32f) / 0.38f);
    f *= 1.f - smooth01((slope - 0.85f) / 0.3f);          // bare cliffs
    f *= smooth01((tl - h) / 6.4f) * smooth01((h - 2.5f) / 3.f);
    return clampf(f, 0.f, 1.f);
}
static float SlopeAt(float x, float z, float h0, float& h)
{
    h = h0;
    const float e = 3.f;
    const float sx = (terrain::heightAt(x + e, z) - terrain::heightAt(x - e, z)) / (2 * e), sz = (terrain::heightAt(x, z + e) - terrain::heightAt(x, z - e)) / (2 * e);
    return std::sqrt(sx * sx + sz * sz);
}

static void BuildTile(int L, Tile& t)
{
    const Layer& ly = layers[L];
    const float S = ly.size, ox = t.tx * S, oz = t.tz * S;
    std::vector<Inst> by[KIND_N];
    Rng r{ (uint32_t)t.tx * 73856093u ^ (uint32_t)t.tz * 19349663u ^ (uint32_t)(L + 1) * 83492791u ^ 0x2545F491u };
    r(); r();
    auto tile = [&](float step, auto&& fn) {
        const int n = (int)(S / step);
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) fn(ox + (i + r()) * step, oz + (j + r()) * step);
    };
    if (L == L_TREE) {
        tile(6.5f, [&](float x, float z) {
            const float pr = r(), h0 = terrain::heightAt(x, z);
            if (h0 < 2.2f || h0 > 48.f) return;
            float h; const float s = SlopeAt(x, z, h0, h);
            const float f = ForestAt(x, z, h, s) * 0.52f;   // 0.11.0: lighter forests (was 0.85)
            // oak groves on the low, gentle ground (the groves of the flat fields), single oaks out on the meadows
            const float grove = smooth01((terrain::fbm(x * 0.006f - 4.f, z * 0.006f + 9.f, 3) - 0.30f) / 0.12f) * smooth01((22.f - h) / 5.f) * (1.f - smooth01((s - 0.12f) / 0.1f));
            const float rd = RiverDist(x, z);
            // trees are seen from far away, where the terrain is drawn with coarser triangles: never above those
            // (no floating trunks on distant hills), and at least as low as the near-ground under the trunk
            const float yNear = terrain::groundUnder(x, z, 0.45f);
            const float y0 = std::min({ yNear, terrain::groundAtStride(x, z, 2) + 0.05f, terrain::groundAtStride(x, z, 4) + 0.10f });
            auto bush = [&](float edge) {   // 0.12.6: shrubs along the forest edges, in the clearings, now and then on the meadows
                const float b = r();
                const int k = h > 30.f || (s > 0.25f && b < 0.6f) ? JUNIPER : b < 0.45f ? BUSH : b < 0.75f ? BUSH2 : JUNIPER;
                const float sc = (0.7f + 0.6f * r()) * (k == JUNIPER ? 0.9f : 1.f) * (0.8f + 0.3f * edge);
                const V3 tint = k == JUNIPER ? V3(0.85f + 0.1f * r(), 0.95f, 0.9f) : Mix3(V3(0.95f, 1.0f, 0.85f), V3(1.05f, 0.95f, 0.8f), r());
                by[k].push_back(MakeInst(x + (r() - 0.5f) * 2.f, y0 - 0.12f, z + (r() - 0.5f) * 2.f, sc, r() * 6.283f, 0.f, 0.8f + 0.4f * r(), tint, (float)k));
            };
            if (pr >= f) {
                if (h < 21.f && s < 0.1f && rd > 6.f && pr > 0.994f && ForestAt(x, z, h, s) < 0.2f) {
                    const float q = r(), sc = 0.85f + 0.35f * r();
                    const int k = q < 0.45f ? OAK : q < 0.8f ? OAK2 : LINDEN;
                    by[k].push_back(MakeInst(x, y0 - 0.2f, z, sc, r() * 6.283f, 0.00012f, 0.92f + 0.16f * r(), V3(0.95f + 0.1f * r(), 1.f, 0.9f + 0.1f * r()), (float)k));
                    return;
                }
                // bushes: thick where the wood thins out (forest edge), a few out in the open
                const float edge = clampf(f / 0.52f, 0.f, 1.f);
                if (rd > 5.f && s < 0.45f && h < 40.f && pr < f + 0.10f * smooth01(edge / 0.15f) + 0.012f) bush(edge);
                return;
            }
            if (rd < 7.f) return;
            const float tl = (230.f + 40.f * terrain::fbm(x * 0.0021f + 11.f, z * 0.0021f, 2)) * terrain::kLandV;
            const float sc = (0.55f + 0.7f * r()) * (0.55f + 0.45f * smooth01((tl - h) / 70.f));   // stunted near the tree line
            const float u = r();
            if (u < 0.03f) { by[STUMP].push_back(MakeInst(x, std::min(y0, terrain::groundUnder(x, z, 0.5f)) - 0.06f, z, 0.75f + 0.5f * r(), r() * 6.283f, 0.f, 0.8f + 0.4f * r(), V3(1, 1, 1), STUMP)); return; }
            if (u > 0.065f && u < 0.135f) { bush(1.f); return; }   // undergrowth under the trees
            if (u < 0.065f) {   // a fallen log: both ends on the ground (lowest point along its whole length)
                if (s < 0.22f) {
                    const float lsc = 1.9f + 0.8f * r(), rot = r() * 6.283f;
                    float ly = y0;
                    for (int q = -3; q <= 3; ++q) {
                        const float d = (float)q / 3.f * lsc * 0.9f;
                        ly = std::min({ ly, terrain::groundUnder(x + std::sin(rot) * d, z + std::cos(rot) * d, 0.15f * lsc),
                                        terrain::groundUnder(x + std::cos(rot) * d, z - std::sin(rot) * d, 0.15f * lsc) });   // either mesh axis
                    }
                    by[LOG].push_back(MakeInst(x, ly - 0.06f, z, lsc, rot, 0.f, 1.f, V3(1, 1, 1), LOG));
                }
                return;
            }
            if (grove > 0.5f && r() < 0.75f) {
                const float q = r(); const int k = q < 0.4f ? OAK : q < 0.7f ? OAK2 : LINDEN;
                by[k].push_back(MakeInst(x, y0 - 0.2f, z, 0.75f + 0.4f * r(), r() * 6.283f, 0.00012f, 0.9f + 0.2f * r(), V3(0.92f + 0.12f * r(), 1.f, 0.88f + 0.12f * r()), (float)k));
                return;
            }
            const float larchP = 0.07f + 0.25f * smooth01((terrain::fbm(x * 0.004f + 30.f, z * 0.004f, 2) - 0.2f) / 0.25f);
            const float pineP = 0.12f * smooth01((27.f - h) / 9.6f) * (1.f - smooth01((s - 0.3f) / 0.2f)) + 0.08f * smooth01((terrain::fbm(x * 0.005f - 17.f, z * 0.005f + 3.f, 2) - 0.25f) / 0.2f);
            const float v = r();
            const float y = y0 - 0.15f;
            const float w = r();   // 0.12.6: which shape of the kind (own branching, height, crown)
            if (v < larchP) {
                const int k = w < 0.5f ? LARCH : LARCH2;
                by[k].push_back(MakeInst(x, y, z, sc, r() * 6.283f, 0.0004f, 0.95f + r() * 0.15f, Mix3(V3(1.0f, 0.95f, 0.85f), V3(0.8f, 1.0f, 0.75f), r() * r()), (float)k));
            } else if (v < larchP + pineP) {
                const int k = w < 0.5f ? PINE : PINE2;
                by[k].push_back(MakeInst(x, y, z, sc * 0.95f, r() * 6.283f, 0.00025f, 0.9f + r() * 0.2f, Mix3(V3(0.95f, 1.0f, 0.9f), V3(1.05f, 1.0f, 0.85f), r()), (float)k));
            } else {
                const float g = 0.85f + 0.3f * r();
                const int k = w < 0.42f ? SPRUCE : w < 0.72f ? SPRUCE2 : SPRUCE3;
                by[k].push_back(MakeInst(x, y, z, k == SPRUCE3 ? sc * (0.7f + 0.5f * r()) : sc, r() * 6.283f, 0.0003f, 0.85f + r() * 0.3f, r() < 0.25f ? V3(0.8f * g, 0.95f * g, 0.95f * g) : V3(g, g, g * 0.95f), (float)k));
            }
        });
        // group the instances of each kind by 32 m cell, so the detail level can be picked per cell
        for (int k = 0; k < kTreeKinds; ++k) {
            for (Inst& i : by[k]) {   // c.w: a random number per tree (its own autumn colour, when it drops its leaves)
                uint32_t hsh = (uint32_t)(int32_t)std::floor(i.a[0] * 7.f) * 2654435761u ^ (uint32_t)(int32_t)std::floor(i.a[2] * 7.f) * 2246822519u;
                hsh ^= hsh >> 15; hsh *= 2246822519u; hsh ^= hsh >> 13;
                i.c[3] = (hsh & 0xffff) / 65535.f;
            }
            auto cellOf = [&](const Inst& i) { return std::clamp((int)((i.a[0] - ox) / 32.f), 0, 3) + 4 * std::clamp((int)((i.a[2] - oz) / 32.f), 0, 3); };
            std::stable_sort(by[k].begin(), by[k].end(), [&](const Inst& p, const Inst& q) { return cellOf(p) < cellOf(q); });
            int n = 0;
            for (int c = 0; c < 16; ++c) { t.sub[k][c] = n; while (n < (int)by[k].size() && cellOf(by[k][n]) == c) ++n; }
            t.sub[k][16] = n;
        }
    } else if (L == L_FLOWER) {
        tile(0.7f / std::sqrt(qualityMul), [&](float x, float z) {
            const float pr = r();
            const float patch = terrain::fbm(x * 0.022f + 5.f, z * 0.022f - 7.f, 3);
            const float dens = (smooth01((patch + 0.1f) / 0.35f) * 0.7f + 0.05f) * 0.55f;   // 0.11.0: fewer flowers
            if (pr >= dens) return;
            const float h0 = terrain::heightAt(x, z);
            if (h0 < 2.6f || h0 > 40.f) return;
            float h; const float s = SlopeAt(x, z, h0, h);
            if (s > 0.075f) return;                                    // flat fields only
            if (ForestAt(x, z, h, s) > 0.3f || RiverDist(x, z) < 6.f) return;
            // patches of one kind (cells of ~14 m), a quarter mixed in from the others
            const int cx = (int)std::floor(x / 14.f + 0.4f * terrain::vnoise(x * 0.05f, z * 0.05f)), cz = (int)std::floor(z / 14.f);
            int sp = (int)(terrain::hash2(cx * 7 + 3, cz * 13 - 1) * kFlowerN);
            if (r() < 0.25f) sp = (int)(r() * kFlowerN);
            sp = std::clamp(sp, 0, kFlowerN - 1);
            if (h > 26.f && r() < 0.6f) sp = r() < 0.5f ? FL_ARCTIC - FL_POPPY : FL_COTTON - FL_POPPY;   // high up: arctic poppy, cotton grass
            const float y = terrain::groundUnder(x, z, 0.12f) - 0.02f;
            const float v = 0.86f + 0.26f * r();
            by[FL_POPPY + sp].push_back(MakeInst(x, y, z, 1.45f + 0.6f * r(), r() * 6.283f, 0.12f, 1.f, V3(v, v, v), 0.08f));
        });
    } else if (L == L_ROCK) {
        tile(3.6f, [&](float x, float z) {
            const float pr = r();
            const float rd = RiverDist(x, z);
            float p = 0.f, smin = 0.5f, smax = 1.4f;
            if (rd < -3.f) { p = 0.16f; smin = 0.35f; smax = 1.9f; }       // in the river bed, breaking the surface
            else if (rd < 9.f) { p = 0.2f; smin = 0.3f; smax = 2.0f; }    // along the banks
            if (p == 0.f && pr > 0.03f) return;   // quick reject away from rivers
            const float h0 = terrain::heightAt(x, z);
            float h; const float s = SlopeAt(x, z, h0, h);
            if (p == 0.f) {
                if (h > 37.6f) { p = 0.03f; smin = 0.6f; smax = 2.2f; }                        // scree above the tree line
                else if (s > 0.35f && h > 3.2f) { p = 0.012f; smin = 0.8f; smax = 2.8f; }        // boulders on the slopes
                else if (h > 0.2f && h < 2.4f) { p = 0.004f; smin = 0.3f; smax = 1.2f; }         // beach stones
                else if (h < -1.f && h > -4.8f) { p = 0.004f; smin = 0.5f; smax = 1.8f; }        // sea floor
            }
            if (pr >= p) return;
            const float sc = smin + (smax - smin) * r() * r();
            float sc2 = sc;
            int var = std::min(11, (int)(r() * 12.f));   // stones / rocks (3 scans x 4 shapes)
            if (smax > 1.5f && r() < 0.22f) { var = 12 + std::min(3, (int)(r() * 4.f)); sc2 = sc * (1.6f + 0.9f * r()); }   // big boulders
            // 0.12.1: rocks lean with the slope (the shader shears them by the ground gradient, up to 75% of it) and sit
            // on the LOWEST ground under that tilted base (two rings of samples, full radius and half way in), so on
            // steep mountain sides no edge hangs in the air; very big boulders stay off the steepest faces
            static const float kRad[3] = { 0.66f, 0.52f, 0.52f };
            if (var >= 12 && s > 1.0f) { var = std::min(11, (int)(r() * 12.f)); sc2 = sc; }
            const RockType& rt = kRockT[var];
            const float R = kRad[var % 3] * sc2 * std::max(rt.sx, rt.sz);
            const float yc = terrain::groundAt(x, z);
            float gx = (terrain::groundAt(x + R, z) - terrain::groundAt(x - R, z)) / (2.f * R);
            float gz = (terrain::groundAt(x, z + R) - terrain::groundAt(x, z - R)) / (2.f * R);
            gx *= 0.75f; gz *= 0.75f;
            { const float gl = std::sqrt(gx * gx + gz * gz); if (gl > 0.95f) { gx *= 0.95f / gl; gz *= 0.95f / gl; } }
            const int qx = std::clamp((int)std::lround((gx * 0.5f + 0.5f) * 255.f), 0, 255), qz = std::clamp((int)std::lround((gz * 0.5f + 0.5f) * 255.f), 0, 255);
            gx = ((float)qx / 255.f - 0.5f) * 2.f; gz = ((float)qz / 255.f - 0.5f) * 2.f;   // exactly what the shader decodes
            float y = yc;
            for (int k = 0; k < 16; ++k) {
                const float a = (float)k * 0.392699f, ca = std::cos(a), sa = std::sin(a);
                for (float f : { 1.f, 0.55f }) {
                    const float dx = ca * R * f, dz = sa * R * f;
                    y = std::min(y, terrain::groundAt(x + dx, z + dz) - (gx * dx + gz * dz));   // base plane through (x, y, z)
                }
            }
            y -= sc2 * rt.sy * (0.05f + 0.03f * std::min(s, 1.f));
            const float tiltCode = 1000.f + (float)(qx * 256 + qz);
            const float g = 0.48f + 0.2f * r();
            V3 tint = V3(g, g * 0.98f, g * 0.95f);
            if (rd < 9.f || h < 2.5f) tint = tint * 0.72f;                                         // wet river stones are darker
            if (h > 1.6f && rd > 9.f && r() < 0.4f) tint = Mix3(tint, V3(0.36f, 0.42f, 0.24f), 0.35f); // mossy
            Inst in = MakeInst(x, y, z, sc2, r() * 6.283f, 0.f, 0.8f + 0.35f * r(), tint * 1.25f, rd < 9.f ? 0.35f : 0.08f);
            in.b[3] = (float)var; in.b[1] = tiltCode;
            by[ROCK + var].push_back(in);
        });
    } else if (L == L_CORAL) {
        tile(1.7f, [&](float x, float z) {
            const float pr = r();
            const float reef = terrain::fbm(x * 0.012f - 13.f, z * 0.012f + 4.f, 3);
            const float dens = smooth01((reef + 0.12f) / 0.3f) * 0.38f;
            if (pr >= dens) return;
            const float h = terrain::heightAt(x, z);
            if (h > -1.2f || h < -6.4f) return;
            if (RiverDist(x, z) < 30.f) return;
            static const V3 cols[8] = { { 0.95f, 0.45f, 0.55f }, { 0.97f, 0.56f, 0.22f }, { 0.62f, 0.36f, 0.82f }, { 0.96f, 0.86f, 0.30f },
                                        { 0.30f, 0.80f, 0.74f }, { 0.86f, 0.26f, 0.22f }, { 0.92f, 0.90f, 0.84f }, { 0.40f, 0.55f, 0.95f } };
            const int k = std::min(3, (int)(r() * 4.f));
            const V3 c = cols[std::min(7, (int)(r() * 8.f))] * (0.85f + 0.25f * r());
            const float sc = (k == 2 ? 0.6f : 0.8f) + 0.9f * r();
            by[CO_BRANCH + k].push_back(MakeInst(x, terrain::groundUnder(x, z, 0.3f * sc) - 0.03f, z, sc, r() * 6.283f, k == 1 || k == 3 ? 0.25f : 0.05f, 1.f, c, 0.2f));
        });
    }
    std::vector<Inst> all;
    float ymin = 1e9f, ymax = -1e9f;
    for (int k = ly.kLo; k < ly.kHi; ++k) {
        t.first[k] = (int)all.size(); t.count[k] = (int)by[k].size();
        for (const Inst& i : by[k]) { all.push_back(i); ymin = std::min(ymin, i.a[1]); ymax = std::max(ymax, i.a[1] + i.a[3] * (L == L_TREE ? 19.f : 1.6f)); }
    }
    if (all.empty()) { ymin = ymax = 0; }
    t.center = V3(ox + S * 0.5f, (ymin + ymax) * 0.5f, oz + S * 0.5f);
    t.radius = std::sqrt(S * S * 0.5f + (ymax - ymin) * (ymax - ymin) * 0.25f) + 4.f;
    if (!all.empty()) {
        glGenBuffers(1, &t.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
        glBufferData(GL_ARRAY_BUFFER, all.size() * sizeof(Inst), all.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
    if (L == L_TREE || L == L_ROCK || (L == L_FLOWER && keepFlowerCpu)) t.cpu = std::move(all);   // for the collisions (flowers: tests)
}

static float TileDistXZ(const Layer& ly, int tx, int tz, V3 p)
{
    const float x0 = tx * ly.size, z0 = tz * ly.size;
    const float dx = std::max({ x0 - p.x, 0.f, p.x - (x0 + ly.size) }), dz = std::max({ z0 - p.z, 0.f, p.z - (z0 + ly.size) });
    return std::sqrt(dx * dx + dz * dz);
}
static float LayerRadius(int L)
{
    const float r = layers[L].radius;
    if (L == L_TREE) return std::min(r * (0.6f + 0.4f * qualityMul), ViewDistance() * 0.95f);
    return r * (0.75f + 0.25f * qualityMul);
}
static void FreeAll()
{
    for (Layer& ly : layers) { for (auto& kv : ly.tiles) if (kv.second.vbo) glDeleteBuffers(1, &kv.second.vbo); ly.tiles.clear(); }
}
// quality: 0 low, 1 medium, 2 high (follows the grass setting)
static int curQ = -1;
static void Stream(V3 p, float budgetMs, int quality)
{
    if (!prog) return;
    if (quality != curQ) { curQ = quality; qualityMul = quality <= 0 ? 0.45f : quality == 1 ? 0.75f : 1.f; FreeAll(); }
    const double t0 = Now();
    for (int L = 0; L < LAYER_N; ++L) {
        Layer& ly = layers[L];
        const float R = LayerRadius(L);
        for (auto it = ly.tiles.begin(); it != ly.tiles.end();) {
            if (TileDistXZ(ly, it->second.tx, it->second.tz, p) > R + ly.size * 1.5f) { if (it->second.vbo) glDeleteBuffers(1, &it->second.vbo); it = ly.tiles.erase(it); }
            else ++it;
        }
        const int r = (int)std::ceil(R / ly.size) + 1;
        const int ptx = (int)std::floor(p.x / ly.size), ptz = (int)std::floor(p.z / ly.size);
        std::vector<std::pair<float, int64_t>> jobs;
        for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) {
            const int tx = ptx + dx, tz = ptz + dz;
            const float d = TileDistXZ(ly, tx, tz, p);
            if (d > R) continue;
            const int64_t key = CellKey(tx, tz);
            if (!ly.tiles.count(key)) jobs.push_back({ d, key });
        }
        std::sort(jobs.begin(), jobs.end());
        for (auto& j : jobs) {
            if (budgetMs >= 0 && (Now() - t0) * 1000.0 > budgetMs) return;
            Tile t; t.tx = (int)(j.second >> 32); t.tz = (int)(int32_t)(uint32_t)j.second;
            BuildTile(L, t);
            ly.tiles.emplace(j.second, std::move(t));
        }
    }
}

// ---- collisions: tree trunks and big rocks push the player out ----------------------------------------------------
static void Collide(V3& pos, float rad)
{
    for (int L : { (int)L_TREE, (int)L_ROCK }) {
        const Layer& ly = layers[L];
        const int tx = (int)std::floor(pos.x / ly.size), tz = (int)std::floor(pos.z / ly.size);
        for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
            auto it = ly.tiles.find(CellKey(tx + dx, tz + dz));
            if (it == ly.tiles.end()) continue;
            for (const Inst& i : it->second.cpu) {
                const int kind = (int)i.b[3];
                if (L == L_TREE && kind == LOG) {   // fallen log: push out of the capsule along its axis
                    if (pos.y > i.a[1] + 0.55f * i.a[3] * 0.28f + 0.4f) continue;
                    const float c = std::cos(i.b[0]), sn = std::sin(i.b[0]);
                    const float ax = c, az = -sn, half = 1.5f * i.a[3];
                    const float ex = pos.x - i.a[0], ez = pos.z - i.a[2];
                    const float tt = std::clamp(ex * ax + ez * az, -half, half);
                    const float qx = ex - ax * tt, qz = ez - az * tt, d2 = qx * qx + qz * qz, rr = 0.15f * i.a[3] + rad;
                    if (d2 < rr * rr && d2 > 1e-8f) { const float d = std::sqrt(d2), k = (rr - d) / d; pos.x += qx * k; pos.z += qz * k; }
                    continue;
                }
                if (L == L_ROCK) {   // scanned rock: a capsule along its long (local z) axis, up to its top
                    static const float kR[3] = { 0.66f, 0.50f, 0.49f }, kHalf[3] = { 0.30f, 0.48f, 0.49f }, kH[3] = { 1.09f, 0.90f, 0.45f };
                    const int ty = std::clamp(kind, 0, kRockN - 1), v = ty % 3;
                    const RockType& rt = kRockT[ty];
                    const float sc = i.a[3];
                    if (sc * i.b[2] * kH[v] * rt.sy < 0.18f) continue;                          // pebbles: step over them
                    if (pos.y > i.a[1] + sc * i.b[2] * kH[v] * rt.sy - 0.05f) continue;       // above its top
                    const float ax = std::sin(i.b[0]), az = std::cos(i.b[0]), half = kHalf[v] * sc * rt.sz;
                    const float ex = pos.x - i.a[0], ez = pos.z - i.a[2];
                    const float tt = std::clamp(ex * ax + ez * az, -half, half);
                    const float qx = ex - ax * tt, qz = ez - az * tt, d2 = qx * qx + qz * qz, rr = kR[v] * sc * rt.sx * 0.92f + rad;
                    if (d2 < rr * rr && d2 > 1e-8f) { const float d = std::sqrt(d2), k = (rr - d) / d; pos.x += qx * k; pos.z += qz * k; }
                    continue;
                }
                if (L == L_TREE && IsShrub(kind)) continue;   // walk through bushes
                const float rr = (kind == OAK || kind == OAK2 ? 0.55f : kind == STUMP ? 0.55f : kind == LINDEN ? 0.4f : kind == SPRUCE3 ? 0.22f : 0.3f) * i.a[3] + rad;
                const float ex = pos.x - i.a[0], ez = pos.z - i.a[2], d2 = ex * ex + ez * ez;
                if (d2 < rr * rr && d2 > 1e-8f) { const float d = std::sqrt(d2), k = (rr - d) / d; pos.x += ex * k; pos.z += ez * k; }
            }
        }
    }
}

// ---- GPU ----------------------------------------------------------------------------------------------------------
// texture array from a vertical strip of `layers` square-ish images; for cut-out foliage the mip maps keep the alpha
// coverage of the full size image (otherwise the branch cards thin out and vanish in the distance)
static GLuint LoadArray(const char* path, int layers, bool coverage)
{
    const std::vector<uint8_t> d = LoadAsset(TierPath(path));   // 0.12.0: from the texture quality folder
    if (d.empty()) { ZERR("%s: load failed", path); return 0; }
    int w, h, n;
    uint8_t* px = stbi_load_from_memory(d.data(), (int)d.size(), &w, &h, &n, 4);
    if (!px) { ZERR("%s: decode failed", path); return 0; }
    const int lh = h / layers;
    int levels = 1; while ((std::max(w, lh) >> levels) > 0) ++levels;
    GLuint t; glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D_ARRAY, t);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, w, lh, layers);
    std::vector<uint8_t> cur(px, px + (size_t)w * h * 4), nxt;
    stbi_image_free(px);
    std::vector<float> cov0(layers, 0.f);
    auto coverageOf = [&](const std::vector<uint8_t>& im, int W, int Hh, int L, float k) {
        size_t c = 0; const uint8_t* q = im.data() + (size_t)L * W * Hh * 4;
        for (int i = 0; i < W * Hh; ++i) c += q[i * 4 + 3] * k >= 107.f;   // the shader cuts at 0.42
        return c / (float)(W * Hh);
    };
    int cw = w, ch = lh;
    if (coverage) for (int L = 0; L < layers; ++L) cov0[L] = coverageOf(cur, cw, ch, L, 1.f);
    for (int lv = 0; lv < levels; ++lv) {
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, lv, 0, 0, 0, cw, ch, layers, GL_RGBA, GL_UNSIGNED_BYTE, cur.data());
        if (lv + 1 == levels) break;
        const int nw = std::max(1, cw / 2), nh = std::max(1, ch / 2);
        nxt.assign((size_t)nw * nh * layers * 4, 0);
        for (int L = 0; L < layers; ++L)
            for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x)
                for (int c = 0; c < 4; ++c) {
                    int sum = 0;
                    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                        const int sx = std::min(cw - 1, x * 2 + dx), sy = std::min(ch - 1, y * 2 + dy);
                        sum += cur[(((size_t)L * ch + sy) * cw + sx) * 4 + c];
                    }
                    nxt[(((size_t)L * nh + y) * nw + x) * 4 + c] = (uint8_t)((sum + 2) / 4);
                }
        if (coverage)
            for (int L = 0; L < layers; ++L) {
                float lo = 0.5f, hi = 6.f;
                for (int it = 0; it < 10; ++it) { const float m = (lo + hi) * 0.5f; (coverageOf(nxt, nw, nh, L, m) < cov0[L] ? lo : hi) = m; }
                uint8_t* q = nxt.data() + (size_t)L * nw * nh * 4;
                for (int i = 0; i < nw * nh; ++i) q[i * 4 + 3] = (uint8_t)std::min(255.f, q[i * 4 + 3] * hi);
            }
        cur.swap(nxt); cw = nw; ch = nh;
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, coverage ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, coverage ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    if (g.maxAniso > 1) glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.f, g.maxAniso));
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return t;
}
struct TreeGpu { GLuint vbo = 0, ibo = 0; GLsizei n = 0; };
static TreeGpu fmesh[kFlowerN];   // 0.12.7 photo flowers
static GLuint texFlower = 0;
static TreeGpu tmesh[kTreeKinds][kLods];
static GLuint shProg = 0, shTreeProg = 0;   // set while drawing into the world shadow map
static GLuint treeProg = 0, treeVao = 0, texLeaf = 0, texBark = 0, texBarkN = 0, texRock = 0, texRockN = 0;
static TreeGpu rmesh[kRockN][kLods];   // scanned rocks (drawn with the tree program, rock texture arrays)
static int treeTris = 0;
static float seasonU[3] = { 0, 0, 0 };   // 0.12.6: autumn, winter, spring (set with the light uniforms)
// 0.12.0: texture quality changed: the arrays are immutable storage, so they are made again at the new size
static GLuint LoadArray(const char* path, int layers, bool coverage);
static void ReloadTextures()
{
    if (!texLeaf && !texRock) return;
    GLuint* ts[6] = { &texLeaf, &texBark, &texBarkN, &texRock, &texRockN, &texFlower };
    for (GLuint* p : ts) if (*p) { glDeleteTextures(1, p); *p = 0; }
    texLeaf = LoadArray("trees/foliage.png", 4, true);
    texFlower = LoadArray("trees/flowers.png", 1, true);
    texBark = LoadArray("trees/bark.jpg", 5, false);
    texBarkN = LoadArray("trees/bark_n.jpg", 5, false);
    texRock = LoadArray("rocks/rocks.jpg", 3, false);
    texRockN = LoadArray("rocks/rocks_n.jpg", 3, false);
}
static void InitGpu(GLuint program, GLuint treeProgram)
{
    prog = program; treeProg = treeProgram;
    LoadRivers();
    glGenVertexArrays(1, &vao);
    glGenVertexArrays(1, &treeVao);
    texLeaf = LoadArray("trees/foliage.png", 4, true);
    texBark = LoadArray("trees/bark.jpg", 5, false);
    texBarkN = LoadArray("trees/bark_n.jpg", 5, false);
    for (int k = 0; k < kTreeKinds; ++k)
        for (int l = 0; l < kLods; ++l) {
            const TMesh m = (k == STUMP || k == LOG) && l > 0 ? TMesh() : MakeTree(k, l);
            TreeGpu& t = tmesh[k][l];
            if (m.v.empty()) { t = tmesh[k][0]; continue; }   // stumps / logs: one level
            glGenBuffers(1, &t.vbo); glGenBuffers(1, &t.ibo);
            glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
            glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(TVtx), m.v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, t.ibo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
            t.n = (GLsizei)m.i.size();
            ZLOG("tree %d lod %d: %d verts, %d tris", k, l, (int)m.v.size(), (int)m.i.size() / 3);
        }
    texFlower = LoadArray("trees/flowers.png", 1, true);
    for (int k = 0; k < kFlowerN; ++k) {
        const TMesh m = MakePhotoFlower(k);
        TreeGpu& t = fmesh[k];
        glGenBuffers(1, &t.vbo); glGenBuffers(1, &t.ibo);
        glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
        glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(TVtx), m.v.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, t.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
        t.n = (GLsizei)m.i.size();
        ZLOG("flower %d: %d verts, %d tris", k, (int)m.v.size(), (int)m.i.size() / 3);
    }
    texRock = LoadArray("rocks/rocks.jpg", 3, false);
    texRockN = LoadArray("rocks/rocks_n.jpg", 3, false);
    for (int k = 0; k < kRockN; ++k)
        for (int l = 0; l < kLods; ++l) {
            char fn[48]; std::snprintf(fn, sizeof fn, "rocks/rock%d_%d.zms", k % 3, l);
            TMesh m = LoadScan(fn, (float)(k % 3));
            const RockType& rt = kRockT[k];
            float ymax = 0.01f; for (const TVtx& v : m.v) ymax = std::max(ymax, v.p[1]);
            for (TVtx& v : m.v) {
                // sculpt: lumps / dents from position-based noise (seams share positions, so no cracks), then the
                // type's proportions; normals follow the inverse scale
                const float nx = v.p[0] * rt.freq + k * 3.7f, ny = v.p[1] * rt.freq - k * 1.3f, nz = v.p[2] * rt.freq + k * 2.1f;
                const float bump = rt.bump * (terrain::vnoise(nx + nz, ny) + 0.5f * terrain::vnoise(nx * 2.3f, nz * 2.3f + ny));
                for (int c = 0; c < 3; ++c) v.p[c] += v.n[c] * bump;
                v.p[0] *= rt.sx; v.p[1] *= rt.sy; v.p[2] *= rt.sz;
                V3 n(v.n[0] / rt.sx, v.n[1] / rt.sy, v.n[2] / rt.sz); n = norm(n);
                v.n[0] = n.x; v.n[1] = n.y; v.n[2] = n.z;
                const float hy = v.p[1] / (ymax * rt.sy);
                v.m[1] = clampf(0.6f + hy * 0.45f, 0.6f, 1.f);   // a little darker at the base
                // mud: caked on the lower part and in hollows, splashes higher up (w > 1 marks a rock for the shader)
                v.m[3] = 1.f + rt.mud * clampf(1.f - smooth01((hy - 0.05f) / 0.55f) + 0.25f * terrain::vnoise(nx * 3.f, nz * 3.f), 0.f, 1.f);
            }
            TreeGpu& t = rmesh[k][l];
            if (m.v.empty()) continue;
            glGenBuffers(1, &t.vbo); glGenBuffers(1, &t.ibo);
            glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
            glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(TVtx), m.v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, t.ibo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
            t.n = (GLsizei)m.i.size();
        }
    for (int k = CO_BRANCH; k < KIND_N; ++k) {   // corals (the flowers are photo cards since 0.12.7)
        props::Mesh m;
        if (k >= FL_POPPY && k <= FL_HAREBELL) m = MakeFlower(k - FL_POPPY);
        else m = MakeCoral(k - CO_BRANCH);
        glGenBuffers(1, &mesh[k].vbo); glGenBuffers(1, &mesh[k].ibo);
        glBindBuffer(GL_ARRAY_BUFFER, mesh[k].vbo);
        glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(props::Vtx), m.v.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh[k].ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
        mesh[k].n = (GLsizei)m.i.size();
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
static int lastDraws = 0, lastInst = 0;
// the program is bound and its light uniforms are set by the caller
static void Draw(V3 eye, const M4& vp, float time)
{
    if (!prog || !vao) return;
    const GLuint prog = shProg ? shProg : scatter::prog;
    glUniform1f(glGetUniformLocation(prog, "uTime"), time);
    glUniform3f(glGetUniformLocation(prog, "uEye"), eye.x, eye.y, eye.z);
    const GLint uFar = glGetUniformLocation(prog, "uFar");
    glBindVertexArray(vao);
    for (int a = 3; a <= 5; ++a) { glEnableVertexAttribArray(a); glVertexAttribDivisor(a, 1); }
    lastDraws = lastInst = 0;
    int boundMesh = -1;
    auto bindMesh = [&](int k) {
        if (boundMesh == k) return;
        boundMesh = k;
        glBindBuffer(GL_ARRAY_BUFFER, mesh[k].vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)24);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh[k].ibo);
    };
    const bool under = eye.y < terrain::kSeaLevel;
    for (int L = L_FLOWER; L < LAYER_N; ++L) {
        const Layer& ly = layers[L];
        const float R = LayerRadius(L);
        if (L == L_CORAL && eye.y > 60.f) continue;
        glUniform1f(uFar, R);
        if (L == L_ROCK || L == L_FLOWER) continue;   // drawn by DrawRocks / DrawFlowers
        if (L == L_FLOWER && (seasonU[1] > 0.5f || seasonU[0] > 0.75f)) continue;   // 0.12.6: no flowers in late autumn and winter
        for (int k = ly.kLo; k < ly.kHi; ++k) {
            for (const auto& kv : ly.tiles) {
                const Tile& t = kv.second;
                if (!t.vbo) continue;
                const float d = TileDistXZ(ly, t.tx, t.tz, eye);
                if (d > R || !SphereVisible(vp, t.center, t.radius)) continue;
                const int first = t.first[k], count = t.count[k];
                if (count <= 0) continue;
                if (L == L_CORAL && !under && d > 40.f) continue;   // seen from above the surface only close by
                bindMesh(k);
                glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
                const size_t o = (size_t)first * sizeof(Inst);
                glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o));
                glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 16));
                glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 32));
                glDrawElementsInstanced(GL_TRIANGLES, mesh[k].n, GL_UNSIGNED_SHORT, nullptr, count);
                ++lastDraws; lastInst += count;
            }
        }
    }
    for (int a = 3; a <= 5; ++a) { glVertexAttribDivisor(a, 0); glDisableVertexAttribArray(a); }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// trees: the tree program is bound and its light uniforms are set by the caller
static void DrawTrees(V3 eye, const M4& vp, float time, float wind)
{
    if (!treeProg || !treeVao || !texLeaf) return;
    const GLuint treeProg = shTreeProg ? shTreeProg : scatter::treeProg;
    glUniform1f(glGetUniformLocation(treeProg, "uTime"), time);
    glUniform1f(glGetUniformLocation(treeProg, "uWind"), wind);
    glUniform4f(glGetUniformLocation(treeProg, "uSeason"), seasonU[0], seasonU[1], seasonU[2], 0.f);
    glUniform3f(glGetUniformLocation(treeProg, "uEye"), eye.x, eye.y, eye.z);
    const Layer& ly = layers[L_TREE];
    const float R = LayerRadius(L_TREE);
    glUniform1f(glGetUniformLocation(treeProg, "uFar"), R);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, texLeaf);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, texBark);
    glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D_ARRAY, texBarkN);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(treeProg, "uLeaf"), 3);
    glUniform1i(glGetUniformLocation(treeProg, "uBark"), 4);
    glUniform1i(glGetUniformLocation(treeProg, "uBarkN"), 12);
    const float d0 = curQ <= 0 ? 28.f : curQ == 1 ? 42.f : 55.f, d1 = curQ <= 0 ? 120.f : curQ == 1 ? 160.f : 200.f;
    glBindVertexArray(treeVao);
    for (int a = 4; a <= 6; ++a) { glEnableVertexAttribArray(a); glVertexAttribDivisor(a, 1); }
    int bound = -1; treeTris = 0;
    auto draw = [&](const Tile& t, int k, int lod, int first, int count) {
        if (count <= 0) return;
        const TreeGpu& m = tmesh[k][lod];
        if (!m.n) return;
        const int id = k * kLods + lod;
        if (bound != id) {
            bound = id;
            glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)12);
            glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)24);
            glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)32);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
        }
        glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
        const size_t o = (size_t)first * sizeof(Inst);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o));
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 16));
        glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 32));
        glDrawElementsInstanced(GL_TRIANGLES, m.n, GL_UNSIGNED_SHORT, nullptr, count);
        ++lastDraws; lastInst += count; treeTris += m.n / 3 * count;
    };
    for (int k = 0; k < kTreeKinds; ++k) {
        if ((k == STUMP || k == LOG)) { /* close by only */ }
        for (const auto& kv : ly.tiles) {
            const Tile& t = kv.second;
            if (!t.vbo || t.count[k] <= 0) continue;
            const float d = TileDistXZ(ly, t.tx, t.tz, eye);
            if (d > R || !SphereVisible(vp, t.center, t.radius)) continue;
            if ((k == STUMP || k == LOG) && d > 110.f) continue;
            if (IsShrub(k) && d > 230.f) continue;
            if (d > d1 + 50.f) { draw(t, k, 2, t.first[k], t.count[k]); continue; }
            // per 32 m cell: near / mid / far model, consecutive cells with the same level in one draw
            int runLod = -1, runA = 0, runB = 0;
            for (int c = 0; c < 16; ++c) {
                const float cx = t.tx * ly.size + (c % 4) * 32.f + 16.f, cz = t.tz * ly.size + (c / 4) * 32.f + 16.f;
                const float dc = std::max(0.f, std::sqrt((cx - eye.x) * (cx - eye.x) + (cz - eye.z) * (cz - eye.z)) - 22.f);
                const int lod = dc < d0 ? 0 : dc < d1 ? 1 : 2;
                if (((k == STUMP || k == LOG) && dc > 90.f) || (IsShrub(k) && dc > 190.f)) { if (runLod >= 0) draw(t, k, runLod, t.first[k] + runA, runB - runA); runLod = -1; continue; }
                const int a = t.sub[k][c], b = t.sub[k][c + 1];
                if (lod != runLod) { if (runLod >= 0) draw(t, k, runLod, t.first[k] + runA, runB - runA); runLod = lod; runA = a; }
                runB = b;
            }
            if (runLod >= 0) draw(t, k, runLod, t.first[k] + runA, runB - runA);
        }
    }
    for (int a = 4; a <= 6; ++a) { glVertexAttribDivisor(a, 0); glDisableVertexAttribArray(a); }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// scanned rocks: the tree program with the rock texture arrays on the bark units (bound by the caller, after DrawTrees)
static int rockTris = 0;
static void DrawRocks(V3 eye, const M4& vp)
{
    if (!treeProg || !treeVao || !texRock || !rmesh[0][0].n) return;
    const GLuint treeProg = shTreeProg ? shTreeProg : scatter::treeProg;
    const Layer& ly = layers[L_ROCK];
    const float R = LayerRadius(L_ROCK);
    glUniform1f(glGetUniformLocation(treeProg, "uFar"), R);
    glUniform1f(glGetUniformLocation(treeProg, "uWind"), 0.f);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, texRock);
    glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D_ARRAY, texRockN);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(treeVao);
    for (int a = 4; a <= 6; ++a) { glEnableVertexAttribArray(a); glVertexAttribDivisor(a, 1); }
    int bound = -1; rockTris = 0;
    for (int v = 0; v < kRockN; ++v) {
        const int k = ROCK + v;
        for (const auto& kv : ly.tiles) {
            const Tile& t = kv.second;
            if (!t.vbo || t.count[k] <= 0) continue;
            const float d = TileDistXZ(ly, t.tx, t.tz, eye);
            if (d > R || !SphereVisible(vp, t.center, t.radius)) continue;
            const int lod = d < 30.f ? 0 : d < 110.f ? 1 : 2;
            const TreeGpu& m = rmesh[v][lod];
            if (!m.n) continue;
            const int id = v * kLods + lod;
            if (bound != id) {
                bound = id;
                glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)12);
                glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)24);
                glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)32);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
            }
            glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
            const size_t o = (size_t)t.first[k] * sizeof(Inst);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o));
            glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 16));
            glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 32));
            glDrawElementsInstanced(GL_TRIANGLES, m.n, GL_UNSIGNED_SHORT, nullptr, t.count[k]);
            ++lastDraws; lastInst += t.count[k]; rockTris += m.n / 3 * t.count[k];
        }
    }
    for (int a = 4; a <= 6; ++a) { glVertexAttribDivisor(a, 0); glDisableVertexAttribArray(a); }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// 0.12.7 photo flowers: the tree program with the flower photo atlas on the leaf unit (after DrawTrees / DrawRocks)
static void DrawFlowers(V3 eye, const M4& vp)
{
    if (!treeProg || !treeVao || !texFlower || !fmesh[0].n) return;
    if (seasonU[1] > 0.5f || seasonU[0] > 0.75f) return;   // no flowers in late autumn and winter
    const GLuint treeProg = shTreeProg ? shTreeProg : scatter::treeProg;
    const Layer& ly = layers[L_FLOWER];
    const float R = LayerRadius(L_FLOWER);
    glUniform1f(glGetUniformLocation(treeProg, "uFar"), R);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, texFlower);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(treeVao);
    for (int a = 4; a <= 6; ++a) { glEnableVertexAttribArray(a); glVertexAttribDivisor(a, 1); }
    for (int v = 0; v < kFlowerN; ++v) {
        const int k = FL_POPPY + v;
        const TreeGpu& m = fmesh[v];
        bool bound = false;
        for (const auto& kv : ly.tiles) {
            const Tile& t = kv.second;
            if (!t.vbo || t.count[k] <= 0) continue;
            const float d = TileDistXZ(ly, t.tx, t.tz, eye);
            if (d > R || !SphereVisible(vp, t.center, t.radius)) continue;
            if (!bound) {
                bound = true;
                glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
                glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)0);
                glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)12);
                glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)24);
                glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(TVtx), (void*)32);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
            }
            glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
            const size_t o = (size_t)t.first[k] * sizeof(Inst);
            glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o));
            glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 16));
            glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(Inst), (void*)(o + 32));
            glDrawElementsInstanced(GL_TRIANGLES, m.n, GL_UNSIGNED_SHORT, nullptr, t.count[k]);
            ++lastDraws; lastInst += t.count[k];
        }
    }
    for (int a = 4; a <= 6; ++a) { glVertexAttribDivisor(a, 0); glDisableVertexAttribArray(a); }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, texLeaf); glActiveTexture(GL_TEXTURE0);
}

} // namespace scatter
