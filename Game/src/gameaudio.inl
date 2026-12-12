// Zumiez - game audio (included by main.cpp): loads the clips in the background, runs the ambience "container"
// (wind, grass, beach surf, far surf, rain, underwater), footsteps on 22 surfaces, landing stomps, swimming and
// diving sounds, the character's breathing / voice (male or female), eating / drinking, birds and UI clicks.
// The mixer itself is audio.cpp; clips are made by Tools/audio/make_sounds.py.
#include <atomic>
#include <thread>
#include <unordered_map>

namespace gaud {

// ---- events raised by the game code (consumed once per frame by Update)
struct Events {
    int splash = 0;        // 1 small, 2 big (fell / jumped into the sea)
    float land = 0;        // landing impact speed m/s (fall ends on the ground)
    bool hurt = false;
    bool eat = false, drink = false;
    bool click = false;
};
static Events ev;

static std::atomic<int> loadState{ 0 };   // 0 not started, 1 loading, 2 ready
static std::unordered_map<std::string, int> cache;
static uint32_t rs = 0x2545F491u;
static float Rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 16777216.f; }
static int RndI(int n) { return std::min(n - 1, (int)(Rnd() * n)); }

static void StartLoading()
{
    if (loadState.load() != 0) return;
    loadState = 1;
    std::thread([] {
        std::vector<uint8_t> idx = LoadAsset("audio/index.txt");
        std::string list(idx.begin(), idx.end()), name;
        for (size_t i = 0; i <= list.size(); ++i) {
            const char c = i < list.size() ? list[i] : '\n';
            if (c == '\n' || c == '\r') {
                if (!name.empty()) {
                    std::vector<uint8_t> d = LoadAsset("audio/" + name + ".ogg");
                    if (!d.empty()) audio::LoadClip(name, d.data(), d.size());
                }
                name.clear();
            } else name += c;
        }
        ZLOG("audio: %d clips", audio::ClipCount());
        loadState = 2;
    }).detach();
}
static int Clip(const std::string& n)
{
    if (loadState.load() != 2) return -1;
    auto it = cache.find(n);
    if (it != cache.end()) return it->second;
    const int c = audio::Find(n);
    cache[n] = c;
    return c;
}
static int ClipV(const char* base, int variants)
{
    char b[64]; std::snprintf(b, sizeof b, "%s_%d", base, RndI(variants)); return Clip(b);
}

// ---- listener (camera) for positional sounds
static V3 lisPos, lisRight(1, 0, 0);
static void Positional(const V3& p, float ref, float& gain, float& pan)
{
    const V3 d = p - lisPos; const float dist = len(d);
    gain = ref / (ref + dist);
    pan = dist > 0.01f ? clampf(dot(d, lisRight) / dist, -1.f, 1.f) * 0.8f : 0.f;
}
static void OneShot(int clip, audio::Bus bus, float gain, float pan = 0.f, float pitchVar = 0.05f)
{
    if (clip < 0 || gain < 0.002f) return;
    audio::Play(clip, bus, gain, pan, 1.f + (Rnd() * 2.f - 1.f) * pitchVar);
}

// ---- ground surface under a point: the same material rules as the terrain shader, plus noise for variety
static float H21(float x, float y) { return terrain::hash2((int)std::floor(x), (int)std::floor(y)); }
static float VN(float x, float y)
{
    const float ix = std::floor(x), iy = std::floor(y); float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
    return lerpf(lerpf(H21(ix, iy), H21(ix + 1, iy), fx), lerpf(H21(ix, iy + 1), H21(ix + 1, iy + 1), fx), fy);
}
static float FBM(float x, float y) { float s = 0, a = 0.5f; for (int i = 0; i < 4; ++i) { s += a * VN(x, y); x *= 2.03f; y *= 2.03f; a *= 0.5f; } return s; }
static float Swash();
static const char* Surface(float x, float z)
{
    const float y = terrain::groundAt(x, z);
    const V3 N = terrain::normalAt(x, z);
    const float slope = 1.f - N.y;
    const float n1 = FBM(x * 0.08f, z * 0.08f), n2 = FBM(x * 0.9f, z * 0.9f), n3 = VN(x * 7.f, z * 7.f);
    const float v = VN(x * 0.35f + 31.7f, z * 0.35f - 12.9f);         // extra noise: patch variety
    if (y < -0.75f) return "wade";
    if (y < -0.05f) return "shallow";
    const float yS = y + (n1 - 0.5f) * 1.2f;
    if (yS < 2.0f && slope < 0.40f) {                                // beach
        if (y < Swash() + 0.12f) return "wetsand";
        return v > 0.68f ? "pebbles" : "sand";
    }
    const float tSnow = smooth01((y + n1 * 4.8f - 30.f) / 6.4f) * (1.f - smooth01((slope - 0.45f) / 0.15f));
    const float tRock = smooth01((slope + (n1 - 0.5f) * 0.15f - 0.26f) / 0.14f);
    const float tDirt = smooth01((slope + (n2 - 0.5f) * 0.12f - 0.12f) / 0.10f);
    const float wet = g.wx.wet;
    if (tSnow > 0.5f) {
        if (slope < 0.12f && v > 0.74f) return "ice";
        return (y > 40.f || v < 0.3f) ? "deepsnow" : "snow";
    }
    if (tRock > 0.5f) {
        if (wet > 0.3f) return "wetrock";
        return n2 > 0.62f ? "scree" : n2 < 0.30f ? "slab" : "rock";
    }
    const bool puddle = g.wx.puddle > 0.02f && slope < 0.06f && PuddleNoise(x, z) > 1.f - 0.30f * g.wx.puddle;
    if (puddle) return "puddle";
    if (tSnow > 0.15f || (g.env.night > 0.5f && y > 24.f)) return "frozen";   // frost near the snow line, cold nights
    if (tDirt > 0.5f) {
        if (wet > 0.4f) return "mud";
        return v > 0.70f ? "gravel" : n1 < 0.32f ? "clay" : "dirt";
    }
    const float dry = smooth01((FBM(x * 0.02f, z * 0.02f) - 0.5f) / 0.3f);
    if (dry > 0.5f) return "drygrass";
    if (wet > 0.5f || n1 < 0.28f) return "moss";
    return n3 > 0.62f ? "tallgrass" : "grass";
}

// ---- beach waves: the shader's swash line and the amb_beach clip use the same cycle (6 waves, 8 s each)
static const float kWaveAmp[6] = { 1.00f, 0.62f, 0.85f, 0.55f, 0.95f, 0.70f };   // = BEACH_WAVES in make_sounds.py
static uint32_t hBeach = 0;
static float g_beachT = -1.f;
static float BeachTime()
{
    if (g_beachT >= 0.f) return g_beachT;   // test harness
    const float p = hBeach ? audio::Position(hBeach) : -1.f;
    return p >= 0.f ? p : (float)std::fmod(g.skyTime, 48.0);
}
// height (m) the wave runs up the beach right now: fast uprush with the hiss, slow backwash with the pebble rattle
static float SwashAt(float t)
{
    const int k = ((int)(t / 8.f)) % 6; const float s = t - std::floor(t / 8.f) * 8.f;
    const float up = smooth01((s - 0.15f) / 1.65f), down = smooth01((s - 2.4f) / 5.0f);
    const float sh = up * (1.f - std::pow(down, 0.8f));
    return -0.12f + kWaveAmp[k] * 0.50f * sh;
}
static float Swash() { return SwashAt(BeachTime()); }
// 0.11.0: >0 while the wave runs up the sand, <0 while it drains back (for the foam lace / sheet look)
static float SwashVel() { const float t = BeachTime(); return (SwashAt(t) - SwashAt(std::max(t - 0.1f, 0.f))) * 10.f; }

// ---- looping ambience voices
struct Loop { const char* name; audio::Bus bus; uint32_t h = 0; float g = 0, pan = 0; };
static Loop loops[] = {
    { "amb_wind_calm", audio::B_AMB }, { "amb_wind_strong", audio::B_AMB }, { "amb_grass", audio::B_AMB },
    { "amb_beach", audio::B_AMB }, { "amb_surf_far", audio::B_AMB }, { "amb_rain", audio::B_AMB },
    { "amb_underwater", audio::B_UNDER },
};
enum { L_CALM, L_STRONG, L_GRASS, L_BEACH, L_SURF, L_RAIN, L_UNDER, L_N };
static uint32_t hBreath = 0; static int breathKind = 0;   // 0 none, 1 run, 2 exhausted
static float stepPh = 0, swimPh = 0, birdT = 4.f, bubbleT = 2.f, drownT = 0, hurtT = 0, recoverT = 0;
static bool wasSwim = false, wasDive = false, wasExh = false, wasFall = false;
static float lastHealth = 1.f, shoreD = 999.f, shoreScanT = 0; static V3 shoreDir(0, 0, 1);
static float muffle = 0;

static bool Female() { const int i = g.character ? g.character->index : 0; return i == 1 || i == 3; }   // Aiko, Elena
static void Voice(const char* what, int variants = 0, float gain = 0.8f)
{
    char b[64];
    if (variants > 0) std::snprintf(b, sizeof b, "v%c_%s_%d", Female() ? 'f' : 'm', what, RndI(variants));
    else std::snprintf(b, sizeof b, "v%c_%s", Female() ? 'f' : 'm', what);
    OneShot(Clip(b), audio::B_VOICE, gain, 0.f, 0.03f);
}

// distance to the sea (scanned on rings around the player, twice a second)
static void ScanShore()
{
    float best = 400.f; V3 bd = shoreDir;
    static const float rr[] = { 4, 8, 14, 22, 34, 50, 75, 110, 160, 230, 320 };
    for (float r : rr) {
        for (int a = 0; a < 16; ++a) {
            const float an = a * (2.f * PI / 16.f);
            const V3 d(std::cos(an), 0, std::sin(an));
            const float px = g.pos.x + d.x * r, pz = g.pos.z + d.z * r;
            if (terrain::groundAt(px, pz) < -0.3f && r < best && !LakeAt(px, pz)) { best = r; bd = d; }   // 0.12.3: lakes have no surf
        }
        if (best < 400.f) break;
    }
    if (terrain::groundAt(g.pos.x, g.pos.z) < -0.1f && !LakeAt(g.pos.x, g.pos.z)) best = 0.f;
    shoreD = best; shoreDir = bd;
}

static void ApplyVolumes(bool inGame, bool paused)
{
    audio::SetMaster(g.set.volMaster);
    const float duck = paused ? 0.35f : 1.f;
    audio::SetBusGain(audio::B_AMB, g.set.volAmb * duck * (inGame ? 1.f : 0.f));
    audio::SetBusGain(audio::B_UNDER, g.set.volAmb * duck * (inGame ? 1.f : 0.f));
    audio::SetBusGain(audio::B_SFX, g.set.volSfx * (paused ? 0.f : 1.f));
    audio::SetBusGain(audio::B_VOICE, g.set.volVoice * (paused ? 0.f : 1.f));
    audio::SetBusGain(audio::B_UI, g.set.volSfx);
}

static void Update(float dt, const V3& eye, float camYaw)
{
    StartLoading();
    const bool inGame = g.screen == Screen::Game || g.screen == Screen::Pause || g.screen == Screen::Inventory;
    const bool paused = g.screen != Screen::Game;
    ApplyVolumes(inGame, paused && inGame);
    if (ev.click) { OneShot(Clip("ui_click"), audio::B_UI, 0.5f, 0.f, 0.02f); ev.click = false; }
    if (loadState.load() != 2) { ev = Events(); return; }
    lisPos = eye; lisRight = V3(-std::cos(camYaw), 0, std::sin(camYaw));
    if (!inGame) {
        for (Loop& l : loops) if (l.h) { audio::Stop(l.h, 0.8f); l.h = 0; }
        if (hBreath) { audio::Stop(hBreath, 0.3f); hBreath = 0; breathKind = 0; }
        hBeach = 0; ev = Events(); return;
    }
    const AnimState& as = g.animState;
    // ---- ambience container
    const bool under = g.dive && eye.y < terrain::kSeaLevel - 0.1f;
    muffle += ((under ? 1.f : 0.f) - muffle) * clampf(dt * 6.f, 0.f, 1.f);
    audio::SetMuffle(muffle);
    if ((shoreScanT -= dt) <= 0) { ScanShore(); shoreScanT = 0.5f; }
    const float alt = clampf(g.pos.y / 320.f, 0.f, 1.f);
    const float windy = clampf(0.15f + alt * 0.75f + g.wx.rain * 0.35f + Overcast() * 0.2f, 0.f, 1.f);
    const char* surf = Surface(g.pos.x, g.pos.z);
    const bool grassy = !std::strcmp(surf, "grass") || !std::strcmp(surf, "tallgrass") || !std::strcmp(surf, "drygrass") || !std::strcmp(surf, "moss");
    static float grassAmt = 0; grassAmt += ((grassy ? 1.f : 0.f) - grassAmt) * clampf(dt * 0.8f, 0.f, 1.f);
    const float day = smooth01((g.env.sun.y + 0.05f) / 0.2f);
    float want[L_N] = {};
    want[L_CALM] = 0.45f * (1.f - windy) + 0.15f;
    want[L_STRONG] = 0.75f * smooth01((windy - 0.35f) / 0.55f);
    // grass / leaves in the wind: quiet when calm, swells with the weather's wind (a soft rustle, not a hiss)
    const float windW = clampf(0.25f + 0.6f * g.wx.wind + 0.4f * g.wx.blizzard, 0.f, 1.f);
    want[L_GRASS] = 0.26f * grassAmt * (0.35f + 0.65f * windW) * (1.f - alt * 0.5f) * (1.f - 0.8f * clampf(g.wx.snow, 0.f, 1.f));
    want[L_BEACH] = 0.95f * std::exp(-shoreD / 28.f);
    want[L_SURF] = 0.55f * std::exp(-shoreD / 220.f) * (1.f - 0.6f * std::exp(-shoreD / 28.f));
    want[L_RAIN] = 0.85f * smooth01(g.wx.rain);
    want[L_UNDER] = under ? 0.9f : 0.f;
    if (under) for (int i = 0; i < L_UNDER; ++i) want[i] *= i == L_BEACH || i == L_SURF ? 0.6f : 0.25f;
    (void)day;
    // the sea is to one side: pan the surf toward it
    const float seaPan = clampf(dot(shoreDir, lisRight), -1.f, 1.f) * 0.6f * (shoreD > 1.f ? 1.f : 0.f);
    for (int i = 0; i < L_N; ++i) {
        Loop& l = loops[i];
        l.g += (want[i] - l.g) * clampf(dt * 1.5f, 0.f, 1.f);
        l.pan = (i == L_BEACH || i == L_SURF) ? seaPan : 0.f;
        if (!l.h || !audio::Playing(l.h)) {
            const int c = Clip(l.name);
            if (c >= 0) l.h = audio::Play(c, l.bus, l.g, l.pan, 1.f, true, i == L_BEACH ? 0.f : Rnd() * audio::ClipLength(c) * 0.9f);
            if (i == L_BEACH) hBeach = l.h;
        } else audio::Set(l.h, l.g, l.pan);
    }
    // ---- footsteps: one per foot contact (gait phase 0 and 0.5)
    const bool walking = !g.swim && !g.fall.on && !g.dead && as.speed > 0.15f && !paused;
    const float ph = as.phase;
    if (walking) {
        const bool l0 = stepPh > 0.75f && ph < 0.25f, r0 = stepPh < 0.5f && ph >= 0.5f;
        if (l0 || r0) {
            const float side = l0 ? -1.f : 1.f;
            const V3 rg(std::cos(g.yaw), 0, -std::sin(g.yaw));
            const V3 fp = g.pos + rg * (0.12f * side);
            const char* s = Surface(fp.x, fp.z);
            const bool run = as.speed > 2.4f;
            char b[48]; std::snprintf(b, sizeof b, run ? "run_%s_%d" : "step_%s_%d", s, RndI(run ? 3 : 4));
            const float gain = (run ? 0.75f : 0.5f) * (0.85f + 0.3f * Rnd()) * (g.fpp ? 1.f : 0.8f);
            OneShot(Clip(b), audio::B_SFX, gain, side * 0.12f, 0.06f);
        }
    }
    stepPh = ph;
    // ---- ice axe: the pick biting into the slope (traction) / the spike planted like a cane
    static int axePlants = 0;
    if (as.axePlants != axePlants) {
        axePlants = as.axePlants;
        if (as.climbW > 0.3f && !paused) {
            const char* s = Surface(g.pos.x + std::sin(g.yaw) * 0.6f, g.pos.z + std::cos(g.yaw) * 0.6f);
            const bool hard = !std::strcmp(s, "ice") || !std::strcmp(s, "frozen") || !std::strcmp(s, "rock") || !std::strcmp(s, "slab") || !std::strcmp(s, "wetrock");
            char b[48]; std::snprintf(b, sizeof b, "step_%s_%d", s, RndI(4));
            const float tr = smooth01(as.axeTracW);
            audio::Play(Clip(b), audio::B_SFX, (0.30f + 0.35f * tr) * (g.fpp ? 1.f : 0.8f), 0.15f, (hard ? 1.7f : 1.35f) + (Rnd() - 0.5f) * 0.1f);
        }
    }
    // ---- falling, landing, getting hurt
    if (wasFall && !g.fall.on && !g.swim) ev.land = std::max(ev.land, 7.f);
    wasFall = g.fall.on;
    if (ev.land > 0.f) {
        char b[48]; std::snprintf(b, sizeof b, "land_%s", Surface(g.pos.x, g.pos.z));
        OneShot(Clip(b), audio::B_SFX, clampf(0.5f + ev.land * 0.05f, 0.f, 1.f), 0.f, 0.04f);
        Voice("land", 0, 0.7f);
    }
    if ((hurtT -= dt) < 0) hurtT = 0;
    const bool drowning = g.breath <= 0.f && g.dive;
    if (!drowning && g.stats.health < lastHealth - 0.025f && hurtT <= 0) { ev.hurt = true; }
    if (ev.hurt && hurtT <= 0 && !g.dead) { Voice("hurt", 3, 0.85f); hurtT = 1.2f; }
    lastHealth = g.stats.health;
    // ---- water
    if (g.swim && !wasSwim) ev.splash = std::max(ev.splash, g.splashT > 0.5f ? 2 : 1);
    if (ev.splash) OneShot(ClipV(ev.splash == 2 ? "splash_big" : "splash_small", 3), audio::B_SFX, ev.splash == 2 ? 0.95f : 0.6f, 0.f, 0.05f);
    if (g.swim && !g.dive && !paused) {
        const float sp = as.swimPh;
        if ((swimPh > 0.8f && sp < 0.2f) || (swimPh < 0.5f && sp >= 0.5f)) {
            if (as.swimSpd > 0.15f) OneShot(ClipV("stroke", 4), audio::B_SFX, 0.35f + 0.25f * smooth01(as.swimSpd / 1.7f), 0.f, 0.06f);
        }
        swimPh = sp;
    }
    if (g.dive && !wasDive) { OneShot(ClipV("splash_small", 3), audio::B_SFX, 0.45f); OneShot(ClipV("bubbles", 3), audio::B_UNDER, 0.6f); bubbleT = 2.5f; }
    if (g.dive && (bubbleT -= dt) <= 0) { OneShot(ClipV("bubbles", 3), audio::B_UNDER, 0.25f + 0.3f * Rnd()); bubbleT = 2.f + Rnd() * 3.f; }
    if (!g.dive && wasDive && g.swim && g.breath < 0.7f) Voice("gasp", 0, 0.85f);
    if (drowning && (drownT -= dt) <= 0) { Voice("drown", 0, 0.8f); drownT = 3.5f; }
    wasSwim = g.swim; wasDive = g.dive;
    // no running / exhausted / recovering breath sounds (removed in 0.9.0 by request); stop any old loop
    if (hBreath) { audio::Stop(hBreath, 0.3f); hBreath = 0; breathKind = 0; }
    (void)recoverT; (void)wasExh;
    // ---- eating, drinking
    if (ev.eat) OneShot(ClipV("eat", 2), audio::B_SFX, 0.7f);
    if (ev.drink) OneShot(ClipV("drink", 2), audio::B_SFX, 0.7f);
    // ---- birds the player cannot see: songbirds over the tundra by day, gulls along the coast, a raven now and then
    if (!paused && !under && (birdT -= dt) <= 0) {
        birdT = 3.f + Rnd() * 9.f * (1.f + 2.f * g.wx.rain);
        const float daylight = smooth01((g.env.sun.y + 0.02f) / 0.15f);
        if (daylight > 0.2f && g.wx.rain < 0.6f) {
            const float an = Rnd() * 2.f * PI, r = 25.f + Rnd() * 90.f;
            const V3 p = g.pos + V3(std::cos(an) * r, 6.f + Rnd() * 20.f, std::sin(an) * r);
            float gn, pn; Positional(p, 18.f, gn, pn);
            const float coast = std::exp(-shoreD / 120.f);
            const float roll = Rnd();
            if (roll < coast * 0.75f) OneShot(ClipV("gull", 4), audio::B_AMB, gn * 0.9f, pn, 0.08f);
            else if (roll < 0.9f && g.pos.y < 32.f) OneShot(Rnd() < 0.55f ? ClipV("bird_song", 5) : ClipV("bird_chirp", 4), audio::B_AMB, gn * 0.8f * daylight, pn, 0.06f);
            else OneShot(ClipV("raven", 2), audio::B_AMB, gn * 0.8f, pn, 0.05f);
        }
    }
    ev = Events();
}

} // namespace gaud
