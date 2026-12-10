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
    SPRUCE = 0, LARCH, TREE_FAR,
    FL_POPPY, FL_ARCTIC, FL_ROSE, FL_DAISY, FL_BUTTERCUP, FL_FORGETMENOT, FL_FIREWEED, FL_LUPINE, FL_COTTON, FL_HAREBELL,
    ROCK, CO_BRANCH, CO_FAN, CO_BRAIN, CO_TUBE, KIND_N
};
constexpr int kFlowerN = FL_HAREBELL - FL_POPPY + 1;

struct Inst { float a[4], b[4], c[4]; };   // (x y z scale) (yaw sway squashY 0) (tint rgb gloss)

// ---- rivers ------------------------------------------------------------------------------------------------------
struct RiverSeg { float ax, az, bx, bz, hw; };
static std::vector<RiverSeg> rsegs;
static std::unordered_map<int64_t, std::vector<int>> rcells;   // 128 m cells -> segments within reach
static int64_t CellKey(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }
static void LoadRivers()
{
    rsegs.clear(); rcells.clear();
    const std::vector<uint8_t> d = LoadAsset("map/rivers.txt");
    if (d.empty()) return;
    std::string s(d.begin(), d.end());
    const char* p = s.c_str(); char* e = nullptr;
    while (*p) {
        while (*p && *p != 'R') ++p;
        if (!*p) break;
        ++p;
        const float hw = std::strtof(p, &e); p = e;
        std::strtof(p, &e); p = e;   // bed depth (unused here)
        const int n = (int)std::strtol(p, &e, 10); p = e;
        float px = 0, pz = 0;
        for (int k = 0; k < n; ++k) {
            const float x = std::strtof(p, &e); p = e; const float z = std::strtof(p, &e); p = e;
            if (k) rsegs.push_back({ px, pz, x, z, hw });
            px = x; pz = z;
        }
    }
    for (int i = 0; i < (int)rsegs.size(); ++i) {
        const RiverSeg& r = rsegs[i];
        const float m = r.hw + 60.f;
        const int x0 = (int)std::floor((std::min(r.ax, r.bx) - m) / 128.f), x1 = (int)std::floor((std::max(r.ax, r.bx) + m) / 128.f);
        const int z0 = (int)std::floor((std::min(r.az, r.bz) - m) / 128.f), z1 = (int)std::floor((std::max(r.az, r.bz) + m) / 128.f);
        for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) rcells[CellKey(x, z)].push_back(i);
    }
    ZLOG("rivers: %d segments", (int)rsegs.size());
}
// distance to the nearest river bank (negative inside the water channel); 99 when no river is within ~60 m
static float RiverDist(float x, float z)
{
    auto it = rcells.find(CellKey((int)std::floor(x / 128.f), (int)std::floor(z / 128.f)));
    if (it == rcells.end()) return 99.f;
    float best = 99.f;
    for (int i : it->second) {
        const RiverSeg& r = rsegs[i];
        const float dx = r.bx - r.ax, dz = r.bz - r.az, l2 = dx * dx + dz * dz;
        const float t = l2 > 0 ? clampf(((x - r.ax) * dx + (z - r.az) * dz) / l2, 0.f, 1.f) : 0.f;
        const float ex = r.ax + dx * t - x, ez = r.az + dz * t - z;
        best = std::min(best, std::sqrt(ex * ex + ez * ez) - r.hw);
    }
    return best;
}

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
static props::Mesh MakeSpruce()   // ~14 m Norway / Siberian spruce: narrow spire of drooping branch tiers
{
    props::Mesh m;
    mseed = 12345u;
    const V3 bark(0.30f, 0.22f, 0.15f), barkD(0.20f, 0.15f, 0.11f);
    props::lathe(m, V3(), { { 0.30f, 0.f }, { 0.22f, 2.f }, { 0.12f, 8.f }, { 0.04f, 13.5f } }, { barkD, bark }, 0.05f, 7);
    const int N = 15;
    for (int k = 0; k < N; ++k) {
        const float t = k / (float)(N - 1);
        const float yb = 0.9f + t * 12.2f, R = 2.6f * std::pow(1.f - t, 0.9f) * (0.85f + 0.3f * mr()) + 0.3f, th = 1.45f - t * 0.55f;
        const size_t from = m.v.size();
        props::lathe(m, V3(), { { 0.12f, yb + th * 0.35f }, { R * 0.55f, yb - 0.05f }, { R, yb - 0.45f - R * 0.08f }, { R * 0.72f, yb + th * 0.05f }, { R * 0.32f, yb + th * 0.6f }, { 0.06f, yb + th * 1.3f } },
                     { V3(0.30f, 0.32f, 0.30f), V3(0.55f, 0.57f, 0.53f), V3(1.0f, 1.0f, 0.95f), V3(0.9f, 0.93f, 0.88f), V3(0.75f, 0.79f, 0.73f), V3(0.68f, 0.72f, 0.66f) }, kTint, 11);
        Jag(m, from, 0.26f + 0.08f * mr(), k * 1.7f + mr() * 3.f, 4 + (k % 3));
    }
    props::lathe(m, V3(), { { 0.30f, 13.0f }, { 0.12f, 14.0f }, { 0.01f, 14.9f } }, { V3(0.9f, 0.92f, 0.88f) }, kTint, 6);
    return m;
}
static props::Mesh MakeLarch()   // Siberian larch: taller bare trunk, open, airy tiers (golden in autumn)
{
    props::Mesh m;
    const V3 bark(0.36f, 0.25f, 0.17f);
    props::lathe(m, V3(), { { 0.28f, 0.f }, { 0.2f, 3.f }, { 0.1f, 10.f }, { 0.03f, 14.f } }, { bark }, 0.05f, 7);
    mseed = 777u;
    const int N = 11;
    for (int k = 0; k < N; ++k) {
        const float t = k / (float)(N - 1);
        const float yb = 2.6f + t * 10.4f, R = 2.1f * (1.f - t) * (0.7f + 0.5f * mr()) + 0.3f, th = 1.1f - t * 0.4f;
        const size_t from = m.v.size();
        props::lathe(m, V3(), { { 0.12f, yb + th * 0.3f }, { R, yb - 0.3f }, { R * 0.6f, yb + th * 0.3f }, { 0.06f, yb + th * 1.1f } },
                     { V3(0.45f, 0.45f, 0.43f), V3(1.f, 1.f, 0.96f), V3(0.85f, 0.85f, 0.8f), V3(0.7f, 0.7f, 0.66f) }, kTint, 9);
        Jag(m, from, 0.38f, k * 2.3f + mr() * 3.f, 3 + (k & 1));
    }
    props::lathe(m, V3(), { { 0.22f, 13.4f }, { 0.01f, 14.6f } }, { V3(0.9f, 0.9f, 0.86f) }, kTint, 6);
    return m;
}
static props::Mesh MakeTreeFar()   // silhouette for far tiles (~60 triangles)
{
    props::Mesh m;
    props::lathe(m, V3(), { { 0.3f, 0.f }, { 0.2f, 2.f } }, { V3(0.26f, 0.2f, 0.14f) }, 0.05f, 5);
    props::lathe(m, V3(), { { 0.1f, 1.5f }, { 2.8f, 1.8f }, { 1.5f, 5.5f }, { 1.9f, 5.8f }, { 0.8f, 9.8f }, { 1.0f, 10.0f }, { 0.04f, 14.6f } },
                 { V3(0.75f, 0.78f, 0.72f), V3(1.f, 1.f, 0.95f), V3(0.85f, 0.88f, 0.82f), V3(1.f, 1.f, 0.95f), V3(0.85f, 0.88f, 0.82f), V3(1.f, 1.f, 0.95f), V3(0.9f, 0.9f, 0.86f) }, kTint, 6);
    return m;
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
static props::Mesh MakeRock()   // displaced icosphere, flattened underside (sits on / in the ground)
{
    props::Mesh m;
    const float t = (1.f + std::sqrt(5.f)) * 0.5f;
    std::vector<V3> v = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t }, { 0, 1, t }, { 0, -1, -t }, { 0, 1, -t }, { t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
    std::vector<int> f = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
    for (auto& p : v) p = norm(p);
    for (int it = 0; it < 2; ++it) {
        std::vector<int> nf; std::map<std::pair<int, int>, int> mid;
        auto M = [&](int a, int b) { auto k = std::make_pair(std::min(a, b), std::max(a, b)); auto i = mid.find(k); if (i != mid.end()) return i->second;
                                     v.push_back(norm((v[a] + v[b]) * 0.5f)); return mid[k] = (int)v.size() - 1; };
        for (size_t k = 0; k < f.size(); k += 3) {
            const int a = f[k], b = f[k + 1], c = f[k + 2], ab = M(a, b), bc = M(b, c), ca = M(c, a);
            nf.insert(nf.end(), { a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca });
        }
        f = nf;
    }
    for (auto& p : v) {
        const float d = 1.f + 0.28f * terrain::fbm(p.x * 1.7f + 3.f, p.z * 1.7f + p.y * 1.3f, 3) + 0.08f * terrain::vnoise(p.x * 6.f, p.y * 6.f + p.z * 4.f);
        p = p * d;
        if (p.y < -0.35f) p.y = -0.35f - (p.y + 0.35f) * 0.15f;
    }
    // flat-shaded facets (rock faces); colour: darker in the cracks, lighter on top
    for (size_t k = 0; k < f.size(); k += 3) {
        const V3 a = v[f[k]], b = v[f[k + 1]], c = v[f[k + 2]];
        V3 n = norm(cross(b - a, c - a));
        if (dot(n, a + b + c) < 0) n = n * -1.f;
        const float sh = 0.78f + 0.22f * n.y;
        const uint16_t i = (uint16_t)m.v.size();
        props::push(m, a, n, V3(sh, sh, sh), kTint); props::push(m, b, n, V3(sh, sh, sh), kTint); props::push(m, c, n, V3(sh, sh, sh), kTint);
        if (dot(cross(b - a, c - a), n) > 0) m.i.insert(m.i.end(), { i, (uint16_t)(i + 1), (uint16_t)(i + 2) });
        else m.i.insert(m.i.end(), { i, (uint16_t)(i + 2), (uint16_t)(i + 1) });
    }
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
struct Tile { int tx, tz; GLuint vbo = 0; int first[KIND_N] = {}, count[KIND_N] = {}; V3 center; float radius = 0; std::vector<Inst> cpu; };
struct Layer { float size, radius; int kLo, kHi; std::unordered_map<int64_t, Tile> tiles; };
static Layer layers[LAYER_N] = {
    { 128.f, 1000.f, SPRUCE, LARCH + 1, {} },
    { 24.f, 62.f, FL_POPPY, FL_HAREBELL + 1, {} },
    { 64.f, 380.f, ROCK, ROCK + 1, {} },
    { 32.f, 90.f, CO_BRANCH, CO_TUBE + 1, {} },
};
static float qualityMul = 1.f;

struct Rng { uint32_t s; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xffffff) / 16777216.f; } };
static Inst MakeInst(float x, float y, float z, float s, float yaw, float sway, float squash, V3 tint, float gloss)
{
    return Inst{ { x, y, z, s }, { yaw, sway, squash, 0 }, { tint.x, tint.y, tint.z, gloss } };
}
static V3 Mix3(V3 a, V3 b, float t) { return a + (b - a) * t; }

// forest density 0..1 at a spot (also used to keep flowers out of the woods)
static float ForestAt(float x, float z, float h, float slope)
{
    if (h < 5.f) return 0.f;
    const float tl = 255.f + 45.f * terrain::fbm(x * 0.0021f + 11.f, z * 0.0021f, 2);   // tree line
    if (h > tl) return 0.f;
    const float rough = std::fabs(terrain::heightAt(x + 35.f, z) + terrain::heightAt(x - 35.f, z) + terrain::heightAt(x, z + 35.f) + terrain::heightAt(x, z - 35.f) - 4.f * h) * 0.03f;
    float f = smooth01((slope - 0.07f) / 0.16f) * 0.9f + smooth01(rough - 0.25f) * 0.5f + smooth01((h - 70.f) / 90.f) * 0.35f;
    // groves now and then on the flat fields
    f = std::max(f, smooth01((terrain::fbm(x * 0.006f - 4.f, z * 0.006f + 9.f, 3) - 0.30f) / 0.12f) * 0.75f);
    // clearings and forest edges
    f *= smooth01((terrain::fbm(x * 0.0032f + 2.f, z * 0.0032f - 5.f, 3) + 0.32f) / 0.38f);
    f *= 1.f - smooth01((slope - 0.85f) / 0.3f);          // bare cliffs
    f *= smooth01((tl - h) / 40.f) * smooth01((h - 5.f) / 10.f);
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
            if (h0 < 4.f || h0 > 320.f) return;
            float h; const float s = SlopeAt(x, z, h0, h);
            const float f = ForestAt(x, z, h, s) * 0.85f;
            if (pr >= f) return;
            if (RiverDist(x, z) < 7.f) return;
            const float y = terrain::groundAt(x, z) - 0.15f;
            const float tl = 255.f + 45.f * terrain::fbm(x * 0.0021f + 11.f, z * 0.0021f, 2);
            const float sc = (0.55f + 0.7f * r()) * (0.55f + 0.45f * smooth01((tl - h) / 70.f));   // stunted near the tree line
            const float larchP = 0.07f + 0.25f * smooth01((terrain::fbm(x * 0.004f + 30.f, z * 0.004f, 2) - 0.2f) / 0.25f);
            if (r() < larchP) {
                const V3 gold = Mix3(V3(0.56f, 0.42f, 0.16f), V3(0.70f, 0.54f, 0.20f), r());
                by[LARCH].push_back(MakeInst(x, y, z, sc, r() * 6.283f, 0.0004f, 0.95f + r() * 0.15f, Mix3(gold, V3(0.36f, 0.40f, 0.15f), r() * r() * 0.6f), 0.06f));
            } else {
                const V3 c = Mix3(V3(0.11f, 0.17f, 0.10f), V3(0.16f, 0.23f, 0.12f), r());
                const V3 fir(0.10f, 0.17f, 0.14f);
                by[SPRUCE].push_back(MakeInst(x, y, z, sc, r() * 6.283f, 0.0003f, 0.9f + r() * 0.25f, r() < 0.25f ? fir : c, 0.06f));
            }
        });
    } else if (L == L_FLOWER) {
        tile(0.7f / std::sqrt(qualityMul), [&](float x, float z) {
            const float pr = r();
            const float patch = terrain::fbm(x * 0.022f + 5.f, z * 0.022f - 7.f, 3);
            const float dens = smooth01((patch + 0.1f) / 0.35f) * 0.7f + 0.05f;
            if (pr >= dens) return;
            const float h0 = terrain::heightAt(x, z);
            if (h0 < 3.2f || h0 > 270.f) return;
            float h; const float s = SlopeAt(x, z, h0, h);
            if (s > 0.075f) return;                                    // flat fields only
            if (ForestAt(x, z, h, s) > 0.3f || RiverDist(x, z) < 6.f) return;
            // patches of one kind (cells of ~14 m), a quarter mixed in from the others
            const int cx = (int)std::floor(x / 14.f + 0.4f * terrain::vnoise(x * 0.05f, z * 0.05f)), cz = (int)std::floor(z / 14.f);
            int sp = (int)(terrain::hash2(cx * 7 + 3, cz * 13 - 1) * kFlowerN);
            if (r() < 0.25f) sp = (int)(r() * kFlowerN);
            sp = std::clamp(sp, 0, kFlowerN - 1);
            if (h > 160.f && r() < 0.6f) sp = r() < 0.5f ? FL_ARCTIC - FL_POPPY : FL_COTTON - FL_POPPY;   // high up: arctic poppy, cotton grass
            const float y = terrain::groundAt(x, z) - 0.02f;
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
                if (h > 270.f) { p = 0.03f; smin = 0.6f; smax = 2.2f; }                        // scree above the tree line
                else if (s > 0.35f && h > 20.f) { p = 0.012f; smin = 0.8f; smax = 2.8f; }        // boulders on the slopes
                else if (h > 0.2f && h < 2.4f) { p = 0.004f; smin = 0.3f; smax = 1.2f; }         // beach stones
                else if (h < -1.f && h > -12.f) { p = 0.004f; smin = 0.5f; smax = 1.8f; }        // sea floor
            }
            if (pr >= p) return;
            const float sc = smin + (smax - smin) * r() * r();
            const float y = terrain::groundAt(x, z) - sc * 0.18f;
            const float g = 0.48f + 0.2f * r();
            V3 tint = V3(g, g * 0.98f, g * 0.95f);
            if (rd < 9.f || h < 2.5f) tint = tint * 0.72f;                                         // wet river stones are darker
            if (h > 10.f && rd > 9.f && r() < 0.4f) tint = Mix3(tint, V3(0.36f, 0.42f, 0.24f), 0.35f); // mossy
            by[ROCK].push_back(MakeInst(x, y, z, sc, r() * 6.283f, 0.f, 0.55f + 0.4f * r(), tint, rd < 9.f ? 0.35f : 0.08f));
        });
    } else if (L == L_CORAL) {
        tile(1.7f, [&](float x, float z) {
            const float pr = r();
            const float reef = terrain::fbm(x * 0.012f - 13.f, z * 0.012f + 4.f, 3);
            const float dens = smooth01((reef + 0.12f) / 0.3f) * 0.38f;
            if (pr >= dens) return;
            const float h = terrain::heightAt(x, z);
            if (h > -1.8f || h < -16.f) return;
            if (RiverDist(x, z) < 30.f) return;
            static const V3 cols[8] = { { 0.95f, 0.45f, 0.55f }, { 0.97f, 0.56f, 0.22f }, { 0.62f, 0.36f, 0.82f }, { 0.96f, 0.86f, 0.30f },
                                        { 0.30f, 0.80f, 0.74f }, { 0.86f, 0.26f, 0.22f }, { 0.92f, 0.90f, 0.84f }, { 0.40f, 0.55f, 0.95f } };
            const int k = std::min(3, (int)(r() * 4.f));
            const V3 c = cols[std::min(7, (int)(r() * 8.f))] * (0.85f + 0.25f * r());
            const float sc = (k == 2 ? 0.6f : 0.8f) + 0.9f * r();
            by[CO_BRANCH + k].push_back(MakeInst(x, terrain::groundAt(x, z) - 0.03f, z, sc, r() * 6.283f, k == 1 || k == 3 ? 0.25f : 0.05f, 1.f, c, 0.2f));
        });
    }
    std::vector<Inst> all;
    float ymin = 1e9f, ymax = -1e9f;
    for (int k = ly.kLo; k < ly.kHi; ++k) {
        t.first[k] = (int)all.size(); t.count[k] = (int)by[k].size();
        for (const Inst& i : by[k]) { all.push_back(i); ymin = std::min(ymin, i.a[1]); ymax = std::max(ymax, i.a[1] + i.a[3] * (L == L_TREE ? 15.f : 1.5f)); }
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
    if (L == L_TREE || L == L_ROCK) t.cpu = std::move(all);   // for the collisions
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
                const float rr = L == L_TREE ? 0.3f * i.a[3] + rad : (i.a[3] < 0.9f ? -1.f : 0.75f * i.a[3] + rad);
                if (rr <= 0) continue;
                if (L == L_ROCK && pos.y > i.a[1] + i.a[3] * i.b[2] * 0.8f) continue;   // standing on top of / above it
                const float ex = pos.x - i.a[0], ez = pos.z - i.a[2], d2 = ex * ex + ez * ez;
                if (d2 < rr * rr && d2 > 1e-8f) { const float d = std::sqrt(d2), k = (rr - d) / d; pos.x += ex * k; pos.z += ez * k; }
            }
        }
    }
}

// ---- GPU ----------------------------------------------------------------------------------------------------------
static void InitGpu(GLuint program)
{
    prog = program;
    LoadRivers();
    glGenVertexArrays(1, &vao);
    for (int k = 0; k < KIND_N; ++k) {
        props::Mesh m;
        if (k == SPRUCE) m = MakeSpruce();
        else if (k == LARCH) m = MakeLarch();
        else if (k == TREE_FAR) m = MakeTreeFar();
        else if (k >= FL_POPPY && k <= FL_HAREBELL) m = MakeFlower(k - FL_POPPY);
        else if (k == ROCK) m = MakeRock();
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
    for (int L = 0; L < LAYER_N; ++L) {
        const Layer& ly = layers[L];
        const float R = LayerRadius(L);
        if (L == L_CORAL && eye.y > 60.f) continue;
        glUniform1f(uFar, R);
        for (int k = ly.kLo; k <= (L == L_TREE ? (int)TREE_FAR : ly.kHi - 1); ++k) {
            for (const auto& kv : ly.tiles) {
                const Tile& t = kv.second;
                if (!t.vbo) continue;
                const float d = TileDistXZ(ly, t.tx, t.tz, eye);
                if (d > R || !SphereVisible(vp, t.center, t.radius)) continue;
                int first, count;
                if (L == L_TREE) {
                    const bool nearT = d < 150.f;
                    if (k == TREE_FAR) { if (nearT) continue; first = t.first[SPRUCE]; count = t.count[SPRUCE] + t.count[LARCH]; }
                    else { if (!nearT) continue; first = t.first[k]; count = t.count[k]; }
                } else { first = t.first[k]; count = t.count[k]; }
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

} // namespace scatter
