// Zumiez - birds (included by main.cpp after gameaudio.inl): visible flocks of gulls over the beach, snow buntings on
// the tundra grass and ravens inland. Every bird is a small 3D model (body, head, beak, tail, two jointed wings)
// with pre-built wing poses (6 flap frames, glide, folded). Flocks perch and feed (peck, hop, look around), turn
// alert when you come near (heads up, facing you; the alarm spreads from bird to bird), flee when you get too close
// or run at them (staggered take-off burst away from you), then fly as a flock (cohesion, separation, alignment,
// terrain avoidance), gulls soaring and circling over the surf line, buntings in bouncing flight, ravens with slow
// wing beats, and later land again somewhere else. They are active in daylight and settle down at dusk and in rain.
// Wing flaps and calls play through gaud (positional).

static bool SphereVisible(const M4& vp, V3 c, float r);   // main.cpp

namespace birds {

enum Species { GULL = 0, BUNTING, RAVEN, SPECIES_N };
enum Pose { P_FLAP0 = 0, P_GLIDE = 6, P_FOLD = 7, POSE_N = 8 };
enum State { PERCH = 0, ALERT, TAKEOFF, FLY, LAND };

struct SpeciesInfo {
    float len, span;            // body length, wingspan (m)
    float cruise, flapHz;       // flight speed (m/s), wing beats per second
    float wary;                 // scare distance multiplier
    float glide;                // share of time gliding
    int minN, maxN;
};
static const SpeciesInfo kSp[SPECIES_N] = {
    { 0.46f, 1.25f, 8.5f, 2.6f, 0.75f, 0.70f, 4, 8 },   // glaucous / herring gull
    { 0.16f, 0.33f, 8.0f, 13.f, 1.00f, 0.00f, 6, 12 },  // snow bunting
    { 0.62f, 1.20f, 9.5f, 2.9f, 1.45f, 0.45f, 1, 3 },   // common raven
};

struct Gpu { GLuint vao = 0, vbo = 0, ibo = 0; GLsizei first[POSE_N] = {}, count[POSE_N] = {}; };
static Gpu gpu[SPECIES_N];

// ---- models ------------------------------------------------------------------------------------------------------
// bird frame: +Z forward (beak), +Y up, +X the bird's left wing side; origin = centre of the body
struct Look { V3 body, belly, back, wing, wingTip, wingPatch, beak, legs; float shine; };
static const Look kLook[SPECIES_N] = {
    { { .86f, .87f, .87f }, { .90f, .90f, .90f }, { .80f, .81f, .82f }, { .56f, .59f, .63f }, { .05f, .05f, .05f }, { .56f, .59f, .63f }, { .86f, .70f, .16f }, { .78f, .56f, .48f }, .25f },
    { { .84f, .82f, .78f }, { .90f, .89f, .86f }, { .42f, .31f, .21f }, { .10f, .09f, .08f }, { .06f, .05f, .05f }, { .88f, .88f, .86f }, { .72f, .58f, .30f }, { .10f, .09f, .08f }, .10f },
    { { .035f, .035f, .045f }, { .04f, .04f, .05f }, { .035f, .035f, .045f }, { .03f, .03f, .04f }, { .03f, .03f, .04f }, { .03f, .03f, .04f }, { .03f, .03f, .035f }, { .03f, .03f, .035f }, .55f },
};

// lathe around +Y, then turned so the axis runs along +Z (tail at -Z, beak at +Z)
static void BodyLathe(props::Mesh& m, const std::vector<std::pair<float, float>>& prof, const std::vector<V3>& cols, float sh, float dy)
{
    const size_t b = m.v.size();
    props::lathe(m, V3(0, 0, 0), prof, cols, sh, 10);
    for (size_t k = b; k < m.v.size(); ++k) {
        float* p = m.v[k].p; float* n = m.v[k].n;
        const float py = p[1], pz = p[2]; p[1] = -pz + dy; p[2] = py;
        const float ny = n[1], nz = n[2]; n[1] = -nz; n[2] = ny;
    }
}
static void Tri(props::Mesh& m, V3 a, V3 b, V3 c, V3 ca, V3 cb, V3 cc, float sh)
{
    V3 n = cross(b - a, c - a); if (len(n) < 1e-9f) n = V3(0, 1, 0);
    if (n.y < 0) n = n * -1.f;   // wings: lit from above (drawn two-sided)
    const uint16_t i = (uint16_t)m.v.size();
    props::push(m, a, n, ca, sh); props::push(m, b, n, cb, sh); props::push(m, c, n, cc, sh);
    m.i.insert(m.i.end(), { i, (uint16_t)(i + 1), (uint16_t)(i + 2) });
}
static void Quad(props::Mesh& m, V3 a, V3 b, V3 c, V3 d, V3 ca, V3 cb, V3 cc, V3 cd, float sh)
{
    Tri(m, a, b, c, ca, cb, cc, sh); Tri(m, a, c, d, ca, cc, cd, sh);
}
// one wing. side = +1 left (+X), -1 right. elev = shoulder angle (up > 0), bend = extra angle at the wrist
static void Wing(props::Mesh& m, int sp, float side, float elev, float bend, float sweep)
{
    const SpeciesInfo& S = kSp[sp]; const Look& L = kLook[sp];
    const float half = S.span * 0.5f, chord = S.len * (sp == BUNTING ? 0.42f : 0.36f);
    const float r0 = S.len * 0.10f;                      // shoulder: at the body's side
    const float xw = half * 0.42f;                       // wrist
    const V3 sh(side * r0, S.len * 0.03f, S.len * 0.06f);
    auto inner = [&](float x, float z) {                 // a point of the arm part (x outward from the shoulder)
        return sh + V3(side * x * std::cos(elev), x * std::sin(elev), z);
    };
    const V3 wr = inner(xw - r0, 0.f);
    const float ea = elev + bend;
    auto outer = [&](float x, float z) {                 // hand part, from the wrist
        const float zz = z - x * sweep;
        return wr + V3(side * x * std::cos(ea), x * std::sin(ea), zz);
    };
    const float lx = half - xw;
    // arm: leading edge slightly ahead, trailing edge behind
    const V3 a0 = inner(0, chord * 0.30f), a1 = inner(xw - r0, chord * 0.30f), a2 = inner(xw - r0, -chord * 0.70f), a3 = inner(0, -chord * 0.75f);
    const V3 h1 = outer(lx * 0.55f, chord * 0.22f), h2 = outer(lx * 0.55f, -chord * 0.62f);
    const V3 tip = outer(lx, -chord * 0.25f);
    const V3 cw = L.wing, cp = L.wingPatch, ct = L.wingTip;
    Quad(m, a0, a1, a2, a3, cw, cw, cp, cp, L.shine);
    Quad(m, a1, h1, h2, a2, cw, sp == GULL ? cw : ct, sp == GULL ? cw : ct, cp, L.shine);
    Tri(m, h1, tip, h2, ct, ct, ct, L.shine);
}
static props::Mesh BuildPose(int sp, int pose)
{
    const SpeciesInfo& S = kSp[sp]; const Look& L = kLook[sp];
    props::Mesh m;
    const float l = S.len;
    const bool raven = sp == RAVEN;
    // body: tail end (-Z) to head (+Z). profile = (radius, position along the axis)
    std::vector<std::pair<float, float>> body = {
        { 0.005f * l, -0.40f * l }, { 0.10f * l, -0.30f * l }, { 0.17f * l, -0.12f * l }, { 0.19f * l, 0.02f * l },
        { 0.16f * l, 0.16f * l }, { 0.10f * l, 0.25f * l }, { 0.115f * l, 0.31f * l }, { 0.11f * l, 0.37f * l },
        { 0.07f * l, 0.42f * l }, { 0.005f * l, 0.445f * l } };
    std::vector<V3> bc = { L.back, L.back, L.body, L.belly, L.body, L.body, L.body, L.body, L.body, L.body };
    BodyLathe(m, body, bc, L.shine, 0.f);
    // beak
    const float bl = raven ? 0.15f : sp == GULL ? 0.12f : 0.07f;
    std::vector<std::pair<float, float>> beak = { { (raven ? 0.05f : 0.035f) * l, 0.41f * l }, { 0.02f * l, (0.44f + bl * 0.5f) * l }, { 0.002f * l, (0.44f + bl) * l } };
    BodyLathe(m, beak, { L.beak, L.beak, L.beak }, 0.3f, -0.01f * l);
    // eyes: two dark dots on the head
    for (float s : { -1.f, 1.f }) {
        const V3 e(s * 0.105f * l, 0.03f * l, 0.36f * l), f = V3(s, 0.2f, 0.4f);
        props::box(m, e, V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1), V3(-0.012f, -0.012f, -0.012f) * l, V3(0.012f, 0.012f, 0.012f) * l, V3(.01f, .01f, .01f), 0.8f);
        (void)f;
    }
    // tail fan
    {
        const float tw = (raven ? 0.16f : 0.12f) * l, z0 = -0.30f * l, z1 = (raven ? -0.62f : sp == BUNTING ? -0.62f : -0.55f) * l;
        const V3 tc = sp == GULL ? L.body : L.wingTip;
        Quad(m, V3(-0.05f * l, 0.01f * l, z0), V3(0.05f * l, 0.01f * l, z0), V3(tw, 0.0f, z1), V3(-tw, 0.0f, z1), L.back, L.back, tc, tc, L.shine);
    }
    if (pose == P_FOLD) {
        // wings folded along the back and sides, legs down
        for (float s : { -1.f, 1.f }) {
            const V3 a(s * 0.17f * l, 0.07f * l, 0.10f * l), b(s * 0.10f * l, 0.12f * l, -0.50f * l), c(s * 0.15f * l, -0.04f * l, -0.42f * l), d(s * 0.19f * l, -0.06f * l, 0.04f * l);
            Quad(m, a, b, c, d, L.wing, L.wingTip, L.wingTip, L.wingPatch, L.shine);
            const float lh = (sp == BUNTING ? 0.30f : 0.26f) * l;
            props::box(m, V3(s * 0.05f * l, -0.12f * l, 0.0f), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1),
                       V3(-0.012f * l, -lh, -0.012f * l), V3(0.012f * l, 0.f, 0.012f * l), L.legs, 0.2f);
            props::box(m, V3(s * 0.05f * l, -0.12f * l - lh, 0.0f), V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1),
                       V3(-0.03f * l, -0.008f * l, -0.02f * l), V3(0.03f * l, 0.008f * l, 0.07f * l), L.legs, 0.2f);
        }
    } else {
        float elev, bend, sweep;
        if (pose == P_GLIDE) { elev = sp == RAVEN ? 0.12f : 0.10f; bend = sp == GULL ? -0.22f : -0.08f; sweep = sp == GULL ? 0.55f : 0.25f; }
        else {
            // flap cycle: 0 = top of the upstroke ... 3 = bottom of the downstroke
            const float ph = pose / 6.f * 2.f * PI;
            elev = 0.15f + 0.85f * std::cos(ph);
            bend = -0.35f * std::sin(ph) - 0.15f;           // the hand lags on the way up (folds a little), leads down
            sweep = 0.25f + 0.25f * std::max(0.f, std::sin(ph));
        }
        Wing(m, sp, 1.f, elev, bend, sweep);
        Wing(m, sp, -1.f, elev, bend, sweep);
    }
    return m;
}
static void InitGpu()
{
    for (int sp = 0; sp < SPECIES_N; ++sp) {
        props::Mesh all;
        Gpu& G = gpu[sp];
        for (int p = 0; p < POSE_N; ++p) {
            props::Mesh m = BuildPose(sp, p);
            const uint16_t base = (uint16_t)all.v.size();
            G.first[p] = (GLsizei)all.i.size(); G.count[p] = (GLsizei)m.i.size();
            all.v.insert(all.v.end(), m.v.begin(), m.v.end());
            for (uint16_t i : m.i) all.i.push_back((uint16_t)(i + base));
        }
        glGenVertexArrays(1, &G.vao); glBindVertexArray(G.vao);
        glGenBuffers(1, &G.vbo); glBindBuffer(GL_ARRAY_BUFFER, G.vbo);
        glBufferData(GL_ARRAY_BUFFER, all.v.size() * sizeof(props::Vtx), all.v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &G.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, G.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, all.i.size() * 2, all.i.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)24);
        glBindVertexArray(0);
    }
}

// ---- behaviour ---------------------------------------------------------------------------------------------------
struct Bird {
    V3 p, v; float yaw = 0, pitch = 0, roll = 0;
    int state = PERCH; float t = 0;          // time in the state
    float flapPh = 0, glideT = 0, bounceT = 0;
    float actT = 1.f; int act = 0;           // perched activity: 0 stand, 1 peck, 2 hop, 3 look around
    float alarm = 0;                         // 0 calm .. 1 alarmed
    float delay = 0;                         // take-off reaction delay
    V3 off;                                  // place in the flock
    float headYaw = 0, bob = 0, hopY = 0;
    int pose = P_FOLD;                       // wing pose to draw
};
struct Flock {
    int sp = GULL; bool alive = false;
    std::vector<Bird> b;
    V3 home;            // where it sits (or will land)
    V3 wp;              // flight waypoint
    int mode = 0;       // 0 grounded, 1 airborne, 2 landing
    float t = 0, stay = 30.f, airT = 0, callT = 3.f;
    float orbitAn = 0;  // gulls circling
    V3 orbitC;
};
static Flock flocks[4];
static uint32_t rs = 0x9E3779B9u;
static float R01() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 16777216.f; }
static float RS() { return R01() * 2.f - 1.f; }
static V3 lastPlayer; static bool havePlayer = false; static float playerSpeed = 0;
static float spawnT = 0;

static float Gnd(float x, float z) { return terrain::groundAt(x, z); }
static float Slope(float x, float z)
{
    const float e = 2.f;
    return std::hypot(Gnd(x + e, z) - Gnd(x - e, z), Gnd(x, z + e) - Gnd(x, z - e)) / (2.f * e);
}
static bool BeachSpot(float x, float z) { const float h = Gnd(x, z); return h > 0.35f && h < 2.6f && Slope(x, z) < 0.25f; }
static bool GrassSpot(float x, float z) { const float h = Gnd(x, z); return h > 3.f && h < 180.f && Slope(x, z) < 0.35f; }
static bool InlandSpot(float x, float z) { const float h = Gnd(x, z); return h > 25.f && h < 320.f && Slope(x, z) < 0.6f; }
static bool SpotFor(int sp, float x, float z) { return sp == GULL ? BeachSpot(x, z) : sp == BUNTING ? GrassSpot(x, z) : InlandSpot(x, z); }

// find a landing / perching place for the species: rMin..rMax from `c`, away from the player
static bool FindSpot(int sp, V3 c, float rMin, float rMax, V3& out, int tries = 40)
{
    for (int k = 0; k < tries; ++k) {
        const float an = R01() * 2.f * PI, r = rMin + R01() * (rMax - rMin);
        const float x = c.x + std::cos(an) * r, z = c.z + std::sin(an) * r;
        if (!SpotFor(sp, x, z)) continue;
        if (havePlayer && std::hypot(x - lastPlayer.x, z - lastPlayer.z) < 35.f) continue;
        out = V3(x, Gnd(x, z), z); return true;
    }
    return false;
}
static float Daylight() { return smooth01((g.env.sun.y + 0.03f) / 0.14f); }

static void Spawn(Flock& f, int sp, V3 home, bool airborne)
{
    const SpeciesInfo& S = kSp[sp];
    f = Flock(); f.alive = true; f.sp = sp; f.home = home; f.stay = 25.f + R01() * 50.f;
    const int n = S.minN + (int)(R01() * (S.maxN - S.minN + 1));
    const float spread = sp == BUNTING ? 3.5f : sp == GULL ? 6.f : 3.f;
    f.b.resize(n);
    for (Bird& b : f.b) {
        b.off = V3(RS() * spread, 0, RS() * spread);
        float x = home.x + b.off.x, z = home.z + b.off.z;
        if (!SpotFor(sp, x, z)) { x = home.x + b.off.x * 0.3f; z = home.z + b.off.z * 0.3f; }
        b.p = V3(x, Gnd(x, z), z); b.yaw = R01() * 2.f * PI; b.flapPh = R01(); b.actT = R01() * 2.f;
        b.headYaw = 0;
    }
    if (airborne) {
        f.mode = 1; f.airT = 10.f + R01() * 20.f;
        f.orbitC = home + V3(0, 0, 0); f.orbitAn = R01() * 2.f * PI;
        for (Bird& b : f.b) { b.state = FLY; b.pose = P_GLIDE; b.p.y += 18.f + R01() * 6.f; b.v = V3(RS(), 0, RS()) * S.cruise * 0.5f; }
        f.wp = home + V3(0, 20.f, 0);
    }
}
static void PlayAt(const V3& p, const char* base, int variants, float ref, float gain, float pitchVar = 0.06f)
{
    float gn, pn; gaud::Positional(p, ref, gn, pn);
    gaud::OneShot(gaud::ClipV(base, variants), audio::B_AMB, gn * gain, pn, pitchVar);
}
static void Call(const Flock& f, const V3& p)
{
    if (f.sp == GULL) PlayAt(p, "gull", 4, 22.f, 0.9f, 0.08f);
    else if (f.sp == RAVEN) PlayAt(p, "raven", 2, 22.f, 0.85f, 0.05f);
    else PlayAt(p, "bird_chirp", 4, 12.f, 0.7f, 0.10f);
}
static V3 FlockCenter(const Flock& f) { V3 c(0, 0, 0); for (const Bird& b : f.b) c = c + b.p; return f.b.empty() ? c : c * (1.f / f.b.size()); }

static void TakeOff(Flock& f, const V3& threat, bool scared)
{
    if (f.mode == 1) return;
    const V3 c = FlockCenter(f);
    V3 away = c - threat; away.y = 0; if (len(away) < 0.1f) away = V3(1, 0, 0); away = norm(away);
    if (!scared) away = norm(V3(RS(), 0, RS()));
    f.mode = 1; f.t = 0; f.airT = (f.sp == GULL ? 20.f : 10.f) + R01() * 25.f;
    f.wp = c + away * (60.f + R01() * 60.f); f.wp.y = std::max(Gnd(f.wp.x, f.wp.z), 0.f) + 14.f + R01() * 12.f;
    f.orbitC = f.wp; f.orbitAn = std::atan2(away.z, away.x);
    // the bird nearest to the threat goes first, the others react a moment later (the alarm spreads)
    for (Bird& b : f.b) {
        const float d = len(b.p - threat);
        b.delay = scared ? clampf((d - 6.f) * 0.025f, 0.f, 0.5f) + R01() * 0.25f : R01() * 1.2f;
        b.state = TAKEOFF; b.t = -b.delay;
    }
    PlayAt(c, "wings", 3, 10.f, scared ? 1.0f : 0.6f, 0.1f);
    if (scared || R01() < 0.5f) Call(f, c);
}

static void UpdateFlock(Flock& f, float dt, const V3& player)
{
    const SpeciesInfo& S = kSp[f.sp];
    const float day = Daylight();
    const float calm = day * (1.f - 0.6f * g.wx.rain);       // how active the birds are
    f.t += dt;
    const V3 c = FlockCenter(f);
    // ---- threat: the player. Running scares from further away than walking; standing still they get used to you
    const float dist = len(V3(c.x - player.x, 0, c.z - player.z));
    const float scareR = (5.f + 3.2f * playerSpeed) * S.wary + (g.swim ? 0.f : 2.f);
    const float alertR = scareR * 1.9f + 6.f;
    if (f.mode == 0) {
        bool flee = false;
        for (Bird& b : f.b) {
            const float d = len(V3(b.p.x - player.x, 0, b.p.z - player.z));
            const float want = d < alertR ? 1.f : 0.f;
            b.alarm += (want - b.alarm) * clampf(dt * (want > b.alarm ? 3.f : 0.4f), 0.f, 1.f);
            if (d < scareR || (b.alarm > 0.95f && d < alertR * 0.75f && playerSpeed > 0.6f)) flee = true;
        }
        // the alarm spreads to neighbours
        float mx = 0; for (const Bird& b : f.b) mx = std::max(mx, b.alarm);
        for (Bird& b : f.b) b.alarm = std::max(b.alarm, mx * 0.6f);
        if (flee) TakeOff(f, player, true);
        else if (f.t > f.stay && calm > 0.4f && R01() < dt * 0.15f) TakeOff(f, player, false);   // move on by themselves
    } else if (f.mode == 1) {
        f.airT -= dt;
        // flight waypoint: gulls circle over the shore, the others wander
        if (f.sp == GULL) {
            f.orbitAn += dt * 0.22f;
            const float r = 28.f + 10.f * std::sin(f.t * 0.13f);
            f.wp = f.orbitC + V3(std::cos(f.orbitAn) * r, 0, std::sin(f.orbitAn) * r);
            f.wp.y = std::max(Gnd(f.wp.x, f.wp.z), 0.f) + 16.f + 6.f * std::sin(f.t * 0.3f);
        } else if (len(V3(c.x - f.wp.x, 0, c.z - f.wp.z)) < 15.f) {
            const V3 n = f.wp + V3(RS() * 70.f, 0, RS() * 70.f);
            f.wp = V3(n.x, std::max(Gnd(n.x, n.z), 0.f) + 10.f + R01() * 15.f, n.z);
        }
        if ((f.callT -= dt) <= 0) { f.callT = (f.sp == GULL ? 3.f : 6.f) + R01() * 8.f; if (calm > 0.2f) Call(f, c); }
        if (f.airT <= 0 || calm < 0.25f) {   // land again (at dusk / in rain: right away)
            V3 spot;
            const V3 from = f.sp == GULL ? f.orbitC : c;
            if (FindSpot(f.sp, from, 15.f, 110.f, spot)) {
                f.home = spot; f.mode = 2; f.t = 0;
                for (Bird& b : f.b) { b.state = FLY; b.off = V3(RS(), 0, RS()) * (f.sp == BUNTING ? 3.5f : 5.f); }
            } else f.airT = 8.f;
        }
    } else if (f.mode == 2) {
        bool all = true; for (const Bird& b : f.b) all = all && b.state == PERCH;
        if (all) { f.mode = 0; f.t = 0; f.stay = 25.f + R01() * 60.f; }
        // disturbed while landing: go round again
        if (dist < scareR * 1.2f) { f.mode = 0; TakeOff(f, player, true); }
    }

    // ---- each bird
    for (size_t i = 0; i < f.b.size(); ++i) {
        Bird& b = f.b[i];
        b.t += dt;
        const float gy = Gnd(b.p.x, b.p.z);
        if (b.state == PERCH || b.state == ALERT) {
            b.v = V3(0, 0, 0);
            b.state = b.alarm > 0.5f ? ALERT : PERCH;
            b.pose = P_FOLD;
            if (b.state == ALERT) {   // heads up, turn to face the threat
                const float want = std::atan2(player.x - b.p.x, player.z - b.p.z);
                float dy = std::remainder(want - b.yaw, 2.f * PI);
                b.yaw += dy * clampf(dt * 3.f, 0.f, 1.f) * 0.6f;
                b.headYaw += (clampf(dy, -1.f, 1.f) - b.headYaw) * clampf(dt * 6.f, 0.f, 1.f);
                b.bob += (0.f - b.bob) * clampf(dt * 8.f, 0.f, 1.f);
            } else {
                if ((b.actT -= dt) <= 0) {   // pick the next thing to do: stand, peck, hop, look around
                    const float r = R01();
                    b.act = r < 0.35f ? 1 : r < 0.55f ? 2 : r < 0.8f ? 3 : 0;
                    b.actT = b.act == 2 ? 0.35f : 0.6f + R01() * 2.2f;
                    if (b.act == 2) b.yaw += RS() * 1.2f;
                }
                if (b.act == 1) b.bob = 0.5f + 0.5f * std::sin(b.t * (f.sp == BUNTING ? 16.f : 9.f));   // pecking
                else b.bob += (0.f - b.bob) * clampf(dt * 6.f, 0.f, 1.f);
                if (b.act == 2) {   // hop forward
                    const float hs = f.sp == BUNTING ? 0.8f : 0.6f;
                    const V3 nb = b.p + V3(std::sin(b.yaw), 0, std::cos(b.yaw)) * hs * dt;
                    if (SpotFor(f.sp, nb.x, nb.z)) { b.p.x = nb.x; b.p.z = nb.z; }
                    b.hopY = std::fabs(std::sin(b.t * 18.f)) * 0.06f * S.len / 0.3f;
                } else b.hopY *= 0.8f;
                if (b.act == 3) b.headYaw = 0.8f * std::sin(b.t * 1.7f + i);
                else b.headYaw *= 0.9f;
            }
            b.p.y = Gnd(b.p.x, b.p.z) + b.hopY;
            b.pitch = (f.sp == GULL ? 0.12f : 0.25f) - b.bob * 0.55f;   // perched: body tilted up a little, pecking dips
            b.roll = 0;
            continue;
        }
        if (b.state == TAKEOFF) {
            if (b.t < 0) { b.p.y = gy; b.pose = P_FOLD; continue; }   // still reacting
            // burst: jump and climb steeply with fast beats away from the waypoint direction
            V3 dir = f.wp - b.p; dir.y = 0; dir = len(dir) > 0.1f ? norm(dir) : V3(0, 0, 1);
            const V3 want = dir * S.cruise * 0.7f + V3(0, S.cruise * 0.55f, 0);
            b.v = b.v + (want - b.v) * clampf(dt * 4.f, 0.f, 1.f);
            b.flapPh += dt * S.flapHz * 1.5f;
            b.pose = (int)(std::fmod(b.flapPh, 1.f) * 6.f) % 6;
            if (b.t > 0.9f || b.p.y > gy + 4.f) b.state = FLY;
        } else {   // FLY (to the flock waypoint, or down to the landing place)
            V3 target;
            const bool landing = f.mode == 2;
            if (landing) {
                const float tx = f.home.x + b.off.x, tz = f.home.z + b.off.z;
                target = V3(tx, Gnd(tx, tz), tz);
            } else target = f.wp + V3(b.off.x * 1.6f, (i % 3) * 1.2f, b.off.z * 1.6f);
            V3 to = target - b.p; const float d = len(to);
            float speed = S.cruise;
            if (landing) speed = clampf(d * 0.55f, 1.2f, S.cruise);
            V3 want = d > 0.01f ? to * (speed / d) : V3(0, 0, 0);
            if (landing && d > 10.f) want.y = std::max(want.y, -2.5f);   // glide in, not a dive
            // boids: keep apart from neighbours, follow their heading
            V3 sep(0, 0, 0), ali(0, 0, 0); int na = 0;
            for (size_t k = 0; k < f.b.size(); ++k) {
                if (k == i || f.b[k].state < TAKEOFF) continue;
                const V3 dd = b.p - f.b[k].p; const float l2 = dot(dd, dd);
                if (l2 < 2.5f * 2.5f && l2 > 1e-4f) sep = sep + dd * (1.f / l2);
                if (l2 < 15.f * 15.f) { ali = ali + f.b[k].v; ++na; }
            }
            want = want + sep * 2.0f;
            if (na && !landing) want = want * 0.8f + ali * (0.2f / na);
            // terrain and sea: stay above the ground while flying
            const float clear = landing ? (d < 8.f ? -100.f : 2.f) : 5.f;
            if (b.p.y < std::max(gy, 0.f) + clear) want.y = std::max(want.y, 3.f);
            const float acc = landing && d < 6.f ? 6.f : 2.4f;
            b.v = b.v + (want - b.v) * clampf(dt * acc, 0.f, 1.f);
            // wing beats: flap to climb and to slow for landing, glide otherwise (gulls soar a lot)
            const float vs = len(b.v);
            bool flap = b.v.y > 0.8f || vs < S.cruise * 0.6f || (landing && d < 5.f);
            if (f.sp == BUNTING) {   // bounding flight: bursts of beats, then a short closed-wing dip
                b.bounceT += dt; if (b.bounceT > 0.75f) b.bounceT = 0;
                flap = b.bounceT < 0.5f;
                if (!flap) b.v.y -= 3.5f * dt;
            } else {
                b.glideT -= dt;
                if (b.glideT <= 0) b.glideT = (R01() < S.glide ? -(1.5f + R01() * 4.f) : (0.8f + R01() * 1.5f));
                if (b.glideT > 0) flap = true;
            }
            if (flap) { b.flapPh += dt * S.flapHz * (landing && d < 4.f ? 1.6f : 1.f); b.pose = (int)(std::fmod(b.flapPh, 1.f) * 6.f) % 6; }
            else b.pose = f.sp == BUNTING ? P_FOLD : P_GLIDE;   // buntings close their wings between bursts
            if (landing && d < 0.35f + vs * 0.08f) {
                b.state = PERCH; b.pose = P_FOLD; b.p = target; b.v = V3(0, 0, 0); b.alarm = 0; b.actT = 0.5f + R01();
                continue;
            }
        }
        b.p = b.p + b.v * dt;
        const float gy2 = Gnd(b.p.x, b.p.z);
        if (b.state != TAKEOFF && b.p.y < std::max(gy2, 0.f) + 0.3f && f.mode != 2) b.p.y = std::max(gy2, 0.f) + 0.3f;
        // orientation from the velocity: heading, climb, bank into turns
        const V3 hv(b.v.x, 0, b.v.z);
        if (len(hv) > 0.3f) {
            const float ny = std::atan2(b.v.x, b.v.z);
            const float dy = std::remainder(ny - b.yaw, 2.f * PI);
            b.yaw += dy * clampf(dt * 5.f, 0.f, 1.f);
            b.roll += (clampf(-dy * 4.f, -0.8f, 0.8f) - b.roll) * clampf(dt * 3.f, 0.f, 1.f);
        }
        b.pitch += (clampf(std::atan2(b.v.y, std::max(len(hv), 0.5f)), -0.6f, 0.9f) - b.pitch) * clampf(dt * 4.f, 0.f, 1.f);
        b.bob = 0; b.headYaw = 0;
    }
}

static void Update(float dt, const V3& player)
{
    if (!havePlayer) { lastPlayer = player; havePlayer = true; }
    const V3 dp = player - lastPlayer; lastPlayer = player;
    const float sp = dt > 0 ? len(V3(dp.x, 0, dp.z)) / dt : 0.f;
    playerSpeed += (std::min(sp, 12.f) - playerSpeed) * clampf(dt * 4.f, 0.f, 1.f);
    if (len(dp) > 50.f) { for (Flock& f : flocks) f.alive = false; }   // teleported (new game, load)
    // despawn far flocks; spawn new ones nearby (off the beaten path, mostly out of sight)
    for (Flock& f : flocks) if (f.alive && len(V3(FlockCenter(f).x - player.x, 0, FlockCenter(f).z - player.z)) > 420.f) f.alive = false;
    const float day = Daylight();
    if ((spawnT -= dt) <= 0) {
        spawnT = 2.f;
        int nG = 0, nB = 0, nR = 0;
        for (const Flock& f : flocks) if (f.alive) (f.sp == GULL ? nG : f.sp == BUNTING ? nB : nR)++;
        for (Flock& f : flocks) {
            if (f.alive) continue;
            if (day < 0.15f) break;   // nobody new at night
            V3 spot;
            if (nG < 2 && FindSpot(GULL, player, 50.f, 240.f, spot, 60)) { Spawn(f, GULL, spot, R01() < 0.5f); ++nG; }
            else if (nB < 1 && FindSpot(BUNTING, player, 45.f, 200.f, spot)) { Spawn(f, BUNTING, spot, false); ++nB; }
            else if (nR < 1 && R01() < 0.5f && FindSpot(RAVEN, player, 60.f, 260.f, spot)) { Spawn(f, RAVEN, spot, R01() < 0.4f); ++nR; }
            break;   // at most one new flock per check
        }
    }
    for (Flock& f : flocks) if (f.alive) UpdateFlock(f, dt, player);
}

static void Draw(GLuint prog, const M4& vp, const V3& eye)
{
    const GLint uM = glGetUniformLocation(prog, "uModel");
    for (const Flock& f : flocks) {
        if (!f.alive) continue;
        const Gpu& G = gpu[f.sp];
        if (!G.vao) continue;
        glBindVertexArray(G.vao);
        for (const Bird& b : f.b) {
            if (len(b.p - eye) > 300.f || !SphereVisible(vp, b.p, kSp[f.sp].span)) continue;
            const int pose = b.pose;
            const bool onGround = b.state == PERCH || b.state == ALERT || (b.state == TAKEOFF && b.t < 0);
            const float lift = onGround ? (0.12f + (f.sp == BUNTING ? 0.30f : 0.26f)) * kSp[f.sp].len : 0.f;   // stand on its legs
            const M4 m = translate(b.p + V3(0, lift, 0)) * rotY(b.yaw + b.headYaw * 0.3f) * fromQ(qaxis(V3(0, 0, 1), b.roll)) * fromQ(qaxis(V3(1, 0, 0), -b.pitch));
            glUniformMatrix4fv(uM, 1, GL_FALSE, m.m);
            glDrawElements(GL_TRIANGLES, G.count[pose], GL_UNSIGNED_SHORT, (void*)(size_t)(G.first[pose] * 2));
        }
    }
    glBindVertexArray(0);
}
static int Count() { int n = 0; for (const Flock& f : flocks) if (f.alive) n += (int)f.b.size(); return n; }

} // namespace birds
