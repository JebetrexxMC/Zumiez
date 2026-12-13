// Zumiez - native Android game (NativeActivity, OpenGL ES 3.0).
// Main menu (Play / New Game / Settings / Quit) on an empty black background, character select, settings,
// a terrain-only open world with streamed grass and sun rays, realistic MakeHuman-based characters (>100k vertices each)
// with procedural + motion-capture animation, survival stats, a hotbar + inventory, a radar and touch controls.
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <android/window.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <time.h>
#include <unistd.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <atomic>
#include <thread>
#include <cctype>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"

#include "gl_util.h"
#include "shaders.h"
#include "audio.h"
#include "zmath.h"
#include "character.h"
#include "terrain.h"
#include "ui.h"
#include "grass.h"
#include "clouds.h"
#include "props.h"
#include "pack.h"
#include "tips.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef EGL_OPENGL_ES3_BIT_KHR
#define EGL_OPENGL_ES3_BIT_KHR 0x0040
#endif

static const char* kVersion = "v0.12.9";

// ============================================================================ characters roster
struct CharInfo { const char* file; const char* name; const char* desc; };
static const CharInfo kRoster[] = {
    { "Marcus", "MARCUS", "Mechanic. Work overalls, short hair." },
    { "Aiko", "AIKO", "Designer. Casual outfit, bob cut." },
    { "Dante", "DANTE", "Musician. Striped shirt, denim." },
    { "Elena", "ELENA", "Runner. Sportswear, ponytail." },
};
static constexpr int kRosterN = 4;

// ============================================================================ settings
struct Settings {
    int resScale = 2;      // 0: 50%, 1: 75%, 2: 100%
    int lod = 2;           // 0 low (_lod1 mesh), 1 high (_high), 2 ultra (full mesh)
    int shadows = 2;       // 0 off, 1 low, 2 high, 3 ultra
    int aa = 1;            // 0 off, 1 FXAA, 2 MSAA 2x, 3 MSAA 4x, 4 SMAA (0.11.0, morphological edge AA in the post pass)
    int fps = 1;           // frame rate: 0: 30, 1: 60, 2: 120 fps
    int vsync = 1;
    int view = 0;          // world streaming distance: 0: 450 m, 1: 1 km, 2: 2 km, 3: 4.5 km
    float bright = 0.5f, contrast = 0.5f, sat = 0.5f;
    float sens = 0.5f; int invertY = 0; float joySize = 0.5f; int leftHanded = 0;
    int fppDefault = 0;    // 0 third person (shoulder), 1 first person
    int shoulder = 0;      // 0 right shoulder, 1 left shoulder
    int headBob = 1;
    int dayLen = 1;        // 0: 12 min, 1: 24 min, 2: 48 min, 3: 96 min per full day
    int startTime = 0;     // new game: 0 morning, 1 noon, 2 evening, 3 night
    int season = 0;        // 0.12.6: 0 follows the calendar, 1 always spring, 2 summer, 3 autumn, 4 winter
    int seasonLen = 1;     // game days per season: 0: 3, 1: 7, 2: 14
    int clouds = 2;                   // 0 off, 1 low (16 steps, 1/3 res), 2 high (32 steps, 1/2 res), 3 ultra (64 steps, 6 light steps)
    int preset = 3;        // graphics preset: 0 performance (shader effects off), 1 low, 2 medium, 3 high, 4 ultra, 5 custom
    int dof = 1;           // depth of field: 0 off, 1 low, 2 high
    int look = 0;          // post-processing look: 0 natural, 1 cinematic, 2 horror, 3 open world (vivid, crisp)
    int sharpen = 1, grain = 0;
    int dusk = 0;          // always dusk (off: the normal day / night cycle, misty moonlit nights): the clock stays at sunset turning to night, misty, the full moon up
    float fov = 0.5f; int showFps = 0;
    int dynPerf = 1;       // adaptive performance: keeps the chosen frame rate by lowering the render scale / effects
    int anim = 1;          // run animation: 0 procedural, 1 motion capture (retargeted)
    int grassQ = 2;        // grass quality: 0 off, 1 low, 2 medium, 3 high, 4 ultra
    int grassDist = 1;     // grass streaming distance: 30 / 60 / 100 / 150 m
    int rays = 2;          // sun rays: 0 off, 1 low, 2 high
    float volMaster = 0.8f, volAmb = 0.8f, volSfx = 0.8f, volVoice = 0.8f;   // audio
    // ---- 0.11.0 graphics
    int vignette = 1;      // 0 off, 1 subtle (natural lens fall-off), 2 medium
    int upscale = 1;       // render scale below 100%: 0 bilinear, 1 FSR 1.0 style (edge-adaptive upscale + sharpening)
    int frameGen = 0;      // 0 off, 1 2x: every other frame re-projected from the last one with depth (lag helper)
    int fxPreset = 1;      // 0.12.8 shader FX preset (assets/Shaders): 0 off, 1 Zumiez, 2 Once Human, 3 Improved Visual
    float fxMix = 1.f;     // 0.12.8 strength of the shader FX preset (0..1)
    int texQ = 3;          // 0.12.0 texture quality (all world + character textures): 0 64 px (PERFORMANCE), 1 128 (LOW), 2 256 (MEDIUM), 3 512 (HIGH), 4 1024 (ULTRA)
    int ssr = 1;           // screen-space reflections on water / puddles / wet ground: 0 off, 1 low, 2 high
    int tonemap = 0;       // 0 ACES, 1 filmic (Hable), 2 Reinhard
    int farShadows = 1;    // terrain shadows to the horizon (hills shadow the valleys at sunrise / sunset)
    int contactSh = 1;     // screen-space contact shadows (small, sharp shadows where things touch the ground)
    int rtgi = 0;          // screen-space ray-traced global illumination (bounce light + AO): 0 off, 1 low, 2 high
    int heatHaze = 1;      // heat shimmer over hot ground in summer weather
    int dither = 1;        // dithered see-through when the camera gets very close to the character / plants
    int volFog = 1;        // volumetric fog with light shafts from the shadow maps: 0 off, 1 low, 2 high
    int scatterAtm = 1;    // atmospheric scattering (blue Rayleigh haze, warm Mie glow toward the sun)
};


// ============================================================================ app state
enum class Screen { Menu, CharSelect, Settings, Game, Pause, Inventory, Map };

struct Pointer { int id; float sx, sy, x, y, lx, ly; int role; double t0; float moved; };
enum { ROLE_UI = 0, ROLE_JOY = 1, ROLE_LOOK = 2 };

struct PackGpu { unsigned vao = 0, vbo = 0, ibo = 0; int n = 0; };
struct GpuModel {
    ZModel model;
    Animator anim;
    int index = -1, lod = -1;
    // 0.12.5: the backpack fitted to this body (bind-pose model space, rigidly skinned to spine_03)
    pack::Fit fit; pack::Frame axeSlot; PackGpu pack;
    std::vector<std::pair<std::string, GLuint>> textures;
    bool ok = false;
};

// ---- survival items
enum { IT_NONE = 0, IT_WATER, IT_APPLE, IT_BEANS, IT_BANDAGE, IT_ICEAXE, IT_COUNT };
struct ItemInfo { const char* name; const char* desc; int icon; int stack; };
static const ItemInfo kItems[IT_COUNT] = {
    { "", "", -1, 0 },
    { "WATER BOTTLE", "Clean drinking water. +35% hydration.", 22, 3 },
    { "APPLE", "Fresh and juicy. +15% food, +5% hydration.", 23, 5 },
    { "CANNED BEANS", "Filling meal. +35% food.", 24, 3 },
    { "BANDAGE", "Stops bleeding. Restores blood and health.", 25, 4 },
    { "ICE AXE", "Hold it to climb slopes that are too steep to walk up.", 28, 1 },
};
// how the item is held: 1 right hand, 2 both hands, 3 ice axe
static int HoldKind(int id) { return id == IT_BEANS ? 2 : id == IT_ICEAXE ? 3 : id > IT_NONE && id < IT_COUNT ? 1 : 0; }
static const char* UseVerb(int id) { return id == IT_WATER ? "DRINK" : id == IT_APPLE || id == IT_BEANS ? "EAT" : id == IT_BANDAGE ? "USE" : nullptr; }
struct WorldItem { int id, n; V3 p; float yaw; };
struct Slot { int id = 0, n = 0; };
constexpr int kHotbar = 7, kBagCols = 8, kBagRows = 4, kBag = kBagCols * kBagRows;
struct Stats { float hydration = 1, food = 1, energy = 1, blood = 1, health = 1, temp = 36.8f; };

struct App {
    ZClip runClip;                 // motion-capture run (assets/anim/run.zanim, CMU mocap 35_22)
    android_app* app = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY; EGLSurface surf = EGL_NO_SURFACE; EGLContext ctx = EGL_NO_CONTEXT; EGLConfig cfg = nullptr;
    int W = 0, H = 0;
    bool glReady = false, focused = false, visible = false;
    std::string dataDir;

    // GL resources
    GLuint progSkin = 0, progShadow = 0, progTerrain = 0, progSky = 0, progPost = 0, progGrass = 0, progRadar = 0, progCloud = 0;
    GLuint cloudFbo = 0, cloudTex = 0, noiseTex = 0; int cloudW = 0, cloudH = 0;
    // cloud shadow map: how much sunlight the clouds let through, on a 256 x 256 grid of sun rays around the camera
    GLuint progCloudSh = 0, cloudShFbo = 0, cloudShTex = 0; float cloudShX = 0, cloudShZ = 0; bool cloudShOk = false;
    unsigned cloudShReads = 0; float sunLitT = 1.f, sunLit = 1.f;   // 0.12.6: sunlight through the clouds at the player (for the shadow fade)
    GLuint grassVao = 0, grassMesh = 0, grassIbo = 0, grassTex = 0; GLsizei grassIdx = 0;
    std::unordered_map<long long, grass::Tile> grassTiles;
    GLuint radarTex = 0; float radarX = 1e9f, radarZ = 1e9f;
    GLuint emptyVao = 0, terrainVao = 0;
    GLuint progUnderBg = 0, progWater = 0, waterVao = 0, waterVbo = 0, waterIbo = 0; GLsizei waterIdx = 0;
    GLuint terrainIbo5[5] = { 0, 0, 0, 0, 0 }; GLsizei terrainIdx5[5] = { 0, 0, 0, 0, 0 };
    std::unordered_map<long long, terrain::Chunk> chunks;
    GLuint shadowFbo = 0, shadowTex = 0; int shadowSize = 0;
    // world shadow map (trees, rocks, flowers, corals, character over ~80 m), see RenderScene
    GLuint wshFbo = 0, wshTex = 0; int wshSize = 0; bool wshOk = false; M4 wshVP; GLuint progScatterSh = 0, progTreeSh = 0, progGrassSh = 0;
    // 0.11.0: far terrain shadow map (horizon shadows), screen-space reflection history, FSR upscale
    GLuint fshFbo = 0, fshTex = 0, progTerrainSh = 0; int fshSize = 0; bool fshOk = false; M4 fshVP; V3 fshSun, fshCtr; int fshAge = 999;
    GLuint sceneDepthB = 0, ssrFbo = 0, ssrTex = 0; int ssrW = 0, ssrH = 0; bool ssrOk = false; M4 ssrVP; float ssrNear = 0.08f, ssrFar = 1000.f;
    GLuint postFbo = 0, postTex = 0, progFsr = 0; int postW = 0, postH = 0;
    GLuint riverTex = 0; float riverXf[4] = { 0, 0, 0, 0 };   // 0.11.0 river mask (rivers vs. open sea)
    GLuint progFrameGen = 0; M4 fgVP; bool fgOk = false; int fgPhase = 0;   // 0.11.0 frame generation
    // adaptive performance: render scale multiplier (0.5..1) and effect level (0 full .. 3 lightest), driven by frame time
    bool freshSettings = false; int gpuTier = 1;
    std::atomic<int> thermal{ 0 };   // 0 cool .. 3 severe (thermal monitor thread)
    struct Perf { float scale = 1.f; int level = 0; double avg = 0, busy = 0, lastChange = 0, lastDrop = -100, avgStart = 0, ceil = 0, missT = 0, lastRaise = -100, holdUntil = 0; int fpsSet = -1; uint32_t frame = 0; } perf;
    GLuint sceneFbo = 0, sceneTex = 0, sceneDepth = 0, msFbo = 0, msColor = 0, msDepth = 0; int sceneW = 0, sceneH = 0, sceneSamples = 0;
    float maxAniso = 0;
    UI ui;

    // game
    Settings set, edit;
    Screen screen = Screen::Menu, settingsReturn = Screen::Menu;
    bool hideHud = false;             // clean shots (tools)
    int settingsTab = 0; int dropOpen = -1;   // open settings dropdown (row index) or -1
    std::unique_ptr<GpuModel> character;
    int charIndex = 0, selectIndex = 0;
    int pendingLoad = -1; int loadingFrames = 0; Screen afterLoad = Screen::Game;
    // loading screen: entering the world shows it for 24 s + 20 ticks (20 ticks = 1 s); tips change every 9 s + 20 ticks
    bool loading = false; float loadT = 0, loadDur = 0; int tipIdx = 0, tipStep = 1; bool fastLoad = false;
    GLuint loadTex = 0, flareTex = 0, moonTex = 0, fogNoiseTex = 0, progBlit = 0; int loadTexW = 1, loadTexH = 1;
    V3 pos; float yaw = 0, speed = 0, turnRate = 0;
    AnimState animState; Pose pose;
    float camYaw = PI, camPitch = rad(14.f), camDist = 3.2f;
    bool fpp = false;                 // first person view
    float tod = 8.f;                  // time of day, hours
    float bobPh = 0, bobAmt = 0;      // camera head bob
    float skyTime = 0;
    float footG[2] = { 0, 0 };
    struct Env { V3 sun, moon, light, lightCol, sky, gnd, fog, zenith; float night = 0, day = 1, shadowW = 1, mood = 0, mist = 0, dayFog = 0; } env;
    float previewYaw = 0;
    double lastTime = 0, saveTimer = 0;
    float fpsAcc = 0; int fpsFrames = 0; float fpsShown = 0;
    bool hasSave = false;
    float menuFade = 0;

    // input
    std::vector<Pointer> ptrs;
    float lookDX = 0, lookDY = 0, dragDX = 0, dragDY = 0; float settingsScroll = 0;
    int joyId = -1; float joyBaseX = 0, joyBaseY = 0, joyX = 0, joyY = 0;
    Rect hudPause, hudCam, hudHot[kHotbar + 1], hudRespawn;
    std::vector<Rect> hudAct;         // action buttons next to the crosshair (last frame)
    float radarCx = 0, radarCy = 0, radarR = 0;
    // map screen (0.10.0): view centre, metres per screen pixel, weather radar layer; the waypoint
    float mapCX = 0, mapCZ = 0, mapMpp = 1.2f; bool mapWx = true; float mapPinch = 0;
    bool wpOn = false; V3 wp; M4 hudVP; bool hudVPok = false;
    GLuint progMap = 0, progMapWx = 0;

    // survival
    Stats stats;
    bool dead = false;
    int pauseSel = 0;                 // highlighted pause menu entry
    float blur = 0;                   // pause background blur 0..1
    // falling / ragdoll: the body tumbles as one rigid piece (hips = centre) while the animator makes the limbs limp
    float swimLean = 0;
    bool swim = false; float drownToastT = 0, splashT = 0;   // swimming in the sea
    bool dive = false; float breath = 1.f, diveY = -1.3f, divePitch = 0;   // diving under the surface
    struct Fall { bool on = false; V3 c, vel, w; Q q; float startY = 0, topY = 0, stillT = 0, upT = 0, flail = 0; } fall;
    Slot hotbar[kHotbar], bag[kBag];
    int hotSel = 0;                  // selected hotbar slot
    int invSel = -1;                 // inventory selection: 0..31 bag, 32..38 hotbar
    float invYaw = 0;
    std::string toast; float toastT = 0;
    // items in the hands / on the ground
    GLuint progPropShadow = 0;        // 0.12.5: depth-only pass for the backpack
    bool packOn = true;               // 0.12.5: the backpack is worn (always in the game; previews may switch it off)
    GLuint progProp = 0, progScatter = 0, progTree = 0, progSnow = 0;
    struct PropGpu { GLuint vao = 0, vbo = 0, ibo = 0; GLsizei n = 0; } props[IT_COUNT];
    int held = -1;                    // hotbar slot in the hands (-1 none)
    int heldPreview = 0;              // item shown in the hands outside the game (harness / previews)
    float useT = -1;                  // eating / drinking progress 0..1
    std::vector<WorldItem> drops; int nearDrop = -1;
    float steepToastT = 0;
    // weather: rain on some days, wet ground, mud puddles that dry over ~3 game hours (with a little steam)
    struct Weather {
        double hours = 8.0;                 // game hours since the world began (day * 24 + time of day)
        double rainStart = -1, rainEnd = -1; int rolledDay = -1;
        float rain = 0;                     // current intensity 0..1 (smoothed)
        float wet = 0, puddle = 0;          // ground wetness, puddle fill 0..1
        float sinceRain = 99.f;             // game hours since the rain stopped
        float cov = 0.3f;                   // cloud cover 0 (clear) .. 1 (overcast), smoothed toward the forecast
        float fog = 0, heat = 0;            // 0.10.0: local fog and summer heat 0..1 (from the regional weather field)
        // 0.11.0: snow. Cold spells (some days) turn the showers to snow, first on the peaks; it settles and melts
        float temp = 15.f, snowFall = 0.f, snow = 0.f, snowY = 400.f, blizzard = 0.f;
        float wind = 0.5f, windDir = 0.4f;   // wind strength 0..~2 and direction (radians), from the weather
    } wx;
    // weather map for the clouds (48 km square around the player, rebuilt every 1.5 s) and the map screen
    GLuint wxTex = 0; float wxCX = 0, wxCZ = 0, wxHere = 0; double wxBuiltAt = -1;
    // cloud temporal history (ping-pong) for the reprojection pass
    GLuint cloudHistFbo[2] = { 0, 0 }, cloudHistTex[2] = { 0, 0 }; int cloudHistIdx = 0; bool cloudHistOk = false;
    GLuint progCloudTAA = 0; M4 cloudPrevVP;
    double cloudClock = 0.0;   // 0.11.0: wind-driven cloud clock (seconds of drift)
    struct Steam { V3 p; float t, life, size; };
    std::vector<Steam> steam; float steamAcc = 0;
    GLuint progRain = 0, progSteam = 0, steamVbo = 0, steamVao = 0;
    GLuint terrTex[4] = { 0, 0, 0, 0 };   // grass, meadow, dirt (DayZ), rock
};
static App g;

// ---- weather (rain is rolled once per game day: ~35% of days, starting at a random hour, lasting 1-3 hours)
static uint32_t WxHash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float WxRand(uint32_t a, uint32_t b) { return (WxHash(a * 0x9E3779B9U + WxHash(b + 0x632BE5ABU)) & 0xFFFFFF) / 16777216.f; }
// Weather fronts: the cloud cover follows a slow random forecast over game hours (2 octaves of value noise, ~7 h
// and ~2.5 h), so the sky drifts between clear, fair-weather cumulus, broken cloud and overcast; rain showers pull
// the cover up to overcast before they start and it breaks up again after them (shafts of sun through the gaps).
static float WxSmoothNoise(double h, double cell, uint32_t salt)
{
    const double c = h / cell; const double i = std::floor(c); float f = (float)(c - i);
    f = f * f * (3.f - 2.f * f);
    return lerpf(WxRand((uint32_t)(int64_t)i, salt), WxRand((uint32_t)(int64_t)(i + 1), salt), f);
}
static float g_covOverride = -1.f;   // test harness: fixed cloud cover
static float g_rainOverride = -1.f;  // test harness: fixed rain
static float g_fogOverride = -1.f, g_heatOverride = -1.f;   // test harness: fixed fog / summer heat
// ---- regional weather (0.10.0). The weather is a field over the world that drifts with the wind (~3.5 km per game
// hour toward the east-north-east): big humid systems (~9 km) carry cloud and rain, a finer octave (~3 km) breaks
// them into separate showers, and dry high-pressure spells are clear, hot summer weather. So it can be raining over
// the next valley and sunny here; the map's weather radar and the forecast read the same field.
enum { WX_FINE = 0, WX_CLOUDY, WX_FOG, WX_RAIN, WX_SUMMER };
struct WxSample { float cover, rain, fog, heat, humid; int kind; };
static float WxNoise3(double x, double y, double t, uint32_t salt)
{
    const double fx0 = std::floor(x), fy0 = std::floor(y), ft0 = std::floor(t);
    float fx = (float)(x - fx0), fy = (float)(y - fy0), ft = (float)(t - ft0);
    fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy); ft = ft * ft * (3.f - 2.f * ft);
    const int64_t ix = (int64_t)fx0, iy = (int64_t)fy0, it = (int64_t)ft0;
    auto r = [&](int64_t a, int64_t b, int64_t c) {
        return WxRand((uint32_t)(a * 73856093LL) ^ (uint32_t)(b * 19349663LL), (uint32_t)(c * 83492791LL) + salt);
    };
    float v[2];
    for (int k = 0; k < 2; ++k) {
        const float a = lerpf(r(ix, iy, it + k), r(ix + 1, iy, it + k), fx);
        const float b = lerpf(r(ix, iy + 1, it + k), r(ix + 1, iy + 1, it + k), fx);
        v[k] = lerpf(a, b, fy);
    }
    return lerpf(v[0], v[1], ft);
}
static WxSample WxField(float x, float z, double hours)
{
    const double wx = x - hours * 3200.0, wz = z - hours * 1300.0;   // the weather drifts with the wind
    float humid = WxNoise3(wx / 9000.0, wz / 9000.0, hours / 9.0, 31u) * 0.58f
                + WxNoise3(wx / 3200.0, wz / 3200.0, hours / 4.0, 32u) * 0.30f
                + WxNoise3(wx / 1100.0, wz / 1100.0, hours / 2.0, 33u) * 0.12f;
    // summer spells: some days a big high sits over the land (hot, dry, clear)
    const float spell = smooth01((WxSmoothNoise(hours, 30.0, 34u) - 0.62f) / 0.18f);
    humid -= 0.16f * spell;
    WxSample s;
    s.humid = humid;
    s.cover = smooth01((humid - 0.22f) / 0.52f);
    s.rain = smooth01((humid - 0.66f) / 0.08f);
    s.heat = clampf(smooth01((0.40f - humid) / 0.12f) * (0.4f + 0.6f * spell) + spell * 0.25f, 0.f, 1.f);
    // fog banks: moist air that is not raining, thickest in the early morning and evening, burnt off by summer heat
    const double th = std::fmod(hours, 24.0);
    const float morning = 0.55f + 0.45f * std::cos((float)(th - 6.0) / 24.f * 2.f * PI);
    const float fb = WxNoise3(wx / 4200.0 + 7.0, wz / 4200.0 - 3.0, hours / 5.0, 35u);
    s.fog = clampf(smooth01((fb - 0.52f) / 0.16f) * smooth01((humid - 0.40f) / 0.12f) * (1.f - s.rain * 0.7f) * (1.f - s.heat) * morning, 0.f, 1.f);
    if (hours < 24.0 + 14.0) { s.rain = 0.f; s.cover = std::min(s.cover, 0.42f); s.fog *= 0.5f; }   // the first look around is fair
    if (g.set.dusk) { s.rain = 0.f; s.cover = 0.62f; s.heat = 0.f; }
    s.kind = s.rain > 0.3f ? WX_RAIN : s.heat > 0.5f ? WX_SUMMER : s.fog > 0.45f ? WX_FOG : s.cover > 0.55f ? WX_CLOUDY : WX_FINE;
    return s;
}
static const char* WxName(int k)
{
    static const char* n[] = { "FINE", "CLOUDY", "FOG", "RAIN", "SUMMER" };
    return n[std::max(0, std::min(4, k))];
}
// air temperature in C at a place and time (for the forecast)
// ---- seasons (0.12.6). The year turns with the game days: summer (a new world starts in early summer), autumn, winter,
// spring, `seasonLen` days each; over the last day of a season it blends into the next one. The settings can hold
// one season. Weights: w[0] spring, w[1] summer, w[2] autumn, w[3] winter (they add up to 1).
static int g_seasonOverride = -1;   // test harness: 0 spring .. 3 winter
static void SeasonWeights(double hours, float w[4])
{
    w[0] = w[1] = w[2] = w[3] = 0.f;
    const int fixed = g_seasonOverride >= 0 ? g_seasonOverride : g.set.season > 0 ? g.set.season - 1 : -1;
    if (fixed >= 0) { w[std::clamp(fixed, 0, 3)] = 1.f; return; }
    static const float kLen[3] = { 3.f, 7.f, 14.f };
    const float L = kLen[std::clamp(g.set.seasonLen, 0, 2)];
    const double pos = std::max(0.0, hours / 24.0 - 1.0) / L;     // seasons since day 1
    const int i = (int)std::floor(pos);
    const float f = (float)(pos - i);
    const int cur = (1 + i) % 4, nxt = (2 + i) % 4;                 // 1 summer -> 2 autumn -> 3 winter -> 0 spring
    const float b = smooth01((f - (1.f - 1.f / L)) * L);            // blend over the last day
    w[cur] += 1.f - b; w[nxt] += b;
}
static int SeasonNow(double hours) { float w[4]; SeasonWeights(hours, w); int k = 0; for (int i = 1; i < 4; ++i) if (w[i] > w[k]) k = i; return k; }
static float WxTemp(const WxSample& s, double hours)
{
    float sw[4]; SeasonWeights(hours, sw);
    const float seasonT = -2.5f * sw[0] + 2.f * sw[1] - 5.f * sw[2] - 19.f * sw[3];   // winter: freezing most days
    const float th = (float)std::fmod(hours, 24.0);
    // cold spells (0.11.0): a slow ~2 day noise; on the coldest days showers fall as snow (first on the mountains)
    const float cold = smooth01((WxSmoothNoise(hours, 44.0, 36u) - 0.58f) / 0.24f) * (hours < 24.0 * 3 ? 0.f : 1.f);
    return seasonT + 15.f + 9.f * s.heat * (1.f - cold) * (sw[1] + 0.3f * sw[0]) + 5.f * std::cos((th - 15.f) / 24.f * 2.f * PI) - 4.f * s.rain - 2.5f * s.fog - 2.f * s.cover - 17.f * cold;
}
static const float kLapse = 0.012f / terrain::kLandV;   // C per metre (0.12.0: the small world's hills are ~6x lower, so the lapse is ~6x stronger)
static float g_snowOverride = -1.f;   // test harness: fixed snow cover (and snowfall)
// 0 .. 1: how overcast the sky is (grey light, no sharp shadows)
static float Overcast() { return smooth01((g.wx.cov - 0.62f) / 0.33f); }
static void ResetWeather()
{
    App::Weather& w = g.wx; w = App::Weather();
    w.hours = 24.0 + g.tod;            // day 1; the first day of a world is always dry, so the first look around is sunny
    w.rolledDay = 1;
    { const WxSample s = WxField(g.pos.x, g.pos.z, w.hours); w.cov = 0.08f + 0.88f * s.cover; w.fog = s.fog; w.heat = s.heat; }
    g.steam.clear();
}
static void SaveWeather(FILE* f)
{
    const App::Weather& w = g.wx;
    std::fprintf(f, " %f %f %f %d %f %f %f %f", w.hours, w.rainStart, w.rainEnd, w.rolledDay, w.rain, w.wet, w.puddle, w.sinceRain);
}
static bool LoadWeather(FILE* f)
{
    App::Weather w;
    if (std::fscanf(f, "%lf %lf %lf %d %f %f %f %f", &w.hours, &w.rainStart, &w.rainEnd, &w.rolledDay, &w.rain, &w.wet, &w.puddle, &w.sinceRain) != 8) return false;
    w.rain = clampf(w.rain, 0, 1); w.wet = clampf(w.wet, 0, 1); w.puddle = clampf(w.puddle, 0, 1);
    { const WxSample s = WxField(g.pos.x, g.pos.z, w.hours); w.cov = 0.08f + 0.88f * s.cover; w.fog = s.fog; w.heat = s.heat; }
    g.wx = w;
    return true;
}
// advance by dt real seconds (dh game hours)
static void UpdateWeather(float dh)
{
    App::Weather& w = g.wx;
    w.hours += dh;
    // keep the clock and the weather day in step (the clock may have been set from a save or a setting)
    const int day = (int)std::floor(w.hours / 24.0);
    if (std::fabs(std::fmod(w.hours, 24.0) - g.tod) > 0.01) w.hours = day * 24.0 + g.tod;
    w.rolledDay = day;
    // the weather here, from the regional field: walking (or the wind) carries you into and out of showers
    WxSample here = WxField(g.pos.x, g.pos.z, w.hours);
    {   // 0.12.6 seasons: hot spells only in summer; greyer skies in autumn and winter
        float sw[4]; SeasonWeights(w.hours, sw);
        here.heat *= sw[1] + 0.3f * sw[0];
        here.cover = clampf(here.cover + 0.22f * sw[2] + 0.16f * sw[3], 0.f, 1.f);
    }
    float want = g.set.dusk || g_covOverride >= 0.f ? 0.f : here.rain * (0.55f + 0.45f * here.rain);
    if (g_rainOverride >= 0.f) want = g_rainOverride;
    w.rain += clampf(want - w.rain, -dh * 6.f, dh * 6.f);
    w.fog += clampf(here.fog - w.fog, -dh * 2.f, dh * 2.f);
    w.heat += clampf(here.heat - w.heat, -dh * 1.f, dh * 1.f);
    if (dh > 0.5f) { w.fog = here.fog; w.heat = here.heat; w.rain = want; }
    if (g_fogOverride >= 0.f) w.fog = g_fogOverride;
    if (g_heatOverride >= 0.f) w.heat = g_heatOverride;
    // clouds gather or break up over ~1.5 game hours (a clock jump in the settings snaps them)
    float cw = g_covOverride >= 0.f ? g_covOverride : 0.08f + 0.88f * here.cover;
    if (g.set.dusk && g_covOverride < 0.f) cw = 0.62f;   // always dusk: cloudy, but never raining
    w.cov = dh > 0.5f ? cw : w.cov + clampf(cw - w.cov, -dh * 0.7f, dh * 0.7f);
    if (w.rain > 0.05f) {
        w.wet = std::min(1.f, w.wet + dh * 4.f * w.rain);          // soaked in ~15 game minutes
        w.puddle = std::min(1.f, w.puddle + dh * 1.1f * w.rain);   // puddles fill in about an hour (they never grow past their hollows)
        w.sinceRain = 0;
    } else {
        w.sinceRain += dh;
        w.puddle = std::max(0.f, w.puddle - dh / 3.f);             // dry in ~3 game hours
        w.wet = std::max(0.f, w.wet - dh / 2.5f);
    }
    // ---- temperature, snow (0.11.0)
    const float t0 = WxTemp(here, w.hours);                               // at sea level
    const float ground = std::max(0.f, terrain::groundAt(g.pos.x, g.pos.z));
    w.temp = t0 - kLapse * std::max(ground, g.pos.y);
    w.snowY = (t0 - 0.8f) / kLapse;                                       // the altitude where it is ~freezing
    const float cold = smooth01((1.5f - w.temp) / 3.f);
    float fallWant = cold * std::max(want, w.temp < -2.f ? smooth01((w.cov - 0.72f) / 0.2f) * 0.35f : 0.f);
    if (g_snowOverride >= 0.f) { fallWant = g_snowOverride; w.snowY = -50.f; w.temp = -4.f; }
    w.snowFall += clampf(fallWant - w.snowFall, -dh * 6.f, dh * 6.f);
    if (dh > 0.5f) w.snowFall = fallWant;
    if (w.snowFall > 0.02f) w.snow = std::min(1.f, w.snow + dh * 1.4f * w.snowFall);   // a white cover in ~45 game minutes
    else w.snow = std::max(0.f, w.snow - dh * (0.04f + 0.06f * std::max(0.f, w.temp)));  // melts slowly above freezing
    {   // 0.12.6: in winter an old snow cover lies on the cold ground all season (melts in a thaw and in spring)
        float sw[4]; SeasonWeights(w.hours, sw);
        const float floorS = sw[3] * 0.55f * smooth01((3.f - w.temp) / 4.f);
        if (w.snow < floorS) w.snow = std::min(floorS, w.snow + std::max(dh, 0.f) * 0.5f + (dh > 0.5f ? 1.f : 0.f));
    }
    if (g_snowOverride >= 0.f) { w.snow = std::min(1.f, g_snowOverride * 1.5f); w.snowFall = g_snowOverride; }
    // harsh snow: now and then in a heavy snowfall the wind picks up into a blizzard
    const float bz = smooth01((WxSmoothNoise(w.hours, 1.3, 37u) - 0.55f) / 0.2f) * smooth01((w.snowFall - 0.45f) / 0.3f);
    w.blizzard += clampf(bz - w.blizzard, -dh * 3.f, dh * 3.f);
    // ---- wind (0.11.0): direction drifts slowly, stronger under cloud, in showers, on the peaks and in a blizzard
    w.windDir = 0.38f + (WxSmoothNoise(w.hours, 9.0, 38u) - 0.5f) * 1.6f;
    const float alt = clampf(ground / 420.f, 0.f, 1.f);
    w.wind = 0.35f + 0.35f * w.cov + 0.8f * w.rain + 0.4f * alt + 1.1f * w.blizzard;
    w.rain = std::max(0.f, w.rain - w.snowFall * 1.2f);                   // falls as snow instead of rain (puddles stop)
}
// same puddle mask as the terrain shader (hash noise in world metres): > 0 inside a puddle
static float PuddleNoise(float x, float z)
{
    auto h21 = [](float px, float py) { return terrain::hash2((int)std::floor(px), (int)std::floor(py)); };
    auto vn = [&](float px, float py) {
        const float ix = std::floor(px), iy = std::floor(py); float fx = px - ix, fy = py - iy;
        fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
        return lerpf(lerpf(h21(ix, iy), h21(ix + 1, iy), fx), lerpf(h21(ix, iy + 1), h21(ix + 1, iy + 1), fx), fy);
    };
    return vn(x * 0.16f, z * 0.16f) * 0.65f + vn(x * 0.55f + 7.1f, z * 0.55f - 3.3f) * 0.35f;
}

static double Now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

// ============================================================================ files
static std::vector<uint8_t> LoadAsset(const std::string& path)
{
    std::vector<uint8_t> d;
    AAsset* a = AAssetManager_open(g.app->activity->assetManager, path.c_str(), AASSET_MODE_BUFFER);
    if (!a) { ZERR("missing asset %s", path.c_str()); return d; }
    d.resize(AAsset_getLength(a));
    AAsset_read(a, d.data(), d.size());
    AAsset_close(a);
    return d;
}
// 0.12.0: texture quality tiers. Tools/textures/make_tiers.py writes every world / character texture into
// assets/tex1024, tex512, tex256, tex128 and tex64 (longest side, per array layer) and lists them in tiers.txt;
// a listed texture is always loaded from the folder of the TEXTURE QUALITY setting.
static int TexTierPx(int q) { static const int k[5] = { 64, 128, 256, 512, 1024 }; return k[std::clamp(q, 0, 4)]; }
static std::string TierPath(const std::string& path)
{
    static std::vector<std::string> list; static bool loaded = false;
    if (!loaded) {
        loaded = true;
        const std::vector<uint8_t> d = LoadAsset("tiers.txt");
        std::string cur;
        for (uint8_t c : d) { if (c == '\n' || c == '\r') { if (!cur.empty()) list.push_back(cur); cur.clear(); } else cur += (char)c; }
        if (!cur.empty()) list.push_back(cur);
    }
    for (const std::string& p : list) if (p == path) return "tex" + std::to_string(TexTierPx(g.set.texQ)) + "/" + path;
    return path;
}
// 0.12.3: inland lakes / ponds (water that does not reach the open sea), filled in by EnsureRiverTex: no surf there
static std::vector<uint8_t> g_lake; static int g_lakeW = 0, g_lakeH = 0; static float g_lakeX0 = 0, g_lakeZ0 = 0, g_lakeCell = 2.f;
static bool LakeAt(float x, float z)
{
    if (g_lake.empty()) return false;
    const int i = (int)((x - g_lakeX0) / g_lakeCell + 0.5f), j = (int)((z - g_lakeZ0) / g_lakeCell + 0.5f);
    if (i < 0 || j < 0 || i >= g_lakeW || j >= g_lakeH) return false;
    return g_lake[(size_t)j * g_lakeW + i] > 0;
}
#include "gameaudio.inl"
#include "birds.inl"
static float ViewDistance();
#include "scatter.inl"
#include "fx.inl"
static std::string DataPath(const char* f) { return g.dataDir + "/" + f; }

// settings.txt: one "key value" per line (unknown keys are ignored, missing keys keep their defaults)
#define ZSET_FIELDS(X) X(resScale, i) X(lod, i) X(shadows, i) X(aa, i) X(fps, i) X(vsync, i) X(view, i) X(bright, f) X(contrast, f) X(sat, f) \
    X(sens, f) X(invertY, i) X(joySize, f) X(leftHanded, i) X(fppDefault, i) X(shoulder, i) X(headBob, i) X(dayLen, i) X(startTime, i) X(season, i) X(seasonLen, i) X(clouds, i) X(fov, f) X(showFps, i) X(anim, i) \
    X(grassQ, i) X(grassDist, i) X(rays, i) X(dynPerf, i) X(volMaster, f) X(volAmb, f) X(volSfx, f) X(volVoice, f) X(preset, i) X(dof, i) X(dusk, i) X(look, i) X(sharpen, i) X(grain, i) \
    X(vignette, i) X(upscale, i) X(ssr, i) X(tonemap, i) X(farShadows, i) X(contactSh, i) X(rtgi, i) X(heatHaze, i) X(dither, i) X(volFog, i) X(scatterAtm, i) X(frameGen, i) X(texQ, i) X(fxPreset, i) X(fxMix, f)
static void ApplyPresetExtras(Settings& s, int p);
static void ApplyPreset(Settings& s, int p);
static void SaveSettings();

// ---- Android device class from the GPU name (GL_RENDERER), used for the first-run graphics preset and to
// pace the adaptive performance. Tiers: 0 low, 1 entry-mid, 2 upper-mid, 3 high-end. Core count matters
// (an MC1 / MP1 part is entry level even in a family that is otherwise mid), and unknown / legacy GPUs (Tegra,
// VideoCore, old PowerVR SGX) count as low.
static int NumAfter(const char* s, const char* key)
{
    const char* p = std::strstr(s, key); if (!p) return -1;
    p += std::strlen(key);
    while (*p && !(*p >= '0' && *p <= '9')) { if (*p != ' ' && *p != '(' && *p != ')' && *p != 'T' && *p != 'M' && *p != '-') return -1; ++p; }
    return *p ? std::atoi(p) : -1;
}
static int GpuTier(const char* rendererIn)
{
    if (!rendererIn) return 1;
    std::string r(rendererIn); for (char& c : r) c = (char)std::toupper((unsigned char)c);
    const char* s = r.c_str();
    auto has = [&](const char* k) { return std::strstr(s, k) != nullptr; };
    int cores = -1; { const char* m = std::strstr(s, " MC"); if (!m) m = std::strstr(s, " MP"); if (m) cores = std::atoi(m + 3); }
    if (has("ADRENO")) {
        const int n = NumAfter(s, "ADRENO");
        if (n >= 730 && n < 800) return n == 735 || n == 732 ? 2 : 3;   // 730 / 740 / 750 high; 732 / 735 upper-mid
        if (n >= 825) return 3;                                         // 825 .. 850
        if (n >= 810) return 2;                                         // 810 / 812
        if (n == 725 || n == 722 || n == 642 || n == 710 || n == 720) return n >= 722 ? 2 : 1;
        if (n == 619 || n == 620 || n == 618 || n == 616 || n >= 640) return 1;
        return 0;                                                       // 610 / 612 / 613 / 5xx / 3xx
    }
    if (has("IMMORTALIS")) return 3;                                    // G715 / G720 / G925
    if (has("MALI")) {
        if (has("ULTRA")) return 3;                                     // G1 / G2 Ultra
        const int n = NumAfter(s, "MALI-G") >= 0 ? NumAfter(s, "MALI-G") : NumAfter(s, "MALI G");
        if (n < 0) return 0;                                            // T8xx / T7xx / 400 / 450
        if (n == 1 || n == 2) return 3;                                 // G1 / G2 (premium)
        if (n == 720) return cores >= 7 || cores < 0 ? 3 : 2;
        if (n == 715 || n == 710 || n == 925 || n == 925) return 3;
        if (n == 57) return cores == 1 ? 0 : 1;
        if (n == 72) return cores >= 0 && cores <= 3 ? 0 : 1;
        if (n == 52 || n == 51 || n == 31 || n == 71) return 0;
        if (n == 77 || n == 78 || n == 625) return 2;
        if (n == 68 || n == 610 || n == 615 || n == 620) return cores == 1 ? 0 : 1;
        return 1;
    }
    if (has("XCLIPSE")) { const int n = NumAfter(s, "XCLIPSE"); return n >= 900 ? 3 : n >= 540 ? 2 : 1; }
    if (has("MALEOON")) return has("935") ? 2 : 1;
    if (has("POWERVR") || has("IMG ")) {
        if (has("DXT") || has("CXTP") || has("CXT")) return 3;          // Tensor G5 / G6
        return 0;                                                       // GE8300 / GE8320 / GE8322, SGX
    }
    if (has("TEGRA") || has("VIDEOCORE") || has("V3D")) return 0;
    if (has("LLVMPIPE") || has("SOFTPIPE") || has("SWIFTSHADER")) return 1;
    return 1;
}
static void ApplyDeviceDefaults()   // first run only: a preset that suits this GPU (the player can change it)
{
    if (!g.freshSettings) return;
    static const int kPreset[4] = { 0, 1, 2, 3 };   // PERFORMANCE / LOW / MEDIUM / HIGH (ULTRA is never picked automatically)
    const int t = std::clamp(g.gpuTier, 0, 3);
    g.set.preset = kPreset[t]; ApplyPreset(g.set, g.set.preset);
    if (t == 0) g.set.fps = 0;                        // 30 fps on entry-level GPUs: steady instead of jumpy
    g.set.dynPerf = 1;
    ZLOG("first run: GPU tier %d -> preset %d", t, g.set.preset);
    SaveSettings();
    g.freshSettings = false;
}
static void SaveSettings()
{
    FILE* f = std::fopen(DataPath("settings.txt").c_str(), "w"); if (!f) return;
    const Settings& s = g.set;
    std::fprintf(f, "zumiez_settings 6\n");
#define ZW_i(n) std::fprintf(f, #n " %d\n", s.n);
#define ZW_f(n) std::fprintf(f, #n " %f\n", s.n);
#define ZW(n, t) ZW_##t(n)
    ZSET_FIELDS(ZW)
    std::fclose(f);
}
static void LoadSettings()
{
    FILE* f = std::fopen(DataPath("settings.txt").c_str(), "r"); if (!f) { g.freshSettings = true; return; }
    Settings s; char key[64]; char val[64]; bool v2 = false; int ver = 0;
    while (std::fscanf(f, "%63s %63s", key, val) == 2) {
        if (!std::strcmp(key, "zumiez_settings")) { v2 = true; ver = std::atoi(val); continue; }
#define ZR_i(n) if (!std::strcmp(key, #n)) s.n = std::atoi(val);
#define ZR_f(n) if (!std::strcmp(key, #n)) s.n = clampf((float)std::atof(val), 0.f, 1.f);
#define ZR(n, t) ZR_##t(n)
        ZSET_FIELDS(ZR)
    }
    std::fclose(f);
    if (!v2) return;   // old 0.1.x file: start from the new defaults
    s.resScale = std::clamp(s.resScale, 0, 2); s.lod = std::clamp(s.lod, 0, 2); s.shadows = std::clamp(s.shadows, 0, 3); s.aa = std::clamp(s.aa, 0, 4);
    s.fps = std::clamp(s.fps, 0, 2); s.view = std::clamp(s.view, 0, 3); s.dayLen = std::clamp(s.dayLen, 0, 3); s.startTime = std::clamp(s.startTime, 0, 3); s.season = std::clamp(s.season, 0, 4); s.seasonLen = std::clamp(s.seasonLen, 0, 2);
    s.anim = std::clamp(s.anim, 0, 1); s.grassQ = std::clamp(s.grassQ, 0, 4); s.grassDist = std::clamp(s.grassDist, 0, 3); s.rays = std::clamp(s.rays, 0, 2);
    if (ver < 3 && s.clouds == 1) s.clouds = 2;   // 0.3.0 had an on/off toggle; "on" becomes HIGH volumetric
    s.clouds = std::clamp(s.clouds, 0, 3); s.preset = std::clamp(s.preset, 0, 5); s.dof = std::clamp(s.dof, 0, 2); s.dusk = std::clamp(s.dusk, 0, 1); s.look = std::clamp(s.look, 0, 3); s.sharpen = std::clamp(s.sharpen, 0, 1); s.grain = std::clamp(s.grain, 0, 1);
    s.vignette = std::clamp(s.vignette, 0, 2); s.upscale = std::clamp(s.upscale, 0, 1); s.ssr = std::clamp(s.ssr, 0, 2); s.tonemap = std::clamp(s.tonemap, 0, 2);
    s.farShadows = std::clamp(s.farShadows, 0, 1); s.contactSh = std::clamp(s.contactSh, 0, 1); s.rtgi = std::clamp(s.rtgi, 0, 2);
    s.heatHaze = std::clamp(s.heatHaze, 0, 1); s.dither = std::clamp(s.dither, 0, 1); s.volFog = std::clamp(s.volFog, 0, 2); s.scatterAtm = std::clamp(s.scatterAtm, 0, 1); s.frameGen = std::clamp(s.frameGen, 0, 1);
    s.texQ = std::clamp(s.texQ, 0, 4);
    s.fxPreset = std::clamp(s.fxPreset, 0, 3); s.fxMix = clampf(s.fxMix, 0.f, 1.f);
    if (ver < 6) s.texQ = s.preset <= 4 ? s.preset : 3;   // 0.12.0: texture tiers follow the preset
    if (ver < 5) {   // 0.11.0 settings: start from the preset's values for the new effects
        ApplyPresetExtras(s, s.preset <= 4 ? s.preset : 3);
    }
    g.set = s;
}
static void ResetSurvival()
{
    g.stats = Stats(); g.dead = false; g.hotSel = 0; g.invSel = -1; g.held = -1; g.useT = -1; g.drops.clear();
    for (Slot& s : g.hotbar) s = Slot();
    for (Slot& s : g.bag) s = Slot();
    g.hotbar[0] = { IT_WATER, 2 }; g.hotbar[1] = { IT_APPLE, 3 }; g.hotbar[2] = { IT_BEANS, 1 }; g.hotbar[3] = { IT_BANDAGE, 2 }; g.hotbar[4] = { IT_ICEAXE, 1 };
    g.bag[0] = { IT_WATER, 1 }; g.bag[1] = { IT_APPLE, 2 }; g.bag[2] = { IT_BANDAGE, 1 };
}
static void SaveGame()
{
    if (g.screen != Screen::Game && g.screen != Screen::Pause && g.screen != Screen::Inventory && g.screen != Screen::Map && !(g.screen == Screen::Settings && g.settingsReturn == Screen::Pause)) return;
    FILE* f = std::fopen(DataPath("save.txt").c_str(), "w"); if (!f) return;
    std::fprintf(f, "%d %f %f %f %f %f %f %d %f", g.charIndex, g.pos.x, g.pos.z, g.yaw, g.camYaw, g.camPitch, g.tod, g.fpp ? 1 : 0, g.animState.stamina);
    const Stats& s = g.stats;
    std::fprintf(f, " %f %f %f %f %f %f %d", s.hydration, s.food, s.energy, s.blood, s.health, s.temp, g.hotSel);
    for (const Slot& sl : g.hotbar) std::fprintf(f, " %d %d", sl.id, sl.n);
    for (const Slot& sl : g.bag) std::fprintf(f, " %d %d", sl.id, sl.n);
    // 0.4.0: held slot, weather, items on the ground
    std::fprintf(f, " Z4 %d", g.held);
    SaveWeather(f);
    std::fprintf(f, " %d", (int)std::min<size_t>(g.drops.size(), 64));
    for (size_t i = 0; i < g.drops.size() && i < 64; ++i) { const WorldItem& d = g.drops[i]; std::fprintf(f, " %d %d %f %f %f", d.id, d.n, d.p.x, d.p.z, d.yaw); }
    std::fprintf(f, " M6\n");   // 0.5.0: the Chukotka map; 0.12.0 M6: the small (1/13 scale) world
    std::fclose(f);
    g.hasSave = true;
}
static bool LoadGame()
{
    FILE* f = std::fopen(DataPath("save.txt").c_str(), "r"); if (!f) return false;
    int c, fp = 0; float x, z, y, cy, cp, tod = 8.f, st = 1.f;
    const int nread = std::fscanf(f, "%d %f %f %f %f %f %f %d %f", &c, &x, &z, &y, &cy, &cp, &tod, &fp, &st);
    // 0.3.0: survival stats + items (older saves start with full stats and the starting items)
    Stats s; int hs = 0;
    const bool hasStats = nread >= 9 && std::fscanf(f, "%f %f %f %f %f %f %d", &s.hydration, &s.food, &s.energy, &s.blood, &s.health, &s.temp, &hs) == 7;
    Slot hb[kHotbar], bg[kBag]; bool hasItems = hasStats;
    for (int i = 0; i < kHotbar + kBag && hasItems; ++i) {
        Slot& sl = i < kHotbar ? hb[i] : bg[i - kHotbar];
        if (std::fscanf(f, "%d %d", &sl.id, &sl.n) != 2) hasItems = false;
        if (sl.id <= 0 || sl.id >= IT_COUNT || sl.n <= 0) sl = Slot();
    }
    char tok[8] = { 0 }; int held = -1; bool v4 = false, newMap = false, bigMap = false; std::vector<WorldItem> drops;
    if (hasItems && std::fscanf(f, "%7s %d", tok, &held) == 2 && !std::strcmp(tok, "Z4")) {
        v4 = LoadWeather(f);
        int nd = 0;
        if (v4 && std::fscanf(f, "%d", &nd) == 1)
            for (int i = 0; i < std::min(nd, 64); ++i) {
                WorldItem d{}; if (std::fscanf(f, "%d %d %f %f %f", &d.id, &d.n, &d.p.x, &d.p.z, &d.yaw) != 5) break;
                if (d.id > IT_NONE && d.id < IT_COUNT && d.n > 0) { d.p.y = terrain::groundAt(d.p.x, d.p.z); drops.push_back(d); }
            }
        char mk[8] = { 0 };
        newMap = std::fscanf(f, "%7s", mk) == 1 && (!std::strcmp(mk, "M5") || !std::strcmp(mk, "M6"));
        bigMap = newMap && !std::strcmp(mk, "M5");
    }
    std::fclose(f);
    if (nread < 6 || c < 0 || c >= kRosterN) return false;
    ResetSurvival();
    if (hasStats) {
        s.hydration = clampf(s.hydration, 0, 1); s.food = clampf(s.food, 0, 1); s.energy = clampf(s.energy, 0, 1);
        s.blood = clampf(s.blood, 0, 1); s.health = clampf(s.health, 0.05f, 1); s.temp = clampf(s.temp, 30.f, 41.f);
        g.stats = s; g.hotSel = std::clamp(hs, 0, kHotbar - 1);
    }
    if (hasItems) { std::copy(hb, hb + kHotbar, g.hotbar); std::copy(bg, bg + kBag, g.bag); }
    if (!v4) {   // saves from before 0.4.0: hand out the new ice axe once
        bool has = false;
        for (const Slot& sl : g.hotbar) has |= sl.id == IT_ICEAXE;
        for (const Slot& sl : g.bag) has |= sl.id == IT_ICEAXE;
        if (!has) {
            Slot* dst = nullptr;
            for (Slot& sl : g.hotbar) if (!sl.id) { dst = &sl; break; }
            if (!dst) for (Slot& sl : g.bag) if (!sl.id) { dst = &sl; break; }
            if (dst) *dst = { IT_ICEAXE, 1 };
        }
        ResetWeather();
    }
    g.drops = drops;
    g.held = (held >= 0 && held < kHotbar && g.hotbar[held].id) ? held : -1;
    if (!newMap) { x = z = 0; g.drops.clear(); }   // save from the old world: start at the new map's spawn
    if (bigMap) {   // 0.12.0: a save from the big map: the same spot on the small world
        x *= terrain::kMapK; z *= terrain::kMapK;
        for (WorldItem& d : drops) { d.p.x *= terrain::kMapK; d.p.z *= terrain::kMapK; }
        g.drops = drops;
        g.wpOn = false; std::remove(DataPath("waypoint.txt").c_str());
    }
    g.charIndex = c; g.pos = V3(x, 0, z); g.yaw = y; g.camYaw = cy; g.camPitch = cp;
    g.tod = nread >= 7 ? std::fmod(std::fabs(tod), 24.f) : 8.f;
    g.fpp = nread >= 8 ? fp != 0 : g.set.fppDefault == 1;
    g.animState = AnimState(); g.animState.seed = (float)c; g.animState.stamina = nread >= 9 ? clampf(st, 0.f, 1.f) : 1.f;
    return true;
}

// ============================================================================ textures + characters
static GLuint LoadTextureAsset(const std::string& path, int* outW = nullptr, int* outH = nullptr, GLuint into = 0)
{
    std::vector<uint8_t> d = LoadAsset(TierPath(path));
    if (d.empty()) return 0;
    int w, h, n;
    uint8_t* px = stbi_load_from_memory(d.data(), (int)d.size(), &w, &h, &n, 4);
    if (!px) return 0;
    if (outW) *outW = w;
    if (outH) *outH = h;
    GLuint t = into; if (!t) glGenTextures(1, &t);   // into: re-upload at a new texture quality, same texture name
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (g.maxAniso > 1) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(16.f, g.maxAniso));   // sharp ground textures toward the horizon
    return t;
}
static GLuint LoadTexture(const std::string& name) { return name.empty() ? 0 : LoadTextureAsset("characters/textures/" + name); }

static void FreeCharacter()
{
    if (!g.character) return;
    for (auto& p : g.character->model.parts) {
        if (p.vbo) glDeleteBuffers(1, &p.vbo);
        if (p.ibo) glDeleteBuffers(1, &p.ibo);
        if (p.vao) glDeleteVertexArrays(1, &p.vao);
    }
    for (auto& t : g.character->textures) glDeleteTextures(1, &t.second);
    PackGpu& pk = g.character->pack;
    if (pk.vbo) glDeleteBuffers(1, &pk.vbo);
    if (pk.ibo) glDeleteBuffers(1, &pk.ibo);
    if (pk.vao) glDeleteVertexArrays(1, &pk.vao);
    g.character.reset();
}

static GLuint ModelTexture(GpuModel& m, const std::string& name)
{
    if (name.empty()) return 0;
    for (auto& t : m.textures) if (t.first == name) return t.second;
    GLuint id = LoadTexture(name);
    m.textures.push_back({ name, id });
    return id;
}

static bool LoadCharacter(int index)
{
    const int lod = g.set.lod;   // 0 low, 1 high, 2 ultra
    if (g.character && g.character->index == index && g.character->lod == lod) return true;
    FreeCharacter();
    auto m = std::make_unique<GpuModel>();
    m->index = index; m->lod = lod;
    std::string file = std::string("characters/") + kRoster[index].file + (lod == 0 ? "_lod1.zmesh" : lod == 1 ? "_high.zmesh" : ".zmesh");
    std::vector<uint8_t> d = LoadAsset(file);
    std::string err;
    if (d.empty() || !ZLoad(m->model, d.data(), d.size(), &err)) { ZERR("load %s: %s", file.c_str(), err.c_str()); g.character = std::move(m); return false; }
    d.clear(); d.shrink_to_fit();
    // 0.12.5: measure the body around the spine (clothes included) and build the backpack for it
    m->fit = pack::Measure(m->model);
    if (m->fit.ok) {
        const props::Mesh pm = pack::Build(m->fit, m->axeSlot);
        PackGpu& pg = m->pack;
        glGenVertexArrays(1, &pg.vao); glBindVertexArray(pg.vao);
        glGenBuffers(1, &pg.vbo); glBindBuffer(GL_ARRAY_BUFFER, pg.vbo);
        glBufferData(GL_ARRAY_BUFFER, pm.v.size() * sizeof(props::Vtx), pm.v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &pg.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pg.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, pm.i.size() * 2, pm.i.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)24);
        glBindVertexArray(0);
        pg.n = (int)pm.i.size();
        ZLOG("backpack: %zu verts %zu tris (scale %.2f, panel z %.3f)", pm.v.size(), pm.i.size() / 3, m->fit.s, m->fit.zP);
    }
    for (auto& p : m->model.parts) {
        glGenVertexArrays(1, &p.vao); glBindVertexArray(p.vao);
        glGenBuffers(1, &p.vbo); glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
        glBufferData(GL_ARRAY_BUFFER, p.verts.size(), p.verts.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &p.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, p.idx.size() * 4, p.idx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, 32, (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (void*)16);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, 32, (void*)24);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, 32, (void*)28);
        glBindVertexArray(0);
        p.verts.clear(); p.verts.shrink_to_fit();
        p.texId = ModelTexture(*m, p.tex);
        p.nrmId = ModelTexture(*m, p.nrm);
        // keep index count, free CPU indices
        p.vcount = (uint32_t)p.idx.size();   // reused as index count from here on
        p.idx.clear(); p.idx.shrink_to_fit();
    }
    if (g.set.anim == 1 && g.runClip.tracks.empty()) {
        std::vector<uint8_t> cd = LoadAsset("anim/run.zanim");
        if (cd.empty() || !ZLoadClip(g.runClip, cd.data(), cd.size())) ZERR("run.zanim: load failed (procedural run)");
    }
    m->anim.Bind(m->model, g.set.anim == 1 && !g.runClip.tracks.empty() ? &g.runClip : nullptr);
    m->ok = true;
    ZLOG("character %s lod%d: %zu verts %zu tris", kRoster[index].file, lod, m->model.vertexCount, m->model.triCount);
    g.character = std::move(m);
    return true;
}

// ============================================================================ GL resources
static void CreateShadowMap()
{
    const int want = g.set.shadows == 0 ? 0 : g.set.shadows == 1 ? 1024 : g.set.shadows == 2 ? 2048 : 4096;
    GLint maxTex = 2048; glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    const int size = std::min(want, (int)maxTex);
    {   // the world shadow map: 1024 on LOW, 2048 above
        const int ws = g.set.shadows == 0 ? 0 : std::min(g.set.shadows == 1 ? 1024 : 2048, (int)maxTex);
        if (ws != g.wshSize) {
            if (g.wshFbo) { glDeleteFramebuffers(1, &g.wshFbo); glDeleteTextures(1, &g.wshTex); g.wshFbo = g.wshTex = 0; }
            g.wshSize = ws; g.wshOk = false;
            if (ws) {
                glGenTextures(1, &g.wshTex);
                glBindTexture(GL_TEXTURE_2D, g.wshTex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, ws, ws, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
                glGenFramebuffers(1, &g.wshFbo);
                glBindFramebuffer(GL_FRAMEBUFFER, g.wshFbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g.wshTex, 0);
                GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) ZERR("world shadow fbo incomplete");
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }
        }
    }
    if (size == g.shadowSize) return;
    if (g.shadowFbo) { glDeleteFramebuffers(1, &g.shadowFbo); glDeleteTextures(1, &g.shadowTex); g.shadowFbo = g.shadowTex = 0; }
    g.shadowSize = size;
    if (!size) return;
    glGenTextures(1, &g.shadowTex);
    glBindTexture(GL_TEXTURE_2D, g.shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &g.shadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g.shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g.shadowTex, 0);
    GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) ZERR("shadow fbo incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void DestroySceneTargets()
{
    if (g.sceneFbo) glDeleteFramebuffers(1, &g.sceneFbo);
    if (g.sceneTex) glDeleteTextures(1, &g.sceneTex);
    if (g.sceneDepth) glDeleteTextures(1, &g.sceneDepth);
    if (g.msFbo) glDeleteFramebuffers(1, &g.msFbo);
    if (g.msColor) glDeleteRenderbuffers(1, &g.msColor);
    if (g.msDepth) glDeleteRenderbuffers(1, &g.msDepth);
    g.sceneFbo = g.sceneTex = g.sceneDepth = g.msFbo = g.msColor = g.msDepth = 0;
    g.sceneW = g.sceneH = 0;
    if (g.sceneDepthB) glDeleteTextures(1, &g.sceneDepthB);
    if (g.ssrFbo) glDeleteFramebuffers(1, &g.ssrFbo);
    if (g.ssrTex) glDeleteTextures(1, &g.ssrTex);
    if (g.postFbo) glDeleteFramebuffers(1, &g.postFbo);
    if (g.postTex) glDeleteTextures(1, &g.postTex);
    g.sceneDepthB = g.ssrFbo = g.ssrTex = g.postFbo = g.postTex = 0; g.ssrOk = false; g.postW = g.postH = 0;
    if (g.cloudFbo) glDeleteFramebuffers(1, &g.cloudFbo);
    if (g.cloudTex) glDeleteTextures(1, &g.cloudTex);
    g.cloudFbo = g.cloudTex = 0; g.cloudW = g.cloudH = 0;
    for (int i = 0; i < 2; ++i) {
        if (g.cloudHistFbo[i]) glDeleteFramebuffers(1, &g.cloudHistFbo[i]);
        if (g.cloudHistTex[i]) glDeleteTextures(1, &g.cloudHistTex[i]);
        g.cloudHistFbo[i] = g.cloudHistTex[i] = 0;
    }
    g.cloudHistOk = false;
    if (g.cloudShFbo) glDeleteFramebuffers(1, &g.cloudShFbo);
    if (g.cloudShTex) glDeleteTextures(1, &g.cloudShTex);
    g.cloudShFbo = g.cloudShTex = 0; g.cloudShOk = false;
}

// cloud uniforms shared by the sky pass and the cloud shadow pass (both must see exactly the same clouds)
static float CloudCoverage() { return 0.04f + 0.90f * std::pow(clampf(g.wx.cov, 0.f, 1.f), 1.4f); }   // fair weather: scattered clouds
static float CloudDark() { return std::max(smooth01(g.wx.rain), Overcast() * 0.6f); }
// The weather map: 64 x 64 texels over 48 km around the player. R = cloud coverage (same curve as CloudCoverage),
// G = rain, B = fog, A = summer heat. Rebuilt every 1.5 s (the field drifts slowly).
static const float kWxSpan = 48000.f;
static float WxCoverage(float cover) { return 0.04f + 0.90f * std::pow(clampf(0.08f + 0.88f * cover, 0.f, 1.f), 1.4f); }
static void BuildWxTex(bool force)
{
    const double now = Now();
    if (!force && g.wxTex && now - g.wxBuiltAt < 1.5) return;
    g.wxBuiltAt = now;
    static uint8_t px[64 * 64 * 4];
    g.wxCX = g.pos.x; g.wxCZ = g.pos.z;
    for (int j = 0; j < 64; ++j) for (int i = 0; i < 64; ++i) {
        const float x = g.wxCX + ((i + 0.5f) / 64.f - 0.5f) * kWxSpan, z = g.wxCZ + ((j + 0.5f) / 64.f - 0.5f) * kWxSpan;
        const WxSample w = WxField(x, z, g.wx.hours);
        uint8_t* o = px + (j * 64 + i) * 4;
        o[0] = (uint8_t)(clampf(WxCoverage(w.cover), 0, 1) * 255.f + 0.5f); o[1] = (uint8_t)(w.rain * 255.f + 0.5f);
        o[2] = (uint8_t)(w.fog * 255.f + 0.5f); o[3] = (uint8_t)(w.heat * 255.f + 0.5f);
    }
    // the value right above the player, read the way the GPU will (bilinear at the centre = 4 texels 31/32)
    float r = 0;
    for (int j = 31; j <= 32; ++j) for (int i = 31; i <= 32; ++i) r += px[(j * 64 + i) * 4] / 255.f * 0.25f;
    g.wxHere = r;
    if (!g.wxTex) {
        glGenTextures(1, &g.wxTex);
        glBindTexture(GL_TEXTURE_2D, g.wxTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, g.wxTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glBindTexture(GL_TEXTURE_2D, 0);
}
static void SetCloudUniforms(GLuint p, const V3& eye)
{
    const App::Env& e = g.env;
    {   // regional weather in the clouds (off when a fixed cover is forced: tests, always-dusk)
        const bool on = g.wxTex && g_covOverride < 0.f && !g.set.dusk;
        glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, g.wxTex);
        glUniform1i(glGetUniformLocation(p, "uWxMap"), 14);
        glUniform4f(glGetUniformLocation(p, "uWxXf"), g.wxCX, g.wxCZ, kWxSpan, on ? 1.f : 0.f);
        glUniform1f(glGetUniformLocation(p, "uWxHere"), g.wxHere);
        glUniform1f(glGetUniformLocation(p, "uFrame"), (float)(g.perf.frame % 1024));
        glUniform1f(glGetUniformLocation(p, "uUltra"), g.set.clouds >= 3 && !(g.set.dynPerf && g.perf.level >= 1) ? 1.f : 0.f);
        glActiveTexture(GL_TEXTURE0);
    }
    glUniform3f(glGetUniformLocation(p, "uCamPos"), eye.x, eye.y, eye.z);
    glUniform3f(glGetUniformLocation(p, "uLightDir"), e.light.x, e.light.y, e.light.z);
    glUniform3f(glGetUniformLocation(p, "uLightCol"), e.lightCol.x, e.lightCol.y, e.lightCol.z);
    glUniform3f(glGetUniformLocation(p, "uZenith"), e.zenith.x, e.zenith.y, e.zenith.z);
    glUniform3f(glGetUniformLocation(p, "uFogCol"), e.fog.x, e.fog.y, e.fog.z);
    glUniform1f(glGetUniformLocation(p, "uNight"), e.night);
    // 0.11.0: the clouds move again - their own clock runs ~5-9x real time with the weather's wind (faster in a storm
    // or blizzard), so you can see the cumulus drift and the cloud shadows sweep over the hills
    glUniform1f(glGetUniformLocation(p, "uTime"), (float)std::fmod(g.cloudClock, 200000.0));
    glUniform1f(glGetUniformLocation(p, "uCoverage"), CloudCoverage());
    glUniform1f(glGetUniformLocation(p, "uDark"), CloudDark());
    glUniform3f(glGetUniformLocation(p, "uMoonDir"), e.moon.x, e.moon.y, e.moon.z);
    glUniform1f(glGetUniformLocation(p, "uMoonClear"), e.mood);
}
// Cloud shadows: a 256 x 256 map (16 km square around the camera) of how much sunlight gets through the clouds.
// Each texel is one sun ray through the point (x, 1000 m, z); the shaders project a ground point along the sun to
// that plane and look it up, so hills, grass, the character and the sea all lie in the same moving cloud shadows.
static const float kCloudShSize = 16000.f;
static const int kCloudShRes = 256;
static void DrawCloudShadow(const V3& eye)
{
    if (!g.progCloudSh) return;
    if (!g.cloudShTex) {
        glGenTextures(1, &g.cloudShTex);
        glBindTexture(GL_TEXTURE_2D, g.cloudShTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kCloudShRes, kCloudShRes, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &g.cloudShFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g.cloudShFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.cloudShTex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { ZERR("cloud shadow fbo incomplete"); return; }
    }
    const float texel = kCloudShSize / kCloudShRes;
    g.cloudShX = std::floor(eye.x / texel) * texel; g.cloudShZ = std::floor(eye.z / texel) * texel;   // snapped: no shimmer
    glBindFramebuffer(GL_FRAMEBUFFER, g.cloudShFbo);
    glViewport(0, 0, kCloudShRes, kCloudShRes);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(g.progCloudSh);
    SetCloudUniforms(g.progCloudSh, eye);
    glUniform4f(glGetUniformLocation(g.progCloudSh, "uXf"), g.cloudShX, g.cloudShZ, kCloudShSize, 0.f);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_3D, g.noiseTex);
    glUniform1i(glGetUniformLocation(g.progCloudSh, "uNoise"), 5);
    glBindVertexArray(g.emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    g.cloudShOk = true;
    // 0.12.6: is the sun behind a cloud where the player stands? Read that one texel back now and then (about once a
    // second); the shadows fade out smoothly while a cloud covers the sun and come back when it passes
    if ((g.cloudShReads++ & 15) == 0) {
        const V3 L = norm(g.env.sun);
        const float ly = std::max(L.y, 0.08f);
        const float qx = g.pos.x + L.x * (1000.f - g.pos.y) / ly, qz = g.pos.z + L.z * (1000.f - g.pos.y) / ly;
        const int px = (int)(((qx - g.cloudShX) / kCloudShSize + 0.5f) * kCloudShRes), py = (int)(((qz - g.cloudShZ) / kCloudShSize + 0.5f) * kCloudShRes);
        if (px >= 0 && py >= 0 && px < kCloudShRes && py < kCloudShRes) {
            uint8_t pix[4] = { 255, 255, 255, 255 };
            glReadPixels(px, py, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pix);
            g.sunLitT = pix[0] / 255.f;
        }
    }
}
// reduced-resolution target for the volumetric cloud pass (1/2 of the scene on HIGH, 1/3 on LOW)
static void EnsureCloudTarget()
{
    // ultra: 2/3 of the scene resolution (sharper cloud edges); the temporal pass then adds detail over frames
    float div = (g.set.clouds >= 3 ? 1.5f : g.set.clouds >= 2 ? 2.f : 3.f) + (g.set.dynPerf && g.perf.level >= 2 ? 1.f : 0.f);   // struggling: coarser clouds
    const int w = std::max(8, (int)(g.sceneW / div)), h = std::max(8, (int)(g.sceneH / div));
    if (g.cloudFbo && w == g.cloudW && h == g.cloudH) return;
    if (!g.cloudTex) glGenTextures(1, &g.cloudTex);
    glBindTexture(GL_TEXTURE_2D, g.cloudTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (!g.cloudFbo) glGenFramebuffers(1, &g.cloudFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g.cloudFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.cloudTex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) ZERR("cloud fbo incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g.cloudW = w; g.cloudH = h;
    for (int i = 0; i < 2; ++i) {
        if (!g.cloudHistTex[i]) glGenTextures(1, &g.cloudHistTex[i]);
        glBindTexture(GL_TEXTURE_2D, g.cloudHistTex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (!g.cloudHistFbo[i]) glGenFramebuffers(1, &g.cloudHistFbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, g.cloudHistFbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.cloudHistTex[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g.cloudHistOk = false;
}

static void EnsureSceneTargets()
{
    const float sc = (g.set.resScale == 0 ? 0.5f : g.set.resScale == 1 ? 0.75f : 1.f) * (g.set.dynPerf && g.set.preset != 0 ? g.perf.scale : 1.f);   // 0.12.0: PERFORMANCE keeps the full resolution
    const int w = std::max(16, (int)(g.W * sc)), h = std::max(16, (int)(g.H * sc));
    int samples = g.set.aa == 2 ? 2 : g.set.aa == 3 ? 4 : 0;
    GLint maxS = 0; glGetIntegerv(GL_MAX_SAMPLES, &maxS); samples = std::min(samples, (int)maxS);
    if (w == g.sceneW && h == g.sceneH && samples == g.sceneSamples && g.sceneFbo) return;
    DestroySceneTargets();
    g.sceneW = w; g.sceneH = h; g.sceneSamples = samples;
    glGenTextures(1, &g.sceneTex);
    glBindTexture(GL_TEXTURE_2D, g.sceneTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &g.sceneFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g.sceneFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.sceneTex, 0);
    // scene depth is a texture so the post pass can read it (depth of field); with MSAA it is resolved into it
    glGenTextures(1, &g.sceneDepth);
    glBindTexture(GL_TEXTURE_2D, g.sceneDepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g.sceneDepth, 0);
    // 0.11.0: a second depth texture, swapped with the first every frame, keeps last frame's depth for the
    // screen-space reflections; last frame's picture is kept at half resolution
    glGenTextures(1, &g.sceneDepthB);
    glBindTexture(GL_TEXTURE_2D, g.sceneDepthB);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    {
        g.ssrW = std::max(8, w / 2); g.ssrH = std::max(8, h / 2);
        glGenTextures(1, &g.ssrTex);
        glBindTexture(GL_TEXTURE_2D, g.ssrTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g.ssrW, g.ssrH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &g.ssrFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g.ssrFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.ssrTex, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, g.sceneFbo);
    }
    if (samples) {
        glGenFramebuffers(1, &g.msFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g.msFbo);
        glGenRenderbuffers(1, &g.msColor);
        glBindRenderbuffer(GL_RENDERBUFFER, g.msColor);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g.msColor);
        glGenRenderbuffers(1, &g.msDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, g.msDepth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.msDepth);
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) ZERR("scene fbo incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void InitTerrain()
{
    using namespace terrain;
    glGenVertexArrays(1, &g.terrainVao);
    std::vector<uint32_t> idx;
    for (int l = 0; l < 5; ++l) {
        buildIndices(l, idx);
        glGenBuffers(1, &g.terrainIbo5[l]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.terrainIbo5[l]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
        g.terrainIdx5[l] = (GLsizei)idx.size();
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

static float ViewDistance() { static const float d[4] = { 450.f, 1000.f, 2000.f, 4500.f }; return d[std::clamp(g.set.view, 0, 3)]; }
static V3 mixc(V3 a, V3 b, float t) { return a + (b - a) * clampf(t, 0.f, 1.f); }
static long long ChunkKey(int cx, int cz) { return ((long long)cx << 32) ^ (long long)(uint32_t)cz; }
// detail level by distance from the player to the chunk (full detail near the player so feet + shadow match the ground)
static int LevelFor(float d) { return d < 300.f ? 0 : d < 700.f ? 1 : d < 1500.f ? 2 : d < 3000.f ? 3 : 4; }
static float LevelEnd(int l) { static const float e[5] = { 300.f, 700.f, 1500.f, 3000.f, 1e9f }; return e[l]; }

// World streaming: keeps every chunk within the view distance loaded, nearest first, finer levels as the player approaches.
// budgetMs < 0 builds everything needed right now (used while loading).
static void StreamTerrain(V3 p, float budgetMs)
{
    using namespace terrain;
    const float R = ViewDistance() + kChunkSize * 0.5f;
    const int r = (int)std::ceil(R / kChunkSize) + 1;
    const int pcx = (int)std::floor(p.x / kChunkSize), pcz = (int)std::floor(p.z / kChunkSize);
    for (auto& kv : g.chunks) kv.second.used = false;
    struct Job { int cx, cz, level; float d; };
    std::vector<Job> jobs;
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const int cx = pcx + dx, cz = pcz + dz;
            const float x0 = cx * kChunkSize, z0 = cz * kChunkSize;
            const float ex = std::max({ x0 - p.x, 0.f, p.x - (x0 + kChunkSize) }), ez = std::max({ z0 - p.z, 0.f, p.z - (z0 + kChunkSize) });
            const float d = std::sqrt(ex * ex + ez * ez);
            if (d > R) continue;
            const int want = LevelFor(d);
            auto it = g.chunks.find(ChunkKey(cx, cz));
            if (it != g.chunks.end()) {
                it->second.used = true;
                const int have = it->second.level;
                // finer needed now; coarser only once clearly past the boundary (no flicker at the edge)
                if (have > want || (have < want && d > LevelEnd(have) + 60.f)) jobs.push_back({ cx, cz, want, d - (have > want ? 1e5f : 0.f) });
            } else jobs.push_back({ cx, cz, want, d - 2e5f });
        }
    // drop chunks that are far outside the range
    for (auto it = g.chunks.begin(); it != g.chunks.end();) {
        if (!it->second.used) {
            const float d = len(V3(it->second.center.x - p.x, 0, it->second.center.z - p.z));
            if (d > R + kChunkSize * 1.5f) { glDeleteBuffers(1, &it->second.vbo); it = g.chunks.erase(it); continue; }
        }
        ++it;
    }
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.d < b.d; });
    const double t0 = Now();
    std::vector<float> v;
    for (size_t k = 0; k < jobs.size(); ++k) {
        if (budgetMs >= 0 && k > 0 && (Now() - t0) * 1000.0 > budgetMs) break;
        const Job& j = jobs[k];
        float ymin, ymax;
        buildChunk(j.cx, j.cz, j.level, v, ymin, ymax);
        Chunk& c = g.chunks[ChunkKey(j.cx, j.cz)];
        if (!c.vbo) glGenBuffers(1, &c.vbo);
        c.cx = j.cx; c.cz = j.cz; c.level = j.level; c.used = true;
        c.center = V3((j.cx + 0.5f) * kChunkSize, (ymin + ymax) * 0.5f, (j.cz + 0.5f) * kChunkSize);
        c.radius = len(V3(kChunkSize * 0.5f, (ymax - ymin) * 0.5f, kChunkSize * 0.5f));
        glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
        glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STATIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
static void FreeTerrain() { for (auto& kv : g.chunks) glDeleteBuffers(1, &kv.second.vbo); g.chunks.clear(); }

// ============================================================================ grass
static void InitGrass()
{
    std::vector<float> v; std::vector<uint16_t> idx;
    grass::BuildClump(v, idx);
    glGenVertexArrays(1, &g.grassVao); glBindVertexArray(g.grassVao);
    glGenBuffers(1, &g.grassMesh); glBindBuffer(GL_ARRAY_BUFFER, g.grassMesh);
    glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glGenBuffers(1, &g.grassIbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.grassIbo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 2, idx.data(), GL_STATIC_DRAW);
    g.grassIdx = (GLsizei)idx.size();
    glEnableVertexAttribArray(2); glVertexAttribDivisor(2, 1);    // per clump instance, pointer set per tile
    glEnableVertexAttribArray(3); glVertexAttribDivisor(3, 1);    // ground gradient under the clump
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    // 0.12.7: photo grass atlas (bottom-aligned slots: clamp, no repeat bleeding from the slot below)
    if ((g.grassTex = LoadTextureAsset("grass/clumps.png"))) {
        glBindTexture(GL_TEXTURE_2D, g.grassTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    } else ZERR("grass/clumps.png: load failed");
}
static void FreeGrass() { for (auto& kv : g.grassTiles) glDeleteBuffers(1, &kv.second.vbo); g.grassTiles.clear(); }
static float TileDist(int tx, int tz, V3 p)
{
    const float x0 = tx * grass::kTile, z0 = tz * grass::kTile;
    const float ex = std::max({ x0 - p.x, 0.f, p.x - (x0 + grass::kTile) }), ez = std::max({ z0 - p.z, 0.f, p.z - (z0 + grass::kTile) });
    return std::sqrt(ex * ex + ez * ez);
}
// Streams grass tiles around the player. A tile keeps a prefix of its clump sequence (in 0.6x steps), enough for its
// distance; the draw call then uses exactly the clumps needed for the current distance, so density fades smoothly.
static int ScatterQ() { return g.set.grassQ <= 1 ? 0 : g.set.grassQ == 2 ? 1 : 2; }
static void StreamGrass(V3 p, float budgetMs)
{
    const grass::Quality q = grass::QualityFor(g.set.grassQ);
    if (q.density <= 0) { if (!g.grassTiles.empty()) FreeGrass(); return; }
    const float R = grass::DistanceFor(g.set.grassDist);
    const int full = (int)(q.density * grass::kCardShare * grass::kTile * grass::kTile);   // 0.12.7: card clumps
    const int r = (int)std::ceil(R / grass::kTile) + 1;
    const int ptx = (int)std::floor(p.x / grass::kTile), ptz = (int)std::floor(p.z / grass::kTile);
    struct Job { int tx, tz, count; float d; };
    std::vector<Job> jobs;
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const int tx = ptx + dx, tz = ptz + dz;
            const float d = TileDist(tx, tz, p);
            if (d > R) continue;
            const float frac = grass::Fraction(d, q.nearR);
            const int need = std::min(full, (int)std::ceil(full * frac));
            const float k = std::floor(std::log(std::max(frac, 1e-4f)) / std::log(0.6f));
            const int build = std::min(full, (int)std::ceil(full * std::pow(0.6f, k)));
            auto it = g.grassTiles.find(ChunkKey(tx, tz));
            if (it == g.grassTiles.end()) jobs.push_back({ tx, tz, build, d - 1e5f });
            else if (it->second.full != full || it->second.count < need) jobs.push_back({ tx, tz, build, d - 1e5f });
            else if (it->second.count > build * 3) jobs.push_back({ tx, tz, build, d + 1e4f });   // shrink: low priority
        }
    for (auto it = g.grassTiles.begin(); it != g.grassTiles.end();) {
        if (TileDist(it->second.tx, it->second.tz, p) > R + grass::kTile * 1.5f) { glDeleteBuffers(1, &it->second.vbo); it = g.grassTiles.erase(it); }
        else ++it;
    }
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.d < b.d; });
    const double t0 = Now();
    std::vector<float> v;
    for (size_t k = 0; k < jobs.size(); ++k) {
        if (budgetMs >= 0 && k > 0 && (Now() - t0) * 1000.0 > budgetMs) break;
        const Job& j = jobs[k];
        float ymin, ymax;
        grass::BuildTile(j.tx, j.tz, full, j.count, v, ymin, ymax);
        grass::Tile& t = g.grassTiles[ChunkKey(j.tx, j.tz)];
        if (!t.vbo) glGenBuffers(1, &t.vbo);
        t.tx = j.tx; t.tz = j.tz; t.count = j.count; t.full = full;
        t.center = V3((j.tx + 0.5f) * grass::kTile, (ymin + ymax) * 0.5f + 0.5f, (j.tz + 0.5f) * grass::kTile);
        t.radius = len(V3(grass::kTile * 0.5f + 0.3f, (ymax - ymin) * 0.5f + 0.8f, grass::kTile * 0.5f + 0.3f));
        glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
        glBufferData(GL_ARRAY_BUFFER, std::max<size_t>(v.size(), 6) * 4, v.empty() ? nullptr : v.data(), GL_STATIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

#include "map.inl"
// ============================================================================ radar (minimap): 256 x 256 px over 512 m, from the map tiles
constexpr float kRadarSpan = zmap::kMiniSpan;
static void BuildRadar(float cx, float cz)   // blocking: every tile under the minimap (loading, tests)
{
    zmap::Pump(0, cx, cz, 300.f, 1e7);
    zmap::AssembleMini(g.radarTex, cx, cz);
    g.radarX = cx; g.radarZ = cz;
}
static void UpdateRadar()   // per frame: a few ms of tile building, re-assembled when the player moved or tiles came in
{
    zmap::Pump(0, g.pos.x, g.pos.z, 330.f, 2.5);
    const bool moved = std::fabs(g.pos.x - g.radarX) > 32.f || std::fabs(g.pos.z - g.radarZ) > 32.f;
    if (moved || zmap::miniBuilt != zmap::builtCount) {
        zmap::AssembleMini(g.radarTex, g.pos.x, g.pos.z);
        g.radarX = g.pos.x; g.radarZ = g.pos.z;
    }
}

static bool InitGL()
{
    g.progSkin = LinkProgram(kSkinVS, kSkinFS);
    g.progShadow = LinkProgram(kSkinVS, kShadowFS);
    g.progScatterSh = LinkProgram(kScatterVS, kScatterShFS);
    g.progTreeSh = LinkProgram(kTreeVS, kTreeShFS);
    g.progTerrain = LinkProgram(kTerrainVS, kTerrainFS);
    g.progSky = LinkProgram(kSkyVS, kSkyFS);
    g.progPost = LinkProgram(kPostVS, kPostFS);
    g.progBlit = LinkProgram(kPostVS, kBlitFS);
    g.progGrass = LinkProgram(kGrassVS, kGrassFS);
    g.progGrassSh = LinkProgram(kGrassVS, kGrassShFS);
    g.progTerrainSh = LinkProgram(kTerrainVS, kScatterShFS);
    g.progFsr = LinkProgram(kPostVS, kFsrFS);
    g.progFrameGen = LinkProgram(kPostVS, kFrameGenFS);
    g.progRadar = LinkProgram(kRadarVS, kRadarFS);
    g.progCloud = LinkProgram(kSkyVS, kCloudFS);
    g.progCloudTAA = LinkProgram(kSkyVS, kCloudTAAFS);
    g.progMap = LinkProgram(kMapVS, kMapFS);
    g.progMapWx = LinkProgram(kMapVS, kMapWxFS);
    {   // cloud shadow pass: the same cloud functions with a different main()
        static std::string src;
        src = kCloudFS; src = src.substr(0, src.find("void main() {")) + kCloudShadowMain;
        g.progCloudSh = LinkProgram(kSkyVS, src.c_str());
    }
    g.progProp = LinkProgram(kPropVS, kPropFS);
    g.progPropShadow = LinkProgram(kPropShadowVS, kShadowFS);
    g.progScatter = LinkProgram(kScatterVS, kPropFS);
    g.progSnow = LinkProgram(kSnowVS, kSnowFS);
    g.progTree = LinkProgram(kTreeVS, kTreeFS);
    g.progRain = LinkProgram(kRainVS, kRainFS);
    g.progSteam = LinkProgram(kSteamVS, kSteamFS);
    g.progWater = LinkProgram(kWaterVS, kWaterFS);
    g.progUnderBg = LinkProgram(kSkyVS, kUnderBgFS);
    {   // sea surface: a disk of rings around the camera, dense near, sparse far (unit radius, scaled in the VS)
        const int K = 56, M = 96;
        std::vector<float> vtx; std::vector<uint32_t> idx;
        vtx.push_back(0); vtx.push_back(0);
        for (int k = 1; k <= K; ++k) {
            const float r = std::pow((float)k / K, 2.6f);
            for (int m = 0; m < M; ++m) { const float a = 2.f * PI * m / M; vtx.push_back(std::cos(a) * r); vtx.push_back(std::sin(a) * r); }
        }
        for (int m = 0; m < M; ++m) idx.insert(idx.end(), { 0u, (uint32_t)(1 + (m + 1) % M), (uint32_t)(1 + m) });
        for (int k = 1; k < K; ++k)
            for (int m = 0; m < M; ++m) {
                const uint32_t a = 1 + (k - 1) * M + m, b = 1 + (k - 1) * M + (m + 1) % M, c = a + M, d = b + M;
                idx.insert(idx.end(), { a, b, c, b, d, c });
            }
        glGenVertexArrays(1, &g.waterVao); glBindVertexArray(g.waterVao);
        glGenBuffers(1, &g.waterVbo); glBindBuffer(GL_ARRAY_BUFFER, g.waterVbo);
        glBufferData(GL_ARRAY_BUFFER, vtx.size() * 4, vtx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
        glGenBuffers(1, &g.waterIbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.waterIbo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
        g.waterIdx = (GLsizei)idx.size();
        glBindVertexArray(0);
    }
    glGenVertexArrays(1, &g.emptyVao);
    for (int id = 1; id < IT_COUNT; ++id) {   // item models
        const props::Mesh m = id == IT_WATER ? props::Bottle() : id == IT_APPLE ? props::Apple() : id == IT_BEANS ? props::Can()
                            : id == IT_BANDAGE ? props::Bandage() : props::IceAxe();
        App::PropGpu& pg = g.props[id];
        glGenVertexArrays(1, &pg.vao); glBindVertexArray(pg.vao);
        glGenBuffers(1, &pg.vbo); glBindBuffer(GL_ARRAY_BUFFER, pg.vbo);
        glBufferData(GL_ARRAY_BUFFER, m.v.size() * sizeof(props::Vtx), m.v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &pg.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, pg.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(props::Vtx), (void*)24);
        glBindVertexArray(0);
        pg.n = (GLsizei)m.i.size();
    }
    birds::InitGpu();
    scatter::InitGpu(g.progScatter, g.progTree);
    glGenVertexArrays(1, &g.steamVao); glBindVertexArray(g.steamVao);
    glGenBuffers(1, &g.steamVbo); glBindBuffer(GL_ARRAY_BUFFER, g.steamVbo);
    glBufferData(GL_ARRAY_BUFFER, 128 * 5 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, (void*)12);
    glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0);
    {   // tileable 3D cloud noise (Perlin-Worley + Worley octaves), built once on the CPU
        std::vector<uint8_t> vox; clouds::Build(vox);
        glGenTextures(1, &g.noiseTex);
        glBindTexture(GL_TEXTURE_3D, g.noiseTex);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, clouds::kNoise, clouds::kNoise, clouds::kNoise, 0, GL_RGBA, GL_UNSIGNED_BYTE, vox.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
        glBindTexture(GL_TEXTURE_3D, 0);
    }
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && std::strstr(ext, "GL_EXT_texture_filter_anisotropic")) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &g.maxAniso);
    ZLOG("GL %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    g.gpuTier = GpuTier((const char*)glGetString(GL_RENDERER));
    ZLOG("GPU tier %d", g.gpuTier);
    {
        std::vector<uint8_t> id = LoadAsset("ui/icons.png");
        int iw = 0, ih = 0, n = 0;
        uint8_t* ip = id.empty() ? nullptr : stbi_load_from_memory(id.data(), (int)id.size(), &iw, &ih, &n, 1);
        if (!ip) ZERR("ui/icons.png: decode failed");
        if (!g.ui.Init(LoadAsset("fonts/Oswald.ttf"), ip, iw, ih)) ZERR("font init failed");
        if (ip) stbi_image_free(ip);
    }
    {
        const std::vector<uint8_t> md = LoadAsset("map/terrain.hm");
        if (!terrain::loadMap(md.data(), md.size())) ZERR("map/terrain.hm: load failed (procedural world)");
        const std::vector<uint8_t> rv = LoadAsset("map/rivers.txt");
        terrain::setRiverMouths(std::string(rv.begin(), rv.end()));
    }
    {
        static const char* tn[4] = { "terrain/grass.jpg", "terrain/meadow.jpg", "terrain/dirt.jpg", "terrain/rock.jpg" };
        for (int i = 0; i < 4; ++i) if (!(g.terrTex[i] = LoadTextureAsset(tn[i]))) ZERR("%s: load failed", tn[i]);
        if (!(g.loadTex = LoadTextureAsset("ui/loading.jpg", &g.loadTexW, &g.loadTexH))) ZERR("loading.jpg: load failed");
        else { glBindTexture(GL_TEXTURE_2D, g.loadTex);
               glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
        if (!(g.moonTex = LoadTextureAsset("sky/moon.jpg"))) ZERR("moon.jpg: load failed");
        if (!(g.fogNoiseTex = LoadTextureAsset("fx/fognoise.jpg"))) ZERR("fognoise.jpg: load failed");
        if (!(g.flareTex = LoadTextureAsset("ui/flare.png"))) ZERR("flare.png: load failed");
        else { glBindTexture(GL_TEXTURE_2D, g.flareTex); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
    }
    InitTerrain();
    InitGrass();
    CreateShadowMap();
    return true;
}

// ============================================================================ EGL
static float TargetFps() { static const float f[3] = { 30.f, 60.f, 120.f }; return f[std::clamp(g.set.fps, 0, 2)]; }
// frame rate: ask the display for the chosen refresh rate (Android 11+, ANativeWindow_setFrameRate, looked up at run
// time because the app also runs on older phones), sync to it, and cap in software so a 120 Hz panel stays at 30 / 60
static void ApplySwapInterval()
{
    if (g.dpy == EGL_NO_DISPLAY) return;
#ifdef __ANDROID__
    if (g.app && g.app->window) {
        using SetFrameRate = int32_t (*)(ANativeWindow*, float, int8_t);
        static SetFrameRate fn = (SetFrameRate)dlsym(RTLD_DEFAULT, "ANativeWindow_setFrameRate");
        if (fn) fn(g.app->window, g.set.fps == 0 ? 60.f : TargetFps(), 0);
    }
#endif
    eglSwapInterval(g.dpy, g.set.vsync ? 1 : 0);
}

static bool InitDisplay()
{
    if (g.dpy == EGL_NO_DISPLAY) {
        g.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(g.dpy, nullptr, nullptr);
        const EGLint attrs24[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                   EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE };
        const EGLint attrs16[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                   EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE };
        EGLint n = 0;
        if (!eglChooseConfig(g.dpy, attrs24, &g.cfg, 1, &n) || n == 0) eglChooseConfig(g.dpy, attrs16, &g.cfg, 1, &n);
        if (n == 0) { ZERR("no EGL config"); return false; }
    }
    g.surf = eglCreateWindowSurface(g.dpy, g.cfg, (EGLNativeWindowType)g.app->window, nullptr);
    if (g.ctx == EGL_NO_CONTEXT) {
        const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
        g.ctx = eglCreateContext(g.dpy, g.cfg, EGL_NO_CONTEXT, ca);
        if (g.ctx == EGL_NO_CONTEXT) { ZERR("OpenGL ES 3.0 is required"); return false; }
        if (!eglMakeCurrent(g.dpy, g.surf, g.surf, g.ctx)) return false;
        InitGL();
        { const bool fresh = g.freshSettings; ApplyDeviceDefaults(); if (fresh) { CreateShadowMap(); ApplySwapInterval(); } }
    } else if (!eglMakeCurrent(g.dpy, g.surf, g.surf, g.ctx)) return false;
    eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &g.W);
    eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &g.H);
    ApplySwapInterval();
    g.glReady = true;
    return true;
}

static void TermSurface()
{
    if (g.dpy != EGL_NO_DISPLAY) {
        eglMakeCurrent(g.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (g.surf != EGL_NO_SURFACE) eglDestroySurface(g.dpy, g.surf);
    }
    g.surf = EGL_NO_SURFACE;
    g.glReady = false;
}

// ============================================================================ rendering
struct View { M4 view, proj, vp; V3 eye; float farZ; bool world; };


static void UploadBones(GLuint prog, const Pose& p)
{
    float buf[159 * 4];
    const size_t n = std::min<size_t>(p.skin.size(), 53);
    std::memset(buf, 0, sizeof buf);
    for (size_t i = 0; i < n; ++i)
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c) buf[(i * 3 + r) * 4 + c] = p.skin[i](r, c);
    glUniform4fv(glGetUniformLocation(prog, "uBones"), 159, buf);
}

// 24 hour cycle: sun path (rises ~6:00 in the east, highest at noon toward the south, sets ~18:00), moon opposite.
static void ComputeEnv(float tod)
{
    App::Env& e = g.env;
    const float h = (tod / 24.f) * 2.f * PI - PI;        // 0 at noon
    float sw[4]; SeasonWeights(g.wx.hours, sw);   // 0.12.6: low winter sun, high summer sun
    const float tilt = rad(32.f - 4.f * sw[1] + 7.f * sw[2] + 16.f * sw[3] + 3.f * sw[0]);
    e.sun = norm(V3(-std::sin(h), std::cos(h) * std::cos(tilt), std::cos(h) * std::sin(tilt)) + V3(0, 0.04f, 0));
    e.moon = norm(V3(std::sin(h) * 0.9f, -std::cos(h) * std::cos(tilt) + 0.08f, -std::cos(h) * std::sin(tilt) + 0.2f));
    const float el = e.sun.y;
    e.day = smooth01((el + 0.04f) / 0.30f);                 // 0 night .. 1 day
    e.night = 1.f - smooth01((el + 0.12f) / 0.14f);         // fully night when the sun is 7 deg below the horizon
    const float dusk = std::exp(-(el * el) / (0.16f * 0.16f));   // orange around sunrise / sunset
    const V3 sunDay(3.1f, 2.85f, 2.45f), sunLow(2.7f, 1.35f, 0.55f), moonC(0.32f, 0.38f, 0.55f);
    if (el > -0.02f) {
        e.light = e.sun;
        const float up = smooth01((el + 0.02f) / 0.10f);
        e.lightCol = mixc(sunLow, sunDay, smooth01(el / 0.35f)) * up;
        e.shadowW = up;
    } else {
        e.light = e.moon;
        const float up = smooth01((-el - 0.02f) / 0.10f) * smooth01(e.moon.y / 0.15f);
        e.lightCol = moonC * up;
        e.shadowW = up * 0.8f;
    }
    // very low sun / moon: the character's shadow turns into long thin streaks across the ground (the "lines" on the
    // ground at night); real shadows that long are too faint to see, so fade them out instead
    e.shadowW *= el > -0.02f ? smooth01((e.light.y - 0.06f) / 0.10f) : smooth01((e.light.y - 0.14f) / 0.16f);
    if (e.light.y < 0.08f) e.light = norm(V3(e.light.x, 0.08f, e.light.z));   // keep the lighting sane near the horizon
    e.sky = mixc(mixc(V3(0.020f, 0.028f, 0.050f), V3(0.30f, 0.26f, 0.30f), smooth01((el + 0.15f) / 0.15f)), V3(0.36f, 0.46f, 0.62f), smooth01(el / 0.3f));
    e.gnd = mixc(V3(0.010f, 0.010f, 0.012f), V3(0.16f, 0.15f, 0.11f), e.day);
    e.fog = mixc(mixc(V3(0.020f, 0.028f, 0.050f), V3(0.80f, 0.50f, 0.36f), smooth01((el + 0.15f) / 0.15f)), V3(0.60f, 0.68f, 0.80f), smooth01((el - 0.02f) / 0.22f));
    e.fog = mixc(e.fog, V3(0.80f, 0.50f, 0.36f), dusk * 0.35f * e.day);
    e.zenith = mixc(mixc(V3(0.004f, 0.007f, 0.018f), V3(0.16f, 0.20f, 0.42f), smooth01((el + 0.15f) / 0.15f)), V3(0.16f, 0.30f, 0.62f), smooth01(el / 0.3f));
    // overcast while it rains: the sun is hidden behind the rain clouds, the sky and the haze go grey
    const float r = std::max(smooth01(g.wx.rain), Overcast() * 0.55f);
    if (r > 0.f) {
        const V3 grey = V3(0.30f, 0.32f, 0.35f) * (0.12f + 0.88f * e.day);
        e.lightCol = e.lightCol * (1.f - 0.82f * r);
        e.shadowW *= 1.f - r;
        e.sky = mixc(e.sky, grey * 1.1f, r * 0.8f);
        e.fog = mixc(e.fog, grey * 1.2f, r * 0.85f);
        e.zenith = mixc(e.zenith, grey * 0.8f, r * 0.85f);
    }
    // 0.12.6 seasons: autumn haze is warm and brownish (Docs reference: the grey-gold autumn horizon), winter air
    // is cold, pale and blue-grey, spring is clear and fresh
    if (sw[2] > 0.f || sw[3] > 0.f || sw[0] > 0.f) {
        const float b = 0.25f + 0.75f * e.day;
        const float lum = (e.fog.x + e.fog.y + e.fog.z) / 3.f;
        e.fog = mixc(e.fog, V3(1.06f, 0.98f, 0.84f) * lum, 0.45f * sw[2] * b);
        e.fog = mixc(e.fog, V3(0.94f, 0.99f, 1.08f) * lum * 1.08f, 0.55f * sw[3] * b);
        e.sky = mixc(e.sky, V3(e.sky.x * 1.04f, e.sky.y * 0.99f, e.sky.z * 0.90f), 0.6f * sw[2]);
        e.sky = mixc(e.sky, V3((e.sky.x + e.sky.y + e.sky.z) / 3.f * 0.95f, (e.sky.x + e.sky.y + e.sky.z) / 3.f, (e.sky.x + e.sky.y + e.sky.z) / 3.f * 1.08f), 0.4f * sw[3]);
        e.gnd = mixc(e.gnd, V3(0.17f, 0.13f, 0.08f) * e.day, 0.5f * sw[2]);
        e.gnd = mixc(e.gnd, V3(0.18f, 0.18f, 0.19f) * e.day, 0.45f * sw[3]);
        const V3 lt = V3(1, 1, 1) + (V3(1.04f, 0.97f, 0.86f) - V3(1, 1, 1)) * sw[2] + (V3(0.95f, 0.98f, 1.06f) - V3(1, 1, 1)) * sw[3];
        e.lightCol = V3(e.lightCol.x * lt.x, e.lightCol.y * lt.y, e.lightCol.z * lt.z);
    }
    // 0.12.6: shadows weaken as the sky clouds over (soft and faint under a grey sky, Docs reference
    // what-does-the-exclamation-on-the-hud-mean-*.jpg) and fade while a passing cloud hides the sun
    e.shadowW *= 1.f - 0.75f * smooth01((g.wx.cov - 0.30f) / 0.55f);
    e.shadowW *= 0.18f + 0.82f * clampf(g.sunLit, 0.f, 1.f);
    // foggy day (0.10.0, Docs reference photo i-spent-the-day-updating-the-fog-in-my-horror-road-trip-v0-*.png): by
    // day the air keeps a soft warm grey-mauve haze (sRGB ~172,164,164 sky, ~163,154,154 fog over the fields), the light
    // is muted and the colours of the land wash out with distance. A light haze always, a thick bank in FOG weather,
    // almost none on hot clear SUMMER days (warm golden light instead). The ambient light follows the haze: no fixed
    // colour, it changes with the sun height, the weather and the fog around you.
    {
        const float hazeBase = 0.35f * (1.f - 0.85f * g.wx.heat);
        const float fd = e.day * clampf(hazeBase + 0.75f * g.wx.fog, 0.f, 1.f);
        e.dayFog = fd;
        if (fd > 0.f) {
            const float b = 0.35f + 0.65f * smooth01(el / 0.35f);              // dimmer when the sun is low
            const V3 fogDay = mixc(V3(0.44f, 0.40f, 0.39f), V3(0.56f, 0.40f, 0.32f), dusk * 0.6f) * b;
            e.fog = mixc(e.fog, fogDay, fd);
            e.sky = mixc(e.sky, fogDay * 0.85f, fd * 0.75f);
            e.zenith = mixc(e.zenith, fogDay * 0.62f, fd * 0.55f);
            e.gnd = mixc(e.gnd, V3(0.12f, 0.11f, 0.10f) * b, fd * 0.5f);
            // muted, slightly warm grey light through the haze (thick fog: soft shadows)
            const float lum = (e.lightCol.x + e.lightCol.y + e.lightCol.z) / 3.f;
            e.lightCol = mixc(e.lightCol, V3(1.03f, 0.97f, 0.92f) * lum, 0.45f * fd) * (1.f - 0.25f * fd - 0.4f * g.wx.fog * e.day);
            e.shadowW *= 1.f - 0.6f * g.wx.fog;
        }
        // summer: hot, clear, golden light, deep blue zenith
        const float su = g.wx.heat * e.day;
        if (su > 0.f) {
            const V3 t = mixc(V3(1, 1, 1), V3(1.10f, 1.02f, 0.86f), su);
            e.lightCol = V3(e.lightCol.x * t.x, e.lightCol.y * t.y, e.lightCol.z * t.z);
            e.zenith = mixc(e.zenith, V3(0.10f, 0.24f, 0.60f), su * 0.4f);
            e.fog = mixc(e.fog, V3(0.72f, 0.66f, 0.54f) * smooth01(el / 0.35f), su * 0.3f);
        }
    }
    // misty moonlit night (Docs reference photo 17969098787445986522453985699025.jpg): after sunset the scene slides
    // into a cold, almost colourless grey-green haze lit by the moon. Not a fixed colour: it follows the light that is
    // actually there - the afterglow of the set sun first, then the moon, brighter the higher it climbs; with the moon
    // down the night stays dark blue
    if (g.set.dusk) e.moon = norm(V3(0.62f, 0.55f, 0.40f));   // always dusk: the full moon stands ~33 deg up in the east
    const float moonUp = smooth01((e.moon.y + 0.02f) / 0.20f), moonHigh = smooth01(e.moon.y / 0.6f);
    e.mood = g.set.dusk ? 1.f : smooth01((0.05f - el) / 0.17f) * moonUp;
    if (e.mood > 0.f) {
        const float glow = g.set.dusk ? 0.35f : std::exp(-((el + 0.04f) * (el + 0.04f)) / (0.07f * 0.07f));   // afterglow
        const float b = 0.6f + 0.4f * moonHigh;
        const V3 lc = mixc(V3(0.36f, 0.42f, 0.45f), V3(0.42f, 0.46f, 0.47f), glow) * b;
        const V3 sky = mixc(V3(0.10f, 0.115f, 0.12f), V3(0.13f, 0.135f, 0.13f), glow) * b;
        const V3 fog = mixc(V3(0.095f, 0.11f, 0.112f), V3(0.12f, 0.125f, 0.12f), glow) * b;
        const float m = e.mood;
        if (el <= -0.02f || g.set.dusk) { e.light = e.moon; e.lightCol = mixc(e.lightCol, lc, m); e.shadowW = lerpf(e.shadowW, 0.55f * moonUp, m); }
        e.sky = mixc(e.sky, sky, m);
        e.gnd = mixc(e.gnd, V3(0.022f, 0.026f, 0.026f) * b, m);
        e.fog = mixc(e.fog, fog, m);
        e.zenith = mixc(e.zenith, V3(0.07f, 0.08f, 0.085f) * b, m);
        if (g.set.dusk) { e.night = 0.85f; e.day = 0.f; }
    }
    // ground mist (per metre): thick on moonlit nights, a light haze around sunrise
    e.mist = 0.0062f * e.mood + 0.0016f * std::exp(-((el - 0.06f) * (el - 0.06f)) / (0.1f * 0.1f)) * (1.f - e.mood);
    e.mist += (0.0018f * (1.f - g.wx.heat) + 0.0090f * g.wx.fog) * e.day * (1.f - e.mood);   // the day haze / fog banks
}
static const float kDuskTod = 18.45f;   // the sun ~3 deg below the horizon

// colour of the sea water itself (linear), lit by the sun / sky from above, darker the deeper the camera is
static V3 UnderwaterCol(float camY)
{
    const App::Env& e = g.env;
    const V3 lit = e.lightCol * (std::max(0.f, e.light.y) * 0.7f) + e.sky;
    const float k = std::exp(std::min(0.f, camY) * 0.045f);
    return V3(0.006f * lit.x, 0.035f * lit.y, 0.045f * lit.z) * k;
}
static bool PerfMode() { return g.set.preset == 0; }   // graphics preset PERFORMANCE: shader effects off
static bool FxCut(int lvl) { return g.set.dynPerf && g.perf.level >= lvl; }   // adaptive performance: drop the costly effects
// ground fog (per metre): thick misty dusk, a light morning haze otherwise
static float MistDensity() { return g.env.mist; }
static void SetWindUniforms(GLuint p)
{
    // 0.12.0: no wind in the foliage (the gust waves through grass, plants and trees were removed)
    glUniform1f(glGetUniformLocation(p, "uSnowFlat"), smooth01((g.wx.snow - 0.3f) / 0.5f));
}
static void SetLightUniforms(GLuint p, const View& v, const M4& lightVP, bool studio)
{
    const App::Env& e = g.env;
    const V3 sun = studio ? norm(V3(0.6f, 0.55f, 0.75f)) : e.light;
    glUniform3f(glGetUniformLocation(p, "uSunDir"), sun.x, sun.y, sun.z);
    if (studio) {
        glUniform3f(glGetUniformLocation(p, "uSunCol"), 3.0f, 2.85f, 2.7f);
        glUniform3f(glGetUniformLocation(p, "uSkyCol"), 0.30f, 0.32f, 0.36f);
        glUniform3f(glGetUniformLocation(p, "uGndCol"), 0.06f, 0.05f, 0.05f);
        glUniform1f(glGetUniformLocation(p, "uFogDen"), 0.f);
        glUniform3f(glGetUniformLocation(p, "uFogCol"), 0.60f, 0.68f, 0.80f);
    } else {
        glUniform3f(glGetUniformLocation(p, "uSunCol"), e.lightCol.x, e.lightCol.y, e.lightCol.z);
        glUniform3f(glGetUniformLocation(p, "uSkyCol"), e.sky.x, e.sky.y, e.sky.z);
        glUniform3f(glGetUniformLocation(p, "uGndCol"), e.gnd.x, e.gnd.y, e.gnd.z);
        glUniform1f(glGetUniformLocation(p, "uFogDen"), 1.9f / ViewDistance() * (1.f + 1.2f * e.dayFog + 7.f * g.wx.fog * e.day));
        glUniform3f(glGetUniformLocation(p, "uFogCol"), e.fog.x, e.fog.y, e.fog.z);
    }
    glUniform1f(glGetUniformLocation(p, "uMist"), studio ? 0.f : MistDensity());
    glUniform1f(glGetUniformLocation(p, "uMistY"), terrain::kSeaLevel + std::max(0.f, terrain::groundAt(v.eye.x, v.eye.z)) * 0.6f);
    glUniform1f(glGetUniformLocation(p, "uMistGlow"), 1.f);
    glUniform3f(glGetUniformLocation(p, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
    {
        const bool under = v.world && !studio && v.eye.y < terrain::kSeaLevel;
        const V3 uc = UnderwaterCol(v.eye.y);
        glUniform1f(glGetUniformLocation(p, "uUnder"), under ? 1.f : 0.f);
        glUniform3f(glGetUniformLocation(p, "uUnderCol"), uc.x, uc.y, uc.z);
    }
    glUniformMatrix4fv(glGetUniformLocation(p, "uLightVP"), 1, GL_FALSE, lightVP.m);
    glUniformMatrix4fv(glGetUniformLocation(p, "uVP"), 1, GL_FALSE, v.vp.m);
    glUniform1f(glGetUniformLocation(p, "uShadowOn"), g.shadowSize ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(p, "uShadowW"), studio ? 1.f : e.shadowW);
    {   // 0.12.6 seasons (autumn, winter, spring)
        float sw[4]; SeasonWeights(g.wx.hours, sw);
        if (studio || !v.world) sw[2] = sw[3] = sw[0] = 0.f;
        glUniform4f(glGetUniformLocation(p, "uSeason"), sw[2], sw[3], sw[0], 0.f);
        scatter::seasonU[0] = sw[2]; scatter::seasonU[1] = sw[3]; scatter::seasonU[2] = sw[0];
    }
    glUniform1f(glGetUniformLocation(p, "uShadowTexel"), g.shadowSize ? 1.f / g.shadowSize : 0.f);
    glUniform1i(glGetUniformLocation(p, "uShadowTaps"), g.set.shadows >= 2 ? 9 : 1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g.shadowTex);
    glUniform1i(glGetUniformLocation(p, "uShadow"), 2);
    {   // world shadows: sharp sunlight by day; under the moon wider soft edges and fainter
        const bool on = v.world && !studio && g.wshOk;
        const float moonLit = g.env.light.y > 0.f && g.env.sun.y < -0.02f ? 1.f : g.env.mood;
        glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D, on ? g.wshTex : 0);
        glUniform1i(glGetUniformLocation(p, "uWShadow"), 15);
        glUniformMatrix4fv(glGetUniformLocation(p, "uWLightVP"), 1, GL_FALSE, g.wshVP.m);
        glUniform4f(glGetUniformLocation(p, "uWShadowP"), on ? 1.f : 0.f, g.wshSize ? 1.f / g.wshSize : 0.f,
                    lerpf(1.4f, 4.0f, moonLit), lerpf(1.0f, 0.72f, moonLit));
    }
    const bool csh = v.world && !studio && g.set.clouds > 0 && g.cloudShOk;
    glActiveTexture(GL_TEXTURE11); glBindTexture(GL_TEXTURE_2D, csh ? g.cloudShTex : 0);
    glUniform1i(glGetUniformLocation(p, "uCloudSh"), 11);
    glUniform4f(glGetUniformLocation(p, "uCloudShXf"), g.cloudShX, g.cloudShZ, 1.f / kCloudShSize, csh ? 1.f : 0.f);
    // ---- 0.11.0
    const bool fx = v.world && !studio && !PerfMode();
    glUniform1i(glGetUniformLocation(p, "uTonemap"), g.set.tonemap);
    glUniform1f(glGetUniformLocation(p, "uScatter"), fx && g.set.scatterAtm ? 1.f : 0.f);
    {   // far terrain shadows (unit 13)
        const bool on = fx && g.fshOk;
        glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, on ? g.fshTex : 0);
        glUniform1i(glGetUniformLocation(p, "uFShadow"), 13);
        glUniformMatrix4fv(glGetUniformLocation(p, "uFLightVP"), 1, GL_FALSE, g.fshVP.m);
        glUniform4f(glGetUniformLocation(p, "uFShadowP"), on ? 1.f : 0.f, g.fshSize ? 1.f / g.fshSize : 0.f, 6.f, 0.92f);
    }
    {   // screen-space reflections: last frame's picture (unit 6) and depth (unit 14)
        const bool on = fx && g.set.ssr > 0 && g.ssrOk && v.eye.y > terrain::kSeaLevel && !FxCut(2);
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, on ? g.ssrTex : 0);
        glUniform1i(glGetUniformLocation(p, "uSSRCol"), 6);
        glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, on ? g.sceneDepthB : 0);
        glUniform1i(glGetUniformLocation(p, "uSSRDepth"), 14);
        glUniformMatrix4fv(glGetUniformLocation(p, "uSSRVP"), 1, GL_FALSE, g.ssrVP.m);
        glUniform4f(glGetUniformLocation(p, "uSSRP"), on ? 1.f : 0.f, g.ssrNear, g.ssrFar, g.set.ssr >= 2 ? 28.f : 14.f);
    }
    glUniform1f(glGetUniformLocation(p, "uSnow"), v.world && !studio ? g.wx.snow : 0.f);
    glUniform1f(glGetUniformLocation(p, "uSnowY"), g.wx.snowY);
    glUniform1f(glGetUniformLocation(p, "uDither"), v.world && !studio && g.set.dither ? 0.9f : 0.f);
    SetWindUniforms(p);
    glActiveTexture(GL_TEXTURE0);
}

// post uniforms of the 0.11.0 effects (contact shadows, RTGI, volumetric fog, heat haze)
static void PostExtras(const View& v, bool studio)
{
    const GLuint p = g.progPost;
    const bool fx = v.world && !studio && !PerfMode() && v.eye.y >= terrain::kSeaLevel;
    const float lite = g.set.dynPerf && g.perf.level >= 1 ? 0.5f : 1.f;   // adaptive performance: cheaper
    glUniformMatrix4fv(glGetUniformLocation(p, "uVPc"), 1, GL_FALSE, v.vp.m);
    glUniform3f(glGetUniformLocation(p, "uSunL"), g.env.light.x, g.env.light.y, g.env.light.z);
    glUniform1f(glGetUniformLocation(p, "uContact"), fx && g.set.contactSh && g.set.shadows > 0 ? 0.42f * g.env.shadowW * (1.f - Overcast()) : 0.f);
    glUniform1i(glGetUniformLocation(p, "uRtgi"), fx && lite > 0.75f ? g.set.rtgi : 0);
    glUniform1f(glGetUniformLocation(p, "uRtgiAmt"), 0.85f);
    {   // volumetric fog with the world / horizon shadow maps
        const bool on = fx && g.set.volFog > 0 && !FxCut(3);
        glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D, on && g.wshOk ? g.wshTex : 0);
        glUniform1i(glGetUniformLocation(p, "uPWShadow"), 15);
        glUniformMatrix4fv(glGetUniformLocation(p, "uPWVP"), 1, GL_FALSE, g.wshVP.m);
        glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, on && g.fshOk ? g.fshTex : 0);
        glUniform1i(glGetUniformLocation(p, "uPFShadow"), 13);
        glUniformMatrix4fv(glGetUniformLocation(p, "uPFVP"), 1, GL_FALSE, (g.fshOk ? g.fshVP : M4()).m);
        // density: a light haze always, thicker in morning fog, mist, rain and snow; light shafts show best at a low sun
        const float dens = 0.0016f + 0.006f * g.wx.fog + 0.004f * g.wx.rain + 0.005f * g.wx.snowFall + 0.6f * MistDensity();
        const int steps = (int)((g.set.volFog >= 2 ? 24 : 12) * lite);
        const float low = std::exp(-(g.env.sun.y * g.env.sun.y) / (0.3f * 0.3f));
        const V3 col = g.env.lightCol * (0.35f + 0.65f * low) * 0.20f * g.env.shadowW + g.env.fog * 0.05f;
        // without any shadow map the fog would only brighten evenly (no shafts): keep it off then
        const bool any = (g.wshOk || g.fshOk);
        glUniform4f(glGetUniformLocation(p, "uVolFog"), on && any ? 1.f : 0.f, dens, (float)std::max(6, steps), g.set.volFog >= 2 ? 220.f : 140.f);
        glUniform3f(glGetUniformLocation(p, "uVolCol"), col.x, col.y, col.z);
        glUniform2f(glGetUniformLocation(p, "uPShOn"), on && g.wshOk ? 1.f : 0.f, on && g.fshOk ? 1.f : 0.f);
        glUniform1f(glGetUniformLocation(p, "uMistYp"), terrain::kSeaLevel + std::max(0.f, terrain::groundAt(v.eye.x, v.eye.z)) * 0.6f);
    }
    {   // heat haze in summer heat by day
        const float h = fx && g.set.heatHaze ? smooth01((g.wx.heat - 0.35f) / 0.5f) * smooth01(g.env.sun.y / 0.35f) * (1.f - g.wx.rain) : 0.f;
        glUniform1f(glGetUniformLocation(p, "uHeat"), h);
    }
    glActiveTexture(GL_TEXTURE0);
}

static void DrawCharacter(GLuint prog, const M4& model, bool shadow, bool hideHead = false)
{
    if (!g.character || !g.character->ok) return;
    glUseProgram(prog);
    if (hideHead && !g.pose.skin.empty()) {
        // first person: collapse the head into a point so the camera does not see the inside of it (the shadow keeps it)
        Pose p = g.pose;
        const int hb = g.character->model.bone("head");
        if (hb >= 0) { M4 z = scale4(0.f); z(3, 3) = 1; const V3 h(p.world[hb](0, 3), p.world[hb](1, 3), p.world[hb](2, 3)); p.skin[hb] = translate(h) * z; }
        UploadBones(prog, p);
    } else UploadBones(prog, g.pose);
    glUniformMatrix4fv(glGetUniformLocation(prog, "uModel"), 1, GL_FALSE, model.m);
    const GLint uFlags = glGetUniformLocation(prog, "uFlags"), uHasNrm = glGetUniformLocation(prog, "uHasNrm");
    glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
    glUniform1i(glGetUniformLocation(prog, "uNrm"), 1);
    for (const ZPart& p : g.character->model.parts) {
        if (shadow && (p.flags & ZP_EYE)) continue;
        if (hideHead && ((p.flags & (ZP_EYE | ZP_ALPHA)) || p.name.find("teeth") != std::string::npos || p.name.find("tongue") != std::string::npos)) continue;
        if (shadow && g.set.shadows < 3 && (p.name.find("eyebrow") != std::string::npos || p.name.find("eyelash") != std::string::npos)) continue;
        if (p.flags & ZP_TWOSIDED) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
        glUniform1i(uFlags, (GLint)p.flags);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, p.texId);
        if (!shadow) {
            glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, p.nrmId);
            glUniform1f(uHasNrm, p.nrmId ? 1.f : 0.f);
        }
        glBindVertexArray(p.vao);
        glDrawElements(GL_TRIANGLES, (GLsizei)p.vcount, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

static bool SphereVisible(const M4& vp, V3 c, float r)
{
    // Gribb-Hartmann planes
    for (int i = 0; i < 6; ++i) {
        const int row = i / 2; const float sg = (i & 1) ? -1.f : 1.f;
        float a = vp(3, 0) + sg * vp(row, 0), b = vp(3, 1) + sg * vp(row, 1), cc = vp(3, 2) + sg * vp(row, 2), d = vp(3, 3) + sg * vp(row, 3);
        float l = std::sqrt(a * a + b * b + cc * cc);
        if ((a * c.x + b * c.y + cc * c.z + d) / l < -r) return false;
    }
    return true;
}

static M4 InverseGeneral(const M4& a)
{
    // 4x4 inverse (cofactor), used for the sky ray reconstruction
    const float* m = a.m; float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    M4 r; if (std::fabs(det) < 1e-12f) return r;
    det = 1.f / det; for (int i = 0; i < 16; ++i) r.m[i] = inv[i] * det;
    return r;
}

// matrix of an item in the hand(s), from the grip the animator computed (model space -> world through charModel)
static M4 FrameM(V3 o, V3 x, V3 y, V3 z) { M4 m; m(0, 0) = x.x; m(1, 0) = x.y; m(2, 0) = x.z; m(0, 1) = y.x; m(1, 1) = y.y; m(2, 1) = y.z;
    m(0, 2) = z.x; m(1, 2) = z.y; m(2, 2) = z.z; m(0, 3) = o.x; m(1, 3) = o.y; m(2, 3) = o.z; return m; }
static bool HeldMatrix(const M4& charModel, int id, M4& out)
{
    const Pose& p = g.pose; const AnimState& as = g.animState;
    if (p.world.empty() || as.holdW < 0.05f) return false;
    const int kind = HoldKind(id);
    const V3 Z(0, 0, 1);
    if (kind == 3) {   // ice axe: the shaft gripped in the fist (like a hammer), head forward and up, pick down;
                       // when climbing the same fist grip swings the pick into the slope (pick forward)
        const float cw = smooth01(as.climbW);
        const V3 d = p.gripDir[1], th = p.gripThumb[1];
        // shaft out of the thumb side of the fist, pointing forward (never across the thigh)
        V3 yw = Z * 0.9f + th * 0.35f - d * 0.3f; yw = yw - d * (dot(yw, d) * 0.6f);
        V3 y = norm(lerp(norm(yw), th, cw));
        V3 zw = d - y * dot(d, y), zc = Z - y * dot(Z, y);
        V3 z = lerp(len(zw) > 1e-3f ? norm(zw) : p.gripN[1], len(zc) > 1e-3f ? norm(zc) : p.gripN[1], cw);
        z = norm(z - y * dot(z, y));
        const V3 x = norm(cross(y, z));
        const V3 o = p.grip[1] + p.gripN[1] * 0.018f - y * 0.10f;        // inside the closed fingers, gripped near the spike end
        // piolet canne (moderate) and the braced stance on steep ground (0.11.0): fist / palm on the head, the shaft
        // down and forward with the spike in the slope (steeper forward when braced on steep ground)
        const float caneW = cw;
        if (caneW > 0.01f) {
            const V3 Y(0, 1, 0);
            const V3 yc = norm(V3(0, 1, -lerpf(0.35f, 0.75f, smooth01(as.axeTracW)))), zc = norm(Z - yc * dot(Z, yc)), xc = norm(cross(yc, zc));
            const V3 oc = p.grip[1] - Y * 0.035f - yc * 0.46f;
            const V3 yy = norm(lerp(y, yc, caneW)); V3 zz = norm(lerp(z, zc, caneW)); zz = norm(zz - yy * dot(zz, yy));
            out = charModel * FrameM(lerp(o, oc, caneW), norm(cross(yy, zz)), yy, zz);
            (void)xc;
            return true;
        }
        out = charModel * FrameM(o, x, y, z);
        return true;
    }
    if (kind == 2) {   // both hands around the can
        const V3 o = (p.grip[0] + p.grip[1]) * 0.5f;
        V3 y = norm(p.gripThumb[0] + p.gripThumb[1]);
        V3 z = norm(Z - y * dot(Z, y)); const V3 x = norm(cross(y, z));
        out = charModel * FrameM(o - z * 0.04f, x, y, z);
        return true;
    }
    // one hand: the item sits in the palm, its long axis along the thumb
    const V3 y = p.gripThumb[1];
    V3 z = p.gripN[1]; z = norm(z - y * dot(z, y));
    const V3 x = norm(cross(y, z));
    // round apple: on the upturned palm (its frame sits the apple 4 cm off the palm); bottles / bandage: in the fist
    out = charModel * FrameM(p.grip[1] + z * (id == IT_APPLE ? -0.004f : 0.012f), x, y, z);
    return true;
}
static void DrawProp(int id, const M4& m)
{
    if (id <= IT_NONE || id >= IT_COUNT || !g.props[id].n) return;
    glUniformMatrix4fv(glGetUniformLocation(g.progProp, "uModel"), 1, GL_FALSE, m.m);
    glBindVertexArray(g.props[id].vao);
    glDrawElements(GL_TRIANGLES, g.props[id].n, GL_UNSIGNED_SHORT, nullptr);
}
// 0.12.5: the worn backpack: rigidly attached to spine_03 (follows the upper back through every animation)
static bool PackMatrix(const M4& charModel, M4& out)
{
    if (!g.packOn || !g.character || !g.character->ok || !g.character->pack.n) return false;
    const int b = g.character->fit.spine3;
    if (b < 0 || b >= (int)g.pose.skin.size()) return false;
    out = charModel * g.pose.skin[b];
    return true;
}
static bool HasItem(int id)
{
    for (const Slot& s : g.hotbar) if (s.id == id && s.n > 0) return true;
    for (const Slot& s : g.bag) if (s.id == id && s.n > 0) return true;
    return false;
}
// the pack itself (+ the ice axe strapped on it when it is carried but not in the hands)
static void DrawPack(GLuint prog, const M4& charModel, int heldId)
{
    M4 pm;
    if (!PackMatrix(charModel, pm)) return;
    const GLint uM = glGetUniformLocation(prog, "uModel");
    glUniformMatrix4fv(uM, 1, GL_FALSE, pm.m);
    glBindVertexArray(g.character->pack.vao);
    glDrawElements(GL_TRIANGLES, g.character->pack.n, GL_UNSIGNED_SHORT, nullptr);
    const bool inHands = heldId == IT_ICEAXE && g.animState.holdW > 0.05f;
    if (!inHands && (HasItem(IT_ICEAXE) || g.heldPreview == IT_ICEAXE) && g.props[IT_ICEAXE].n) {
        const pack::Frame& a = g.character->axeSlot;
        const M4 am = pm * FrameM(a.o, a.x, a.y, a.z);
        glUniformMatrix4fv(uM, 1, GL_FALSE, am.m);
        glBindVertexArray(g.props[IT_ICEAXE].vao);
        glDrawElements(GL_TRIANGLES, g.props[IT_ICEAXE].n, GL_UNSIGNED_SHORT, nullptr);
    }
    glBindVertexArray(0);
}
static void DrawPackShadow(const M4& vp, const M4& charModel)
{
    if (!g.progPropShadow) return;
    glUseProgram(g.progPropShadow);
    glUniformMatrix4fv(glGetUniformLocation(g.progPropShadow, "uVP"), 1, GL_FALSE, vp.m);
    glUniform1i(glGetUniformLocation(g.progPropShadow, "uFlags"), 0);
    glDisable(GL_CULL_FACE);
    DrawPack(g.progPropShadow, charModel, g.held >= 0 ? g.hotbar[g.held].id : g.heldPreview);
    glEnable(GL_CULL_FACE);
}
static void DrawProps(const View& v, const M4& lightVP, const M4& charModel, bool studio, int heldId)
{
    glUseProgram(g.progProp);
    SetLightUniforms(g.progProp, v, lightVP, studio);
    if (g.fpp) glUniform1f(glGetUniformLocation(g.progProp, "uDither"), 0.f);   // the held item stays solid in first person
    glDisable(GL_CULL_FACE);
    M4 hm;
    if (heldId > 0 && HeldMatrix(charModel, heldId, hm)) DrawProp(heldId, hm);
    DrawPack(g.progProp, charModel, heldId);
    if (v.world)
        for (const WorldItem& d : g.drops) {
            if (len(d.p - v.eye) > 120.f) continue;
            // lying on the ground: the long axis flat, the "palm" side down (the axe on its side)
            // resting on the ground surface (tilted with the slope), never sunk into it
            const float e = 0.25f;
            const V3 N = norm(V3(terrain::groundAt(d.p.x - e, d.p.z) - terrain::groundAt(d.p.x + e, d.p.z), 2.f * e,
                                 terrain::groundAt(d.p.x, d.p.z - e) - terrain::groundAt(d.p.x, d.p.z + e)));
            const V3 tz = norm(cross(V3(1, 0, 0), N)), tx = cross(N, tz);
            M4 m = translate(d.p + N * 0.006f) * FrameM(V3(0, 0, 0), tx, N, tz) * rotY(d.yaw);
            if (d.id == IT_ICEAXE) m = m * FrameM(V3(0, 0.02f, 0), V3(0, 1, 0), V3(1, 0, 0), V3(0, 0, -1));
            else if (d.id != IT_APPLE) m = m * FrameM(V3(0, 0, 0), V3(0, 0, 1), V3(1, 0, 0), V3(0, 1, 0));
            else m = m * FrameM(V3(0, 0, 0), V3(1, 0, 0), V3(0, 0, -1), V3(0, 1, 0));
            DrawProp(d.id, m);
        }
    if (v.world) birds::Draw(g.progProp, v.vp, v.eye);
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

// 0.11.0: river mask texture: 1 in the river channels (the map's rivers plus their meandering run-on to the coast),
// 0 elsewhere. The water and terrain shaders use it so rivers get their own small ripples and lens caustics.
static void EnsureRiverTex()
{
    if (g.riverTex) return;
    const terrain::MapData& d = terrain::map();
    if (d.w == 0) { g.riverTex = 1; return; }
    // 0.12.0: the small world: river segments (incl. the run-on channels to the coast) come from terrain, in world metres
    const float cell = 2.f, margin = 120.f;
    const float x0 = d.x0 * terrain::kMapK - margin, z0 = d.z0 * terrain::kMapK - margin;
    const int W = (int)(((d.w - 1) * d.cell * terrain::kMapK + 2 * margin) / cell), H = (int)(((d.h - 1) * d.cell * terrain::kMapK + 2 * margin) / cell);
    std::vector<float> m((size_t)W * H, 0.f);
    auto stamp = [&](float ax, float az, float bx, float bz, float hw) {
        const float r = hw + 8.f;
        const int i0 = std::max(0, (int)((std::min(ax, bx) - r - x0) / cell)), i1 = std::min(W - 1, (int)((std::max(ax, bx) + r - x0) / cell) + 1);
        const int j0 = std::max(0, (int)((std::min(az, bz) - r - z0) / cell)), j1 = std::min(H - 1, (int)((std::max(az, bz) + r - z0) / cell) + 1);
        const float dx = bx - ax, dz = bz - az, l2 = std::max(dx * dx + dz * dz, 1e-4f);
        for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
            const float px = x0 + i * cell, pz = z0 + j * cell;
            const float t = clampf(((px - ax) * dx + (pz - az) * dz) / l2, 0.f, 1.f);
            const float ex = px - (ax + dx * t), ez = pz - (az + dz * t);
            const float v = 1.f - smooth01((std::sqrt(ex * ex + ez * ez) - hw - 2.f) / 5.f);   // banks included
            float& o = m[(size_t)j * W + i]; o = std::max(o, v);
        }
    };
    for (const auto& r : terrain::map().rsegs) stamp(r.ax, r.az, r.bx, r.bz, r.hw);
    // 0.12.3: inland lakes and ponds (green channel). Water that cannot reach the open sea: flood-fill the water cells
    // (ground below sea level) from the edges of the mask; what is left unreached lies inside the mainland. These
    // get no sea swell, no surf and no swash on their shores - only a calm, mirror-like surface with small ripples.
    std::vector<uint8_t> wet((size_t)W * H, 0), sea((size_t)W * H, 0);
    for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i)
        wet[(size_t)j * W + i] = terrain::groundAt(x0 + i * cell, z0 + j * cell) < -0.02f;
    {
        std::vector<int> st; st.reserve((size_t)W * 4);
        auto push = [&](int i, int j) { const size_t k = (size_t)j * W + i; if (wet[k] && !sea[k]) { sea[k] = 1; st.push_back((int)k); } };
        for (int i = 0; i < W; ++i) { push(i, 0); push(i, H - 1); }
        for (int j = 0; j < H; ++j) { push(0, j); push(W - 1, j); }
        while (!st.empty()) {
            const int k = st.back(); st.pop_back();
            const int i = k % W, j = k / W;
            if (i > 0) push(i - 1, j); if (i < W - 1) push(i + 1, j);
            if (j > 0) push(i, j - 1); if (j < H - 1) push(i, j + 1);
        }
    }
    std::vector<float> lk((size_t)W * H, 0.f);
    int lakeCells = 0;
    for (size_t k = 0; k < lk.size(); ++k) if (wet[k] && !sea[k]) { lk[k] = 1.f; ++lakeCells; }
    g_lake.assign(lk.size(), 0); for (size_t k = 0; k < lk.size(); ++k) g_lake[k] = lk[k] > 0.5f;
    g_lakeW = W; g_lakeH = H; g_lakeX0 = x0; g_lakeZ0 = z0; g_lakeCell = cell;
    // 0.12.4: the lake's shores too: every low bank (ground under 1.2 m, where the sea's wave run-up and foam would
    // show) that is nearer to the lake than to the open sea, up to ~30 m out, belongs to the lake: no swash there.
    // Grown from the lake and the sea at the same time (breadth first), so it never takes a sea beach.
    {
        std::vector<uint8_t> lab((size_t)W * H, 0);   // 1 sea, 2 lake
        std::vector<uint8_t> dist((size_t)W * H, 255);
        std::vector<int> cur, nxt;
        for (size_t k = 0; k < lab.size(); ++k) if (wet[k]) { lab[k] = sea[k] ? 1 : 2; dist[k] = 0; cur.push_back((int)k); }
        const int maxD = (int)(30.f / cell);
        for (int dd = 1; dd <= maxD && !cur.empty(); ++dd) {
            nxt.clear();
            for (int k : cur) {
                const int i = k % W, j = k / W;
                const int nb[4][2] = { { i - 1, j }, { i + 1, j }, { i, j - 1 }, { i, j + 1 } };
                for (const auto& q : nb) {
                    if (q[0] < 0 || q[1] < 0 || q[0] >= W || q[1] >= H) continue;
                    const size_t kk = (size_t)q[1] * W + q[0];
                    if (lab[kk]) continue;
                    if (terrain::groundAt(x0 + q[0] * cell, z0 + q[1] * cell) > 1.2f) continue;   // up the bank: done
                    lab[kk] = lab[k]; dist[kk] = (uint8_t)dd; nxt.push_back((int)kk);
                }
            }
            cur.swap(nxt);
        }
        for (size_t k = 0; k < lk.size(); ++k) if (lab[k] == 2) lk[k] = 1.f;
    }
    // soft edge: grow 2 cells and blur, never spilling into the open sea
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> t = lk;
        for (int j = 1; j < H - 1; ++j) for (int i = 1; i < W - 1; ++i) {
            const size_t k = (size_t)j * W + i;
            if (sea[k]) continue;
            const float mx = std::max(std::max(lk[k - 1], lk[k + 1]), std::max(lk[k - W], lk[k + W]));
            t[k] = std::max(lk[k], mx * (pass < 2 ? 1.f : 0.6f));
        }
        lk.swap(t);
    }
    std::vector<uint8_t> px8(m.size() * 2);
    for (size_t k = 0; k < m.size(); ++k) {
        px8[k * 2] = (uint8_t)(clampf(m[k], 0.f, 1.f) * 255.f + 0.5f);
        px8[k * 2 + 1] = (uint8_t)(clampf(lk[k], 0.f, 1.f) * 255.f + 0.5f);
    }
    glGenTextures(1, &g.riverTex);
    glBindTexture(GL_TEXTURE_2D, g.riverTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, W, H, 0, GL_RG, GL_UNSIGNED_BYTE, px8.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g.riverXf[0] = x0; g.riverXf[1] = z0; g.riverXf[2] = 1.f / (W * cell); g.riverXf[3] = 1.f / (H * cell);
    ZLOG("river mask %dx%d, inland lake cells %d", W, H, lakeCells);
}
static void BindRiverTex(GLuint p)
{
    glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D, g.riverTex > 1 ? g.riverTex : 0);
    glUniform1i(glGetUniformLocation(p, "uRiverTex"), 12);
    glUniform4f(glGetUniformLocation(p, "uRiverXf"), g.riverXf[0], g.riverXf[1], g.riverXf[2], g.riverXf[3]);
    glActiveTexture(GL_TEXTURE0);
}

static void RenderScene(const View& v, const M4& charModel, V3 shadowCenter, bool studio, bool hideHead = false)
{
    EnsureRiverTex();
    EnsureSceneTargets();
    // ---- shadow map around the character
    M4 lightVP;
    if (g.shadowSize && g.character && g.character->ok) {
        const V3 sun = studio ? norm(V3(0.6f, 0.55f, 0.75f)) : g.env.light;
        // the box covers the whole shadow: longer when the sun (or moon) is low, shifted toward where the shadow falls
        float ext = 2.2f;
        if (!studio) {
            const float tanEl = sun.y / std::max(0.05f, std::sqrt(sun.x * sun.x + sun.z * sun.z));
            const float shadowLen = std::min(9.f, 1.9f / std::max(0.2f, tanEl));
            ext = clampf(1.3f + shadowLen * 0.5f, 2.4f, 8.5f);
            const V3 hz = norm(V3(-sun.x, 0, -sun.z));
            shadowCenter = shadowCenter + hz * (shadowLen * 0.45f);
        }
        M4 lv = lookAt(shadowCenter + sun * 40.f, shadowCenter, std::fabs(sun.y) > 0.99f ? V3(0, 0, 1) : V3(0, 1, 0));
        // texel snapping against shimmering
        const float texel = 2.f * ext / g.shadowSize;
        V3 c = xform(lv, shadowCenter);
        lv = translate(V3(-(c.x - std::floor(c.x / texel) * texel), -(c.y - std::floor(c.y / texel) * texel), 0)) * lv;
        lightVP = ortho(-ext, ext, -ext, ext, 1.f, 100.f) * lv;
        glBindFramebuffer(GL_FRAMEBUFFER, g.shadowFbo);
        glViewport(0, 0, g.shadowSize, g.shadowSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.5f, 3.f);
        glUseProgram(g.progShadow);
        glUniformMatrix4fv(glGetUniformLocation(g.progShadow, "uVP"), 1, GL_FALSE, lightVP.m);
        glUniformMatrix4fv(glGetUniformLocation(g.progShadow, "uLightVP"), 1, GL_FALSE, lightVP.m);
        DrawCharacter(g.progShadow, charModel, true);
        DrawPackShadow(lightVP, charModel);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    // ---- far terrain shadow map (0.11.0, HORIZON SHADOWS): the terrain itself in a wide square (up to ~5 km) so hills and
    // mountains cast long shadows over the valleys toward the horizon at sunrise / sunset. Redrawn only every ~10 frames,
    // or when the sun has moved / the player walked far (the terrain does not move), so it costs little.
    {
        const bool want = v.world && !studio && g.set.farShadows && g.set.shadows > 0 && !PerfMode() && g.env.shadowW > 0.01f && g.progTerrainSh;
        const int fs = want ? (g.set.shadows >= 3 ? 2048 : 1024) : 0;
        if (fs != g.fshSize) {
            if (g.fshFbo) { glDeleteFramebuffers(1, &g.fshFbo); glDeleteTextures(1, &g.fshTex); g.fshFbo = g.fshTex = 0; }
            g.fshSize = fs; g.fshOk = false; g.fshAge = 999;
            if (fs) {
                glGenTextures(1, &g.fshTex);
                glBindTexture(GL_TEXTURE_2D, g.fshTex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, fs, fs, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
                glGenFramebuffers(1, &g.fshFbo);
                glBindFramebuffer(GL_FRAMEBUFFER, g.fshFbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g.fshTex, 0);
                GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { ZERR("far shadow fbo incomplete"); g.fshSize = 0; }
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }
        }
        if (!want || !g.fshSize) g.fshOk = false;
        else {
            const V3 L = g.env.light;
            const float ext = clampf(ViewDistance() * 0.8f, 380.f, 2600.f);
            ++g.fshAge;
            const bool redo = !g.fshOk || g.fshAge >= 10 || dot(L, g.fshSun) < 0.99995f || len(V3(g.pos.x - g.fshCtr.x, 0, g.pos.z - g.fshCtr.z)) > ext * 0.15f;
            if (redo) {
                g.fshAge = 0; g.fshSun = L;
                V3 ctr = g.pos; ctr.y = 0.f;
                g.fshCtr = ctr;
                const float back = ext + 600.f;
                M4 lv = lookAt(ctr + L * back, ctr, std::fabs(L.y) > 0.99f ? V3(0, 0, 1) : V3(0, 1, 0));
                const float texel = 2.f * ext / g.fshSize;
                const V3 c = xform(lv, ctr);
                lv = translate(V3(-(c.x - std::floor(c.x / texel) * texel), -(c.y - std::floor(c.y / texel) * texel), 0)) * lv;
                g.fshVP = ortho(-ext, ext, -ext, ext, 1.f, back + ext + 600.f) * lv;
                glBindFramebuffer(GL_FRAMEBUFFER, g.fshFbo);
                glViewport(0, 0, g.fshSize, g.fshSize);
                glClear(GL_DEPTH_BUFFER_BIT);
                glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
                glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
                glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.5f, 6.f);
                glUseProgram(g.progTerrainSh);
                glUniformMatrix4fv(glGetUniformLocation(g.progTerrainSh, "uVP"), 1, GL_FALSE, g.fshVP.m);
                glUniformMatrix4fv(glGetUniformLocation(g.progTerrainSh, "uLightVP"), 1, GL_FALSE, g.fshVP.m);
                glBindVertexArray(g.terrainVao);
                for (const auto& kv : g.chunks) {
                    const auto& ch = kv.second;
                    if (!SphereVisible(g.fshVP, ch.center, ch.radius)) continue;
                    glBindBuffer(GL_ARRAY_BUFFER, ch.vbo);
                    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void*)0);
                    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (void*)12);
                    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.terrainIbo5[ch.level]);
                    glDrawElements(GL_TRIANGLES, g.terrainIdx5[ch.level], GL_UNSIGNED_INT, nullptr);
                }
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glDisable(GL_POLYGON_OFFSET_FILL);
                glEnable(GL_CULL_FACE);
                g.fshOk = true;
            }
        }
    }

    // ---- world shadow map: the trees, rocks, flowers, corals and the character around the player (~80 m square,
    // shifted toward where the camera looks). Texel snapped so the shadow edges don't crawl as you walk.
    g.wshOk = false;
    if (g.wshSize && v.world && !studio && g.env.shadowW > 0.01f && !PerfMode()) {
        const V3 L = g.env.light;
        const float ext = g.set.shadows >= 3 ? 34.f : 40.f;
        const V3 fwd = norm(V3(v.eye.x - g.pos.x, 0, v.eye.z - g.pos.z) * -1.f + V3(0, 0, 1e-4f));
        V3 ctr = g.pos + fwd * (ext * 0.45f);
        ctr.y = terrain::groundAt(ctr.x, ctr.z);
        M4 lv = lookAt(ctr + L * 120.f, ctr, std::fabs(L.y) > 0.99f ? V3(0, 0, 1) : V3(0, 1, 0));
        const float texel = 2.f * ext / g.wshSize;
        const V3 c = xform(lv, ctr);
        lv = translate(V3(-(c.x - std::floor(c.x / texel) * texel), -(c.y - std::floor(c.y / texel) * texel), 0)) * lv;
        g.wshVP = ortho(-ext, ext, -ext, ext, 1.f, 260.f) * lv;
        glBindFramebuffer(GL_FRAMEBUFFER, g.wshFbo);
        glViewport(0, 0, g.wshSize, g.wshSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.0f, 4.f);
        const float tm = (float)std::fmod(g.skyTime, 10000.0);
        glUseProgram(g.progScatterSh);
        SetWindUniforms(g.progScatterSh);
        glUniformMatrix4fv(glGetUniformLocation(g.progScatterSh, "uVP"), 1, GL_FALSE, g.wshVP.m);
        glUniformMatrix4fv(glGetUniformLocation(g.progScatterSh, "uLightVP"), 1, GL_FALSE, g.wshVP.m);
        scatter::shProg = g.progScatterSh;
        scatter::Draw(v.eye, g.wshVP, tm);
        scatter::shProg = 0;
        glUseProgram(g.progTreeSh);
        SetWindUniforms(g.progTreeSh);
        glUniformMatrix4fv(glGetUniformLocation(g.progTreeSh, "uVP"), 1, GL_FALSE, g.wshVP.m);
        glUniformMatrix4fv(glGetUniformLocation(g.progTreeSh, "uLightVP"), 1, GL_FALSE, g.wshVP.m);
        scatter::shTreeProg = g.progTreeSh;
        scatter::DrawTrees(v.eye, g.wshVP, tm, 0.55f + 0.3f * g.wx.cov + 0.9f * g.wx.rain);
        scatter::DrawRocks(v.eye, g.wshVP);
        scatter::DrawFlowers(v.eye, g.wshVP);
        scatter::shTreeProg = 0;
        // grass (0.11.0): the blades near you cast shadows too (all sizes, short lawn to tall meadow grass), so the
        // ground under a tuft and the lower blades darken; the blades are widened for the coarser shadow texels
        if (!g.grassTiles.empty() && g.progGrassSh && g.set.shadows >= 2 && g.set.grassQ > 0) {
            const grass::Quality q = grass::QualityFor(g.set.grassQ);
            const float R = grass::DistanceFor(g.set.grassDist);
            const float maxD = std::min(R, g.set.shadows >= 3 ? 26.f : 18.f);
            glUseProgram(g.progGrassSh);
            glUniformMatrix4fv(glGetUniformLocation(g.progGrassSh, "uVP"), 1, GL_FALSE, g.wshVP.m);
            glUniformMatrix4fv(glGetUniformLocation(g.progGrassSh, "uLightVP"), 1, GL_FALSE, g.wshVP.m);
            glUniform3f(glGetUniformLocation(g.progGrassSh, "uPlayer"), g.pos.x, g.pos.y, g.pos.z);
            glUniform3f(glGetUniformLocation(g.progGrassSh, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
            glUniform1f(glGetUniformLocation(g.progGrassSh, "uTime"), (float)std::fmod(g.skyTime, 10000.0));
            glUniform1f(glGetUniformLocation(g.progGrassSh, "uFar"), R);
            SetWindUniforms(g.progGrassSh);
            const GLint uW = glGetUniformLocation(g.progGrassSh, "uWidthMul");
            glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D, g.grassTex); glActiveTexture(GL_TEXTURE0);
            glUniform1i(glGetUniformLocation(g.progGrassSh, "uGrassTex"), 9);
            glBindVertexArray(g.grassVao);
            for (const auto& kv : g.grassTiles) {
                const grass::Tile& t = kv.second;
                const float d = TileDist(t.tx, t.tz, g.pos);
                if (d > maxD || t.count <= 0) continue;
                const int n = std::min(t.count, (int)std::ceil(t.full * grass::Fraction(d, q.nearR)));
                if (n <= 0) continue;
                glUniform1f(uW, std::min(3.f, std::sqrt((float)t.full / n)));
                glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
                glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 24, (void*)0); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 24, (void*)16);
                glDrawElementsInstanced(GL_TRIANGLES, g.grassIdx, GL_UNSIGNED_SHORT, nullptr, n);
            }
            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        if (g.character && g.character->ok) {
            glUseProgram(g.progShadow);
            glUniformMatrix4fv(glGetUniformLocation(g.progShadow, "uVP"), 1, GL_FALSE, g.wshVP.m);
            glUniformMatrix4fv(glGetUniformLocation(g.progShadow, "uLightVP"), 1, GL_FALSE, g.wshVP.m);
            DrawCharacter(g.progShadow, charModel, true);
            DrawPackShadow(g.wshVP, charModel);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_CULL_FACE);
        g.wshOk = true;
    }

    // ---- volumetric clouds (reduced resolution, composited by the sky shader)
    const bool cloudsOn = v.world && g.set.clouds > 0;
    // The cloud image is drawn for one camera view. Re-using it for a later frame is only correct while the camera
    // stands still: as soon as the view turns or moves, the old image would be laid over the new view and the clouds
    // would drag along with the camera. So it is skipped (every 2nd / 3rd frame) only for an unchanged view.
    const int cloudEvery = !g.set.dynPerf ? 1 : g.perf.level >= 2 ? 3 : (g.perf.level >= 1 || TargetFps() > 90.f) ? 2 : 1;
    static M4 cloudVP; static int cloudSceneW = 0;
    float vpDiff = 0.f;
    for (int i = 0; i < 16; ++i) vpDiff = std::max(vpDiff, std::fabs(cloudVP.m[i] - v.vp.m[i]));
    const bool sameView = vpDiff < 1e-5f && cloudSceneW == g.sceneW;
    const bool cloudFresh = !g.cloudFbo || !g.cloudW || !sameView || (g.perf.frame % cloudEvery) == 0;
    if (cloudsOn && cloudFresh) { cloudVP = v.vp; cloudSceneW = g.sceneW; }
    if (cloudsOn && cloudFresh) {
        EnsureCloudTarget();
        glBindFramebuffer(GL_FRAMEBUFFER, g.cloudFbo);
        glViewport(0, 0, g.cloudW, g.cloudH);
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
        glUseProgram(g.progCloud);
        M4 inv = InverseGeneral(v.vp);
        glUniformMatrix4fv(glGetUniformLocation(g.progCloud, "uInvVP"), 1, GL_FALSE, inv.m);
        SetCloudUniforms(g.progCloud, v.eye);
        const int pl = g.set.dynPerf ? g.perf.level : 0;
        glUniform1i(glGetUniformLocation(g.progCloud, "uSteps"), (g.set.clouds >= 3 ? 96 : g.set.clouds >= 2 ? 32 : 16) >> (pl >= 2 ? 1 : 0));
        glUniform1i(glGetUniformLocation(g.progCloud, "uLightSteps"), g.set.clouds >= 3 && pl < 1 ? 6 : g.set.clouds >= 2 && pl < 1 ? 4 : pl >= 3 ? 2 : 3);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_3D, g.noiseTex);
        glUniform1i(glGetUniformLocation(g.progCloud, "uNoise"), 5);
        glBindVertexArray(g.emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        // temporal resolve into the other history buffer
        const int dst = g.cloudHistIdx ^ 1;
        glBindFramebuffer(GL_FRAMEBUFFER, g.cloudHistFbo[dst]);
        glUseProgram(g.progCloudTAA);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g.cloudTex);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g.cloudHistTex[g.cloudHistIdx]);
        glUniform1i(glGetUniformLocation(g.progCloudTAA, "uCur"), 1);
        glUniform1i(glGetUniformLocation(g.progCloudTAA, "uHist"), 2);
        glUniformMatrix4fv(glGetUniformLocation(g.progCloudTAA, "uInvVP"), 1, GL_FALSE, inv.m);
        // previous view-projection without the translation part (clouds reproject by direction)
        glUniformMatrix4fv(glGetUniformLocation(g.progCloudTAA, "uPrevVP"), 1, GL_FALSE, g.cloudPrevVP.m);
        glUniform2f(glGetUniformLocation(g.progCloudTAA, "uTexel"), 1.f / g.cloudW, 1.f / g.cloudH);
        glUniform1f(glGetUniformLocation(g.progCloudTAA, "uBlend"), g.cloudHistOk ? 0.88f : 0.f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        g.cloudHistIdx = dst; g.cloudHistOk = true; g.cloudPrevVP = v.vp;
    }

    // ---- cloud shadows (every 4th frame: they drift slowly; always when the camera has moved far)
    if (cloudsOn) {
        const bool far = std::fabs(v.eye.x - g.cloudShX) > 1500.f || std::fabs(v.eye.z - g.cloudShZ) > 1500.f;
        if (!g.cloudShOk || far || (g.perf.frame & 3) == 0) DrawCloudShadow(v.eye);
    }

    // ---- main pass
    if (g.sceneDepthB) {   // 0.11.0: last frame's depth stays readable for the screen-space reflections
        std::swap(g.sceneDepth, g.sceneDepthB);
        glBindFramebuffer(GL_FRAMEBUFFER, g.sceneFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g.sceneDepth, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g.sceneSamples ? g.msFbo : g.sceneFbo);
    glViewport(0, 0, g.sceneW, g.sceneH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);

    if (v.world) {
        glUseProgram(g.progTerrain);
        SetLightUniforms(g.progTerrain, v, lightVP, false);
        {
            static const char* un[4] = { "uTexGrass", "uTexMeadow", "uTexDirt", "uTexRock" };
            for (int i = 0; i < 4; ++i) {
                glActiveTexture(GL_TEXTURE7 + i); glBindTexture(GL_TEXTURE_2D, g.terrTex[i]);
                glUniform1i(glGetUniformLocation(g.progTerrain, un[i]), 7 + i);
            }
            glActiveTexture(GL_TEXTURE0);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uWet"), g.wx.wet);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uPuddle"), g.wx.puddle);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uRain"), g.wx.rain);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uSwash"), gaud::Swash());
            glUniform1f(glGetUniformLocation(g.progTerrain, "uSwashV"), gaud::SwashVel());
            BindRiverTex(g.progTerrain);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uLite"), PerfMode() ? 1.f : 0.f);
            glUniform1f(glGetUniformLocation(g.progTerrain, "uTime"), (float)std::fmod(g.skyTime, 1000.0));
        }
        glBindVertexArray(g.terrainVao);
        const float vd = ViewDistance() + terrain::kChunkSize * 0.5f;
        for (const auto& kv : g.chunks) {
            const auto& c = kv.second;
            const float d = len(V3(c.center.x - v.eye.x, 0, c.center.z - v.eye.z)) - c.radius;
            if (d > vd || !SphereVisible(v.vp, c.center, c.radius)) continue;
            glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void*)0);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (void*)12);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.terrainIbo5[c.level]);
            glDrawElements(GL_TRIANGLES, g.terrainIdx5[c.level], GL_UNSIGNED_INT, nullptr);
        }
        glBindVertexArray(0);
        if (!g.grassTiles.empty()) {
            const grass::Quality q = grass::QualityFor(g.set.grassQ);
            const float R = grass::DistanceFor(g.set.grassDist);
            glDisable(GL_CULL_FACE);
            glUseProgram(g.progGrass);
            SetLightUniforms(g.progGrass, v, lightVP, false);
            glUniform3f(glGetUniformLocation(g.progGrass, "uPlayer"), g.pos.x, g.pos.y, g.pos.z);
            glUniform1f(glGetUniformLocation(g.progGrass, "uTime"), (float)std::fmod(g.skyTime, 10000.0));
            glUniform1f(glGetUniformLocation(g.progGrass, "uFar"), R);
            const GLint uW = glGetUniformLocation(g.progGrass, "uWidthMul");
            glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D, g.grassTex); glActiveTexture(GL_TEXTURE0);
            glUniform1i(glGetUniformLocation(g.progGrass, "uGrassTex"), 9);
            glBindVertexArray(g.grassVao);
            for (const auto& kv : g.grassTiles) {
                const grass::Tile& t = kv.second;
                const float d = TileDist(t.tx, t.tz, g.pos);
                if (d > R || t.count <= 0 || !SphereVisible(v.vp, t.center, t.radius)) continue;
                const int n = std::min(t.count, (int)std::ceil(t.full * grass::Fraction(d, q.nearR)));
                if (n <= 0) continue;
                glUniform1f(uW, std::min(3.f, std::sqrt((float)t.full / n)));
                glBindBuffer(GL_ARRAY_BUFFER, t.vbo);
                glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 24, (void*)0); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 24, (void*)16);
                glDrawElementsInstanced(GL_TRIANGLES, g.grassIdx, GL_UNSIGNED_SHORT, nullptr, n);
            }
            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glEnable(GL_CULL_FACE);
        }
        // forest, flowers, rocks and corals
        glDisable(GL_CULL_FACE);
        glUseProgram(g.progScatter);
        SetLightUniforms(g.progScatter, v, lightVP, false);
        scatter::Draw(v.eye, v.vp, (float)std::fmod(g.skyTime, 10000.0));
        glUseProgram(g.progTree);
        SetLightUniforms(g.progTree, v, lightVP, false);
        scatter::DrawTrees(v.eye, v.vp, (float)std::fmod(g.skyTime, 10000.0), 0.55f + 0.3f * g.wx.cov + 0.9f * g.wx.rain);
        scatter::DrawRocks(v.eye, v.vp);
        scatter::DrawFlowers(v.eye, v.vp);
        glEnable(GL_CULL_FACE);
    }

    glUseProgram(g.progSkin);
    glUniform1f(glGetUniformLocation(g.progSkin, "uMark"), studio ? 0.f : 0.2f);
    SetLightUniforms(g.progSkin, v, lightVP, studio);
    if (g.fpp) glUniform1f(glGetUniformLocation(g.progSkin, "uDither"), 0.f);   // your own body in first person stays solid
    DrawCharacter(g.progSkin, charModel, false, hideHead);
    glUseProgram(g.progSkin); glUniform1f(glGetUniformLocation(g.progSkin, "uMark"), 0.f);
    DrawProps(v, lightVP, charModel, studio, g.held >= 0 ? g.hotbar[g.held].id : g.heldPreview);

    const bool underCam = v.world && v.eye.y < terrain::kSeaLevel;
    if (v.world) {   // sky last, only where nothing was drawn (depth 0.9999 with LEQUAL); 0.12.1: also when diving (seen through the surface)
        glDisable(GL_CULL_FACE);
        glUseProgram(g.progSky);
        M4 inv = InverseGeneral(v.vp);
        glUniformMatrix4fv(glGetUniformLocation(g.progSky, "uInvVP"), 1, GL_FALSE, inv.m);
        const App::Env& e = g.env;
        glUniform3f(glGetUniformLocation(g.progSky, "uSunDir"), e.sun.x, e.sun.y, e.sun.z);
        glUniform3f(glGetUniformLocation(g.progSky, "uMoonDir"), e.moon.x, e.moon.y, e.moon.z);
        glUniform3f(glGetUniformLocation(g.progSky, "uFogCol"), e.fog.x, e.fog.y, e.fog.z);
        glUniform3f(glGetUniformLocation(g.progSky, "uZenith"), e.zenith.x, e.zenith.y, e.zenith.z);
        glUniform3f(glGetUniformLocation(g.progSky, "uSunCol"), e.lightCol.x, e.lightCol.y, e.lightCol.z);
        glUniform1f(glGetUniformLocation(g.progSky, "uNight"), e.night);
        glUniform1f(glGetUniformLocation(g.progSky, "uDay"), e.day);
        glUniform1i(glGetUniformLocation(g.progSky, "uTonemap"), g.set.tonemap);
        glUniform1f(glGetUniformLocation(g.progSky, "uTime"), (float)std::fmod(g.skyTime, 100000.0));
        glUniform1f(glGetUniformLocation(g.progSky, "uClouds"), cloudsOn ? 1.f : 0.f);
        glUniform1f(glGetUniformLocation(g.progSky, "uDark"), CloudDark());
        glUniform1f(glGetUniformLocation(g.progSky, "uStarRot"), g.tod / 24.f * 2.f * PI);
        glUniform1f(glGetUniformLocation(g.progSky, "uMoonOn"), g.moonTex ? 1.f : 0.f);
        glUniform1f(glGetUniformLocation(g.progSky, "uMoonR"), rad(1.5f));
        glUniform1f(glGetUniformLocation(g.progSky, "uMist"), MistDensity());
        glUniform1f(glGetUniformLocation(g.progSky, "uMistGlow"), 1.f);
        glUniform3f(glGetUniformLocation(g.progSky, "uLightCol"), e.lightCol.x, e.lightCol.y, e.lightCol.z);
        glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, g.moonTex);
        glUniform1i(glGetUniformLocation(g.progSky, "uMoonTex"), 13);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_3D, g.noiseTex);
        glUniform1i(glGetUniformLocation(g.progSky, "uNoise"), 5);
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, cloudsOn ? (g.cloudHistOk ? g.cloudHistTex[g.cloudHistIdx] : g.cloudTex) : 0);
        glUniform1i(glGetUniformLocation(g.progSky, "uCloudTex"), 6);
        glActiveTexture(GL_TEXTURE0);
        glUniform3f(glGetUniformLocation(g.progSky, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
        glBindVertexArray(g.emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        // rain streaks + steam from drying puddles (blended, depth tested, alpha channel kept for the lens flare)
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        if (g.waterIdx && !underCam) {   // the sea from above (from below: drawn after, see the diving block)
            glDisable(GL_CULL_FACE);
            glUseProgram(g.progWater);
            SetLightUniforms(g.progWater, v, lightVP, false);
            const App::Env& e = g.env;
            glUniform3f(glGetUniformLocation(g.progWater, "uZenith"), e.zenith.x, e.zenith.y, e.zenith.z);
            glUniform1f(glGetUniformLocation(g.progWater, "uTime"), (float)std::fmod(g.skyTime, 1000.0));
            glUniform1f(glGetUniformLocation(g.progWater, "uRain"), g.wx.rain);
            BindRiverTex(g.progWater);
            {   // 0.12.3: clouds in the reflection (this frame's cloud pass, unit 4)
                const bool cl = cloudsOn && (g.cloudHistOk || g.cloudTex);
                glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, cl ? (g.cloudHistOk ? g.cloudHistTex[g.cloudHistIdx] : g.cloudTex) : 0);
                glUniform1i(glGetUniformLocation(g.progWater, "uCloudTex"), 4);
                glUniform1f(glGetUniformLocation(g.progWater, "uClouds"), cl ? 1.f : 0.f);
                glActiveTexture(GL_TEXTURE0);
            }
            glUniform1f(glGetUniformLocation(g.progWater, "uRadius"), v.farZ * 0.97f);
            glBindVertexArray(g.waterVao);
            glDrawElements(GL_TRIANGLES, g.waterIdx, GL_UNSIGNED_INT, nullptr);
            glBindVertexArray(0);
        }
        if (!underCam && g.wx.snowFall > 0.02f && g.progSnow) {   // snowflakes (0.11.0): soft round flakes, sideways in a blizzard
            const float amt = g.wx.snowFall;
            glUseProgram(g.progSnow);
            glUniformMatrix4fv(glGetUniformLocation(g.progSnow, "uVP"), 1, GL_FALSE, v.vp.m);
            glUniform3f(glGetUniformLocation(g.progSnow, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
            glUniform1f(glGetUniformLocation(g.progSnow, "uTime"), (float)std::fmod(g.skyTime, 600.0));
            glUniform1f(glGetUniformLocation(g.progSnow, "uPxPerM"), v.proj(1, 1) * g.sceneH * 0.5f);
            const float ws = 0.5f + 1.2f * g.wx.wind + 6.f * g.wx.blizzard;
            glUniform2f(glGetUniformLocation(g.progSnow, "uWind"), std::cos(g.wx.windDir) * ws, std::sin(g.wx.windDir) * ws);
            const V3 sc = mixc(V3(0.30f, 0.32f, 0.36f), V3(0.97f, 0.98f, 1.0f), g.env.day);
            glUniform3f(glGetUniformLocation(g.progSnow, "uCol"), sc.x, sc.y, sc.z);
            glUniform1f(glGetUniformLocation(g.progSnow, "uAmt"), 0.95f * std::min(1.f, 0.5f + amt));
            glBindVertexArray(g.emptyVao);
            glDrawArrays(GL_POINTS, 0, (int)((3200 + 6000 * g.wx.blizzard) * amt + 400));
            glBindVertexArray(0);
        }
        for (int mode = 0; mode < 1; ++mode) {   // rain streaks
            const float amt = g.wx.rain;
            if (amt <= 0.02f || underCam) continue;
            glUseProgram(g.progRain);
            glUniformMatrix4fv(glGetUniformLocation(g.progRain, "uVP"), 1, GL_FALSE, v.vp.m);
            glUniform3f(glGetUniformLocation(g.progRain, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
            glUniform1f(glGetUniformLocation(g.progRain, "uTime"), (float)std::fmod(g.skyTime, 600.0));
            const float ws = mode == 0 ? 1.3f * (0.6f + 0.5f * g.wx.wind) : 0.6f + 1.4f * g.wx.wind + 5.f * g.wx.blizzard;
            glUniform2f(glGetUniformLocation(g.progRain, "uWind"), std::cos(g.wx.windDir) * ws, std::sin(g.wx.windDir) * ws);
            glUniform1f(glGetUniformLocation(g.progRain, "uSnowMode"), (float)mode);
            const V3 rc = mode == 0 ? mixc(V3(0.10f, 0.11f, 0.13f), V3(0.62f, 0.66f, 0.72f), g.env.day)
                                    : mixc(V3(0.22f, 0.24f, 0.28f), V3(0.92f, 0.94f, 0.97f), g.env.day);
            glUniform3f(glGetUniformLocation(g.progRain, "uCol"), rc.x, rc.y, rc.z);
            glUniform1f(glGetUniformLocation(g.progRain, "uAmt"), (mode == 0 ? 0.45f : 0.8f) * amt);
            glBindVertexArray(g.emptyVao);
            const int n = mode == 0 ? (int)(2600 * amt + 400) : (int)((1800 + 2600 * g.wx.blizzard) * amt + 300);
            glDrawArrays(GL_LINES, 0, 2 * n);
            glBindVertexArray(0);
        }
        if (!underCam && !g.steam.empty()) {
            std::vector<float> buf; buf.reserve(g.steam.size() * 5);
            for (const App::Steam& st : g.steam) { buf.insert(buf.end(), { st.p.x, st.p.y, st.p.z, st.t / st.life, st.size }); if (buf.size() >= 128 * 5) break; }
            glBindBuffer(GL_ARRAY_BUFFER, g.steamVbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, buf.size() * sizeof(float), buf.data());
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glUseProgram(g.progSteam);
            glUniformMatrix4fv(glGetUniformLocation(g.progSteam, "uVP"), 1, GL_FALSE, v.vp.m);
            glUniform3f(glGetUniformLocation(g.progSteam, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
            glUniform1f(glGetUniformLocation(g.progSteam, "uPxPerM"), v.proj(1, 1) * g.sceneH * 0.5f);
            const V3 sc = mixc(V3(0.25f, 0.26f, 0.28f), V3(0.85f, 0.86f, 0.88f), g.env.day);
            glUniform3f(glGetUniformLocation(g.progSteam, "uCol"), sc.x, sc.y, sc.z);
            glBindVertexArray(g.steamVao);
            glDrawArrays(GL_POINTS, 0, (GLsizei)(buf.size() / 5));
            glBindVertexArray(0);
        }
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    }
    if (v.world && underCam) {   // under the sea: below the surface horizon the background is the water colour (0.12.1: after the sky)
        const V3 uc = UnderwaterCol(v.eye.y) * 0.85f;
        auto tm = [](float x) { x = clampf((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.f, 1.f); return std::pow(x, 1.f / 2.2f); };
        glDisable(GL_CULL_FACE);
        glUseProgram(g.progUnderBg);   // full-screen triangle at the far plane: only where nothing was drawn
        glUniform3f(glGetUniformLocation(g.progUnderBg, "uCol"), tm(uc.x), tm(uc.y), tm(uc.z));
        {   // 0.12.3: camera-relative (rotation only) so the ray stays exact at 16-bit precision too
            M4 rot = v.view; rot.m[12] = rot.m[13] = rot.m[14] = 0.f;
            const M4 inv = InverseGeneral(v.proj * rot);
            glUniformMatrix4fv(glGetUniformLocation(g.progUnderBg, "uInvRot"), 1, GL_FALSE, inv.m);
        }
        glBindVertexArray(g.emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
    }
    if (v.world && underCam && g.waterIdx) {   // 0.12.1: diving: the sea surface seen from below (Snell's window with the sun)
        glDisable(GL_CULL_FACE); glDepthMask(GL_TRUE);   // writes depth: later passes (fog, rays) see the surface, not open sky
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);   // see-through inside Snell's window
        glUseProgram(g.progWater);
        SetLightUniforms(g.progWater, v, lightVP, false);
        const App::Env& e = g.env;
        glUniform3f(glGetUniformLocation(g.progWater, "uZenith"), e.zenith.x, e.zenith.y, e.zenith.z);
        glUniform3f(glGetUniformLocation(g.progWater, "uSunDir"), e.sun.x, e.sun.y, e.sun.z);   // the sun itself (not the moon light)
        glUniform1f(glGetUniformLocation(g.progWater, "uTime"), (float)std::fmod(g.skyTime, 1000.0));
        glUniform1f(glGetUniformLocation(g.progWater, "uRain"), g.wx.rain);
        BindRiverTex(g.progWater);
        glUniform1f(glGetUniformLocation(g.progWater, "uRadius"), v.farZ * 0.97f);
        glBindVertexArray(g.waterVao);
        glDrawElements(GL_TRIANGLES, g.waterIdx, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    }

    if (g.sceneSamples) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.msFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.sceneFbo);
        glBlitFramebuffer(0, 0, g.sceneW, g.sceneH, 0, 0, g.sceneW, g.sceneH, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    // 0.11.0: keep this frame's picture (half resolution) + view for next frame's screen-space reflections
    g.ssrOk = false;
    if (g.ssrFbo && v.world && !studio && g.set.ssr > 0 && !PerfMode() && !FxCut(2)) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.sceneFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.ssrFbo);
        glBlitFramebuffer(0, 0, g.sceneW, g.sceneH, 0, 0, g.ssrW, g.ssrH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        g.ssrVP = v.vp; g.ssrNear = g.fpp ? 0.05f : 0.08f; g.ssrFar = v.farZ; g.ssrOk = true;
    }

    // ---- post to the screen (0.11.0: with FSR, post at the render resolution first, then the FSR upscale to the screen)
    const bool fsrOn = g.set.upscale == 1 && g.progFsr && g.sceneW < g.W * 0.97f && g.sceneH < g.H * 0.97f;
    const bool keepPost = fsrOn || (g.set.frameGen && g.progFrameGen && v.world && !studio);   // frame gen re-uses it
    if (keepPost && (g.postW != g.sceneW || g.postH != g.sceneH || !g.postFbo)) {
        if (g.postFbo) { glDeleteFramebuffers(1, &g.postFbo); glDeleteTextures(1, &g.postTex); }
        g.postW = g.sceneW; g.postH = g.sceneH;
        glGenTextures(1, &g.postTex);
        glBindTexture(GL_TEXTURE_2D, g.postTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g.postW, g.postH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &g.postFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g.postFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.postTex, 0);
    }
    // 0.12.8 FX build: with a shader FX preset the post pass draws into the FX input, then the .fx chain runs
    const bool fxOn = v.world && !studio && !PerfMode() && g.set.fxMix > 0.01f && !(g.set.dynPerf && g.perf.level >= 2) && zfx::Active(g.set.fxPreset);
    if (fxOn) { glBindFramebuffer(GL_FRAMEBUFFER, zfx::InputFbo(g.sceneW, g.sceneH)); glViewport(0, 0, g.sceneW, g.sceneH); }
    else {
        glBindFramebuffer(GL_FRAMEBUFFER, keepPost ? g.postFbo : 0);
        if (keepPost) glViewport(0, 0, g.postW, g.postH); else glViewport(0, 0, g.W, g.H);
    }
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(g.progPost);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.sceneTex);
    {
        // pause: the frozen game behind a dark blur (mip chain of the scene, sampled wide in the post shader)
        const bool paused = v.world && (g.screen == Screen::Pause || (g.screen == Screen::Settings && g.settingsReturn == Screen::Pause));
        g.blur = paused ? std::min(1.f, g.blur + 0.12f) : 0.f;
        if (g.blur > 0.f) { glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); }
        else glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glUniform1f(glGetUniformLocation(g.progPost, "uBlur"), smooth01(g.blur));
    }
    glUniform1i(glGetUniformLocation(g.progPost, "uScene"), 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g.flareTex);
    glUniform1i(glGetUniformLocation(g.progPost, "uFlareTex"), 1);
    glActiveTexture(GL_TEXTURE0);
    glUniform2f(glGetUniformLocation(g.progPost, "uTexel"), 1.f / g.sceneW, 1.f / g.sceneH);
    glUniform1i(glGetUniformLocation(g.progPost, "uFxaa"), PerfMode() ? 0 : g.set.aa == 1 ? 1 : g.set.aa == 4 ? 2 : 0);
    glUniform1f(glGetUniformLocation(g.progPost, "uBright"), g.set.bright);
    glUniform1f(glGetUniformLocation(g.progPost, "uContrast"), g.set.contrast);
    glUniform1f(glGetUniformLocation(g.progPost, "uSat"), g.set.sat);
    glUniform1f(glGetUniformLocation(g.progPost, "uVignette"), studio ? 0.6f : 0.35f);
    {
        // depth of field: focus on the character (third person) or autofocus on the screen centre (first person)
        const bool on = v.world && !studio && g.set.dof > 0 && !PerfMode() && !(g.set.dynPerf && g.perf.level >= 1);   // off when the frame rate drops
        const float px = (g.set.dof == 2 ? 2.4f : 1.4f) * g.sceneH / 1080.f;   // 0.11.0: lighter blur (was 3.6 / 2.2)
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g.sceneDepth);
        glUniform1i(glGetUniformLocation(g.progPost, "uDepth"), 2);
        glActiveTexture(GL_TEXTURE0);
        glUniform1f(glGetUniformLocation(g.progPost, "uDof"), on ? px : 0.f);
        glUniform1f(glGetUniformLocation(g.progPost, "uFocus"), g.fpp ? -1.f : g.camDist + 0.6f);
        glUniform2f(glGetUniformLocation(g.progPost, "uNF"), g.fpp ? 0.05f : 0.08f, v.farZ);
        // filter looks (effects from X-PostProcessing-Library and CorgiFX, see shaders.h)
        struct Look { float bleach, lr, lg, lb, la, temp, tint, split, grain, fog, sharpen, vig; };
        static const Look kLook[4] = {
            { 0.00f, 0, 0, 0, 0.00f,  0.00f, 0.00f, 0.0f, 0.030f, 0.30f, 0.18f, 0.35f },   // natural
            { 0.18f, 1.0f, 0.86f, 0.62f, 0.22f, 0.12f, 0.02f, 0.0f, 0.035f, 0.30f, 0.15f, 0.55f },   // cinematic: warm, filmic
            { 0.50f, 0.60f, 0.80f, 0.62f, 0.35f, -0.10f, 0.10f, 0.45f, 0.070f, 0.65f, 0.10f, 0.85f },   // horror: cold, sickly, harsh
            { 0.00f, 0, 0, 0, 0.00f,  0.05f, 0.00f, 0.0f, 0.020f, 0.12f, 0.30f, 0.25f } }; // open world: crisp, clear
        const bool fx = v.world && !studio && !PerfMode() && v.eye.y >= terrain::kSeaLevel;
        const Look& L = kLook[std::clamp(g.set.look, 0, 3)];
        glUniform1f(glGetUniformLocation(g.progPost, "uBleach"), fx ? L.bleach : 0.f);
        glUniform4f(glGetUniformLocation(g.progPost, "uLens"), L.lr, L.lg, L.lb, fx ? L.la : 0.f);
        glUniform2f(glGetUniformLocation(g.progPost, "uWB"), fx ? L.temp : 0.f, fx ? L.tint : 0.f);
        glUniform1f(glGetUniformLocation(g.progPost, "uSplit"), fx ? L.split : 0.f);
        glUniform1f(glGetUniformLocation(g.progPost, "uGrain"), fx && (g.set.grain || g.set.look == 2) ? L.grain : 0.f);
        glUniform1f(glGetUniformLocation(g.progPost, "uSharpen"), fx && g.set.sharpen ? L.sharpen : 0.f);
        glUniform1f(glGetUniformLocation(g.progPost, "uCanvasFog"), fx ? L.fog * (0.25f + 0.75f * g.env.mood) * (1.f - 0.6f * g.env.day) : 0.f);
        {   // the fog colour as it reaches the screen (scene shaders end with ACES + gamma)
            auto disp = [](float x) { x *= 0.85f * 1.1f; x = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f); return std::pow(clampf(x, 0.f, 1.f), 1.f / 2.2f); };
            glUniform3f(glGetUniformLocation(g.progPost, "uCanvasCol"), disp(g.env.fog.x), disp(g.env.fog.y), disp(g.env.fog.z));
        }
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, g.fogNoiseTex);
        glUniform1i(glGetUniformLocation(g.progPost, "uFogNoise"), 3);
        glActiveTexture(GL_TEXTURE0);
        {   // vignette setting (0.11.0): OFF, SUBTLE (half of the look's strength), MEDIUM
            const float vm = g.set.vignette == 0 ? 0.f : g.set.vignette == 1 ? 0.5f : 1.f;
            glUniform1f(glGetUniformLocation(g.progPost, "uVignette"), studio ? 0.6f : (fx ? L.vig : 0.35f) * vm);
            glUniform1f(glGetUniformLocation(g.progPost, "uAspect"), (float)g.W / std::max(1, g.H));
        }
        PostExtras(v, studio);
        glUniform1f(glGetUniformLocation(g.progPost, "uGrade"), v.world && !studio ? g.env.mood : 0.f);
    }
    {
        // sun rays: project the sun, fade at the screen edges, behind the camera and at night; strongest at dusk / dawn
        float amt = 0, su = 0.5f, sv = 0.5f, flare = 0;
        const V3 sun = g.env.sun;
        const bool moonRays = g.env.mood > 0.5f && g.env.sun.y < -0.02f;   // always dusk: soft rays from the full moon through the mist
        const bool under = v.world && !studio && v.eye.y < terrain::kSeaLevel;
        {
            // under water: refracted sun (Snell, n = 1.33) for the light shafts, which replace the air sun rays
            const float hx = sun.x / 1.33f, hz = sun.z / 1.33f;
            const float ly = std::sqrt(std::max(0.05f, 1.f - hx * hx - hz * hz));
            const M4 inv = InverseGeneral(v.vp);
            const float day = smooth01((sun.y + 0.02f) / 0.2f) * (1.f - 0.7f * smooth01(g.wx.rain));
            const V3 sc = V3(0.55f, 0.85f, 0.80f) * (0.25f + 0.75f * day) * (0.35f + 0.65f * std::exp(v.eye.y * 0.05f));
            glUniform1f(glGetUniformLocation(g.progPost, "uUnder"), under ? 1.f : 0.f);
            glUniformMatrix4fv(glGetUniformLocation(g.progPost, "uInvVP"), 1, GL_FALSE, inv.m);
            glUniform3f(glGetUniformLocation(g.progPost, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
            glUniform3f(glGetUniformLocation(g.progPost, "uLr"), hx, ly, hz);
            glUniform1f(glGetUniformLocation(g.progPost, "uTime"), (float)std::fmod(g.skyTime, 1000.0));
            glUniform3f(glGetUniformLocation(g.progPost, "uShaftCol"), sc.x, sc.y, sc.z);
        }
        const V3 src = moonRays ? g.env.moon : sun;
        if (!under && v.world && !studio && g.set.rays > 0 && !PerfMode() && src.y > -0.06f) {
            const V3 p = v.eye + src * 1000.f;
            const M4& m = v.vp;
            const float cx = m(0, 0) * p.x + m(0, 1) * p.y + m(0, 2) * p.z + m(0, 3);
            const float cy = m(1, 0) * p.x + m(1, 1) * p.y + m(1, 2) * p.z + m(1, 3);
            const float cw = m(3, 0) * p.x + m(3, 1) * p.y + m(3, 2) * p.z + m(3, 3);
            if (cw > 0.f) {
                su = cx / cw * 0.5f + 0.5f; sv = cy / cw * 0.5f + 0.5f;
                const float ex = std::max(std::fabs(su - 0.5f), std::fabs(sv - 0.5f));
                const float edge = 1.f - smooth01((ex - 0.55f) / 0.45f);
                const float up = smooth01((sun.y + 0.06f) / 0.10f);
                const float dusk = std::exp(-(sun.y * sun.y) / (0.22f * 0.22f));
                amt = edge * up * (0.28f + 0.45f * dusk) * (g.set.rays == 1 ? 0.6f : 1.f);   // 0.11.0: softer glow (was 0.45 + 0.75)
                if (moonRays) amt = edge * 0.35f * (g.set.rays == 1 ? 0.6f : 1.f);
                // lens flare only while the sun itself is on screen, fading out in rain / overcast
                const float on = 1.f - smooth01((ex - 0.47f) / 0.08f);
                flare = moonRays ? 0.f : on * up * (1.f - smooth01(g.wx.rain)) * (1.f - 0.8f * Overcast()) * (0.7f + 0.3f * (1.f - dusk)) * 0.6f;   // 0.11.0: dimmer flare
            }
        }
        const float el = clampf(sun.y, 0.f, 1.f);
        const V3 rc = moonRays ? V3(0.62f, 0.70f, 0.72f) : mixc(V3(1.0f, 0.62f, 0.32f), V3(1.0f, 0.93f, 0.80f), smooth01(el / 0.45f));
        glUniform2f(glGetUniformLocation(g.progPost, "uSunUV"), su, sv);
        glUniform1f(glGetUniformLocation(g.progPost, "uRays"), amt);
        glUniform1f(glGetUniformLocation(g.progPost, "uFlare"), flare);
        glUniform1i(glGetUniformLocation(g.progPost, "uRaySteps"), (g.set.rays == 1 ? 12 : 24) / (g.set.dynPerf && g.perf.level >= 1 ? 2 : 1));
        glUniform3f(glGetUniformLocation(g.progPost, "uRayCol"), rc.x, rc.y, rc.z);
    }
    glBindVertexArray(g.emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (fxOn) zfx::Run(keepPost ? g.postFbo : 0, keepPost ? g.postW : g.W, keepPost ? g.postH : g.H, g.set.fxMix, (float)std::fmod(g.skyTime, 1000.0));
    if (fsrOn) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, g.W, g.H);
        glUseProgram(g.progFsr);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.postTex);
        glUniform1i(glGetUniformLocation(g.progFsr, "uSrc"), 0);
        glUniform2f(glGetUniformLocation(g.progFsr, "uSrcSize"), (float)g.postW, (float)g.postH);
        glUniform1f(glGetUniformLocation(g.progFsr, "uSharp"), 0.55f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else if (keepPost) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.postFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, g.postW, g.postH, 0, 0, g.W, g.H, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, g.W, g.H);
    }
    glBindVertexArray(0);
    g.fgOk = keepPost && g.set.frameGen && g.sceneDepth; g.fgVP = v.vp;
}

// 0.11.0 frame generation: show the last rendered image re-projected to this frame's camera (no world render)
static void GeneratedFrame(const View& v)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, g.W, g.H);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(g.progFrameGen);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.postTex);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g.sceneDepth);
    glUniform1i(glGetUniformLocation(g.progFrameGen, "uSrc"), 0);
    glUniform1i(glGetUniformLocation(g.progFrameGen, "uDepth"), 1);
    const M4 inv = InverseGeneral(g.fgVP);
    glUniformMatrix4fv(glGetUniformLocation(g.progFrameGen, "uInvOld"), 1, GL_FALSE, inv.m);
    glUniformMatrix4fv(glGetUniformLocation(g.progFrameGen, "uNewVP"), 1, GL_FALSE, v.vp.m);
    glUniform2f(glGetUniformLocation(g.progFrameGen, "uSrcSize"), (float)g.postW, (float)g.postH);
    glBindVertexArray(g.emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
}

// ============================================================================ gameplay
static float Fov() { return rad(55.f + 30.f * g.set.fov); }

static void SpawnNew(int index)
{
    g.charIndex = index;
    g.wpOn = false; std::remove(DataPath("waypoint.txt").c_str());   // a new world: no old waypoint
    g.pos = V3(0, 0, 0); g.yaw = 0; g.speed = 0; g.swim = false; g.swimLean = 0; g.dive = false; g.breath = 1.f;
    g.camYaw = 0; g.camPitch = rad(10.f);
    g.animState = AnimState(); g.animState.seed = (float)index;
    static const float starts[4] = { 7.5f, 12.f, 17.6f, 22.f };
    g.tod = starts[std::clamp(g.set.startTime, 0, 3)];
    g.fpp = g.set.fppDefault == 1;
    ResetSurvival();
    ResetWeather();
}

static void ShowToast(const std::string& s) { g.toast = s; g.toastT = 2.2f; }

static void UseItem(Slot& s)
{
    if (s.id <= IT_NONE || s.id >= IT_COUNT || s.n <= 0 || g.dead) return;
    if (s.id == IT_ICEAXE) { ShowToast("PUT IT IN THE HOTBAR AND TAP THE SLOT TO HOLD IT"); return; }
    Stats& st = g.stats;
    switch (s.id) {
    case IT_WATER: st.hydration = std::min(1.f, st.hydration + 0.35f); ShowToast("DRANK WATER"); gaud::ev.drink = true; break;
    case IT_APPLE: st.food = std::min(1.f, st.food + 0.15f); st.hydration = std::min(1.f, st.hydration + 0.05f); ShowToast("ATE AN APPLE"); gaud::ev.eat = true; break;
    case IT_BEANS: st.food = std::min(1.f, st.food + 0.35f); ShowToast("ATE CANNED BEANS"); gaud::ev.eat = true; break;
    case IT_BANDAGE: st.blood = std::min(1.f, st.blood + 0.2f); st.health = std::min(1.f, st.health + 0.12f); ShowToast("APPLIED A BANDAGE"); break;
    }
    if (--s.n <= 0) s = Slot();
}

// put an item into the hotbar / backpack (stacks first); returns how many did not fit
static int GiveItem(int id, int n)
{
    for (int pass = 0; pass < 2 && n > 0; ++pass)
        for (int i = 0; i < kHotbar + kBag && n > 0; ++i) {
            Slot& sl = i < kHotbar ? g.hotbar[i] : g.bag[i - kHotbar];
            if (pass == 0 && sl.id == id && sl.n < kItems[id].stack) { const int mv = std::min(n, kItems[id].stack - sl.n); sl.n += mv; n -= mv; }
            if (pass == 1 && !sl.id) { const int mv = std::min(n, kItems[id].stack); sl = { id, mv }; n -= mv; }
        }
    return n;
}
static void DropHeld()
{
    if (g.held < 0 || !g.hotbar[g.held].id) return;
    Slot& sl = g.hotbar[g.held];
    const V3 fwd(std::sin(g.yaw), 0, std::cos(g.yaw)), rt(-fwd.z, 0, fwd.x);
    WorldItem d{ sl.id, sl.n, g.pos + fwd * 0.55f - rt * 0.15f, g.yaw + 0.7f };
    d.p.y = terrain::groundAt(d.p.x, d.p.z);
    g.drops.push_back(d);
    ShowToast(std::string("DROPPED ") + kItems[sl.id].name);
    sl = Slot(); g.held = -1; g.useT = -1;
}
static void TakeNear()
{
    if (g.nearDrop < 0 || g.nearDrop >= (int)g.drops.size()) return;
    WorldItem d = g.drops[g.nearDrop];
    const int left = GiveItem(d.id, d.n);
    if (left == d.n) { ShowToast("INVENTORY FULL"); return; }
    ShowToast(std::string("TOOK ") + kItems[d.id].name);
    if (left > 0) g.drops[g.nearDrop].n = left; else g.drops.erase(g.drops.begin() + g.nearDrop);
    g.nearDrop = -1;
}

// Survival: hydration and food drain over time (faster when running), energy follows effort, body temperature moves
// toward the environment (cold nights and snowy peaks), blood regenerates when fed, health suffers from starvation,
// dehydration, hypothermia and blood loss.
static void UpdateStats(float dt)
{
    Stats& s = g.stats;
    const bool run = g.speed > 2.4f, walk = g.speed > 0.3f;
    const float m = 1.f / 60.f;   // per minute -> per second
    s.hydration -= dt * 0.012f * m * (run ? 3.f : walk ? 1.4f : 1.f);
    s.food -= dt * 0.008f * m * (run ? 2.f : walk ? 1.3f : 1.f);
    if (run) s.energy -= dt * 0.030f * m;
    else if (walk) s.energy -= dt * 0.008f * m;
    else if (s.food > 0.1f && s.hydration > 0.1f) s.energy += dt * 0.025f * m;
    const float envT = lerpf(12.f, 24.f, g.env.day) - 18.f * smooth01((g.pos.y - 170.f) / 80.f);
    float target = 36.8f + (envT - 20.f) * 0.09f + (run ? 0.7f : walk ? 0.2f : 0.f);
    float rate = 90.f;
    const float wade = -terrain::groundAt(g.pos.x, g.pos.z);
    if (g.swim) { target = 31.f; rate = 45.f; }                         // the Chukchi sea is ice cold
    else if (wade > 0.3f) { target -= 2.5f * smooth01(wade / 1.2f); rate = 70.f; }
    s.temp += (target - s.temp) * clampf(dt / rate, 0.f, 1.f);
    if (s.hydration > 0.3f && s.food > 0.3f) s.blood += dt * 0.02f * m;
    float hurt = 0;
    if (s.hydration <= 0.f) hurt += 0.10f;
    if (s.food <= 0.f) hurt += 0.06f;
    if (s.temp < 35.f) hurt += 0.08f * (35.f - s.temp);
    if (s.blood < 0.5f) hurt += 0.15f;
    if (hurt > 0) s.health -= dt * hurt * m;
    else if (s.hydration > 0.5f && s.food > 0.5f && s.blood > 0.8f) s.health += dt * 0.03f * m;
    s.hydration = clampf(s.hydration, 0, 1); s.food = clampf(s.food, 0, 1); s.energy = clampf(s.energy, 0, 1);
    s.blood = clampf(s.blood, 0, 1); s.health = clampf(s.health, 0, 1); s.temp = clampf(s.temp, 30.f, 41.f);
    if (s.health <= 0.f && !g.dead) { g.dead = true; g.speed = 0; }
}

static constexpr float kTick = 1.f / 20.f;
static constexpr float kWorldLoadSec = 24.f + 20 * kTick;    // 24 s + 20 delay ticks
static constexpr float kTipSec = 9.f + 20 * kTick;           // 9 s + 20 delay ticks per tip
static void RequestCharacter(int index, Screen after, bool world = false)
{
    g.pendingLoad = index; g.loadingFrames = 2; g.afterLoad = after;
    g.loading = true; g.loadT = 0;
    g.loadDur = (world && !g.fastLoad) ? kWorldLoadSec : 0.f;
    // a random tip to start with, then walk through all 174 in a shuffled order (step coprime with 174)
    static const int steps[] = { 5, 7, 11, 13, 17, 19, 23, 25, 31, 35, 37, 41 };
    const uint32_t r = (uint32_t)(Now() * 1000.0) * 2654435761u;
    g.tipIdx = (int)(r % kTipN); g.tipStep = steps[(r >> 16) % 12];
}

static float DayMinutes() { static const float m[4] = { 12.f, 24.f, 48.f, 96.f }; return m[std::clamp(g.set.dayLen, 0, 3)]; }

// thin steam from drying mud puddles (and hollows in the ground) during the ~3 game hours after a rain, in daylight
static void UpdateSteam(float dt)
{
    for (size_t i = 0; i < g.steam.size();) {
        App::Steam& st = g.steam[i];
        st.t += dt; st.p = st.p + V3(0.10f, 0.22f, 0.05f) * dt; st.size += dt * 0.25f;
        if (st.t >= st.life) { st = g.steam.back(); g.steam.pop_back(); } else ++i;
    }
    const App::Weather& w = g.wx;
    const float drying = (w.rain < 0.05f && w.sinceRain < 3.f) ? (1.f - w.sinceRain / 3.f) * smooth01(w.puddle * 4.f + 0.3f) : 0.f;
    const float rate = drying * (0.3f + 0.7f * g.env.day) * 14.f;   // wisps per second
    g.steamAcc += rate * dt;
    static uint32_t seed = 12345;
    auto rnd = [&]() { seed = WxHash(seed + 0x9E3779B9U); return (seed & 0xFFFFFF) / 16777216.f; };
    const float th = 1.f - 0.30f * std::max(w.puddle, 0.15f);
    for (int tries = 0; g.steamAcc >= 1.f && tries < 24; ++tries) {
        const float a = rnd() * 2.f * PI, r = 3.f + rnd() * 24.f;
        const float x = g.pos.x + std::cos(a) * r, z = g.pos.z + std::sin(a) * r;
        const V3 n = terrain::normalAt(x, z);
        if (n.y < 0.95f) continue;
        const float h = terrain::groundAt(x, z);
        const float avg = (terrain::groundAt(x + 3, z) + terrain::groundAt(x - 3, z) + terrain::groundAt(x, z + 3) + terrain::groundAt(x, z - 3)) * 0.25f;
        const bool hollow = avg - h > 0.04f;
        if (PuddleNoise(x, z) < th - 0.05f && !hollow) continue;
        if (g.steam.size() >= 120) break;
        g.steam.push_back({ V3(x, h + 0.05f, z), 0.f, 3.5f + rnd() * 3.f, 0.35f + rnd() * 0.3f });
        g.steamAcc -= 1.f;
    }
    g.steamAcc = std::min(g.steamAcc, 2.f);
}

// world matrix of the character: standing (feet at g.pos, facing g.yaw) or tumbling about the hips while falling
constexpr float kHipY = 0.95f;
static Q QNlerp(Q a, Q b, float t)
{
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = { -b.x, -b.y, -b.z, -b.w };
    Q r{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
    const float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    return { r.x / l, r.y / l, r.z / l, r.w / l };
}
static M4 CharModel()
{
    if (!g.fall.on) {
        const float sw = g.swimLean;   // swimming: the body tips forward about the chest as you swim faster
        if (sw > 0.001f) return translate(g.pos + V3(0, 1.25f, 0)) * rotY(g.yaw) * fromQ(qaxis(V3(1, 0, 0), rad(72.f) * sw + (g.dive ? rad(18.f) + g.divePitch : 0.f))) * translate(V3(0, -1.25f, 0));
        return translate(g.pos) * rotY(g.yaw);
    }
    return translate(g.fall.c) * fromQ(g.fall.q) * translate(V3(0, -kHipY, 0));
}
static void StartFall(const char* why)
{
    if (g.fall.on || g.dead) return;
    auto& f = g.fall;
    f.on = true; f.stillT = 0; f.upT = 0;
    const V3 Ng = terrain::normalAt(g.pos.x, g.pos.z);
    const V3 down = len(V3(Ng.x, 0, Ng.z)) > 1e-4f ? norm(V3(Ng.x, 0, Ng.z)) : V3(std::sin(g.yaw), 0, std::cos(g.yaw));
    f.c = g.pos + V3(0, kHipY, 0);
    f.vel = down * 2.2f + V3(std::sin(g.yaw), 0, std::cos(g.yaw)) * (g.speed * 0.3f) + V3(0, 0.6f, 0);
    f.q = qaxis(V3(0, 1, 0), g.yaw);
    f.w = cross(V3(0, 1, 0), down) * 3.0f;      // tip over toward the drop
    f.startY = f.topY = g.pos.y;
    g.speed = 0; g.useT = -1;
    ShowToast(why);
}
// rigid-body tumble with ground contact (heightfield): gravity, sliding with slope-dependent friction, rolling,
// impact damage; settles when the ground is gentle and the body has stopped, then the character gets back up
static void UpdateFall(float dt)
{
    auto& f = g.fall;
    if (!f.on) return;
    const float h = std::min(dt, 1.f / 30.f);
    const V3 up = qrot(f.q, V3(0, 1, 0));
    if (f.upT <= 0) {
        f.vel.y -= 9.81f * h;
        f.c = f.c + f.vel * h;
        const float gy = terrain::groundAt(f.c.x, f.c.z);
        const V3 N = terrain::normalAt(f.c.x, f.c.z);
        if (f.c.y < -0.4f && gy < -1.4f) {   // fell into the sea: the water catches you, swim on
            const float drop = f.startY - (f.c.y - kHipY);
            const float hit = -f.vel.y;
            if (hit > 14.f) g.stats.health -= (hit - 14.f) * 0.03f;     // only a very high fall hurts on the water
            if (drop > 3.f) { char b[64]; std::snprintf(b, sizeof b, "YOU FELL %.0f M INTO THE SEA", drop); ShowToast(b); }
            const V3 fw = qrot(f.q, V3(0, 1, 0));
            g.yaw = std::atan2(f.vel.x + fw.x * 0.01f, f.vel.z + fw.z * 0.01f);
            f.on = false; f.vel = V3(); f.w = V3();
            g.pos = V3(f.c.x, gy, f.c.z); g.swim = true; g.splashT = 1.f; gaud::ev.splash = 2;
            return;
        }
        // hips above the ground: 0.95 m when upright, 0.14 m lying (body thickness)
        const float rest = 0.14f + (kHipY - 0.14f) * std::fabs(dot(up, N)) * 0.9f;
        bool contact = false;
        if (f.c.y < gy + rest) {
            contact = true;
            f.c.y = gy + rest;
            const float vn = dot(f.vel, N);
            if (vn < 0) {
                const float impact = -vn;
                if (impact > 3.5f) gaud::ev.land = std::max(gaud::ev.land, impact);   // thud of the body on the ground
                if (impact > 6.5f) {
                    gaud::ev.hurt = true;
                    g.stats.health -= std::pow(impact - 6.5f, 1.35f) * 0.04f;
                    g.stats.blood -= (impact - 6.5f) * 0.01f;
                    if (g.stats.health <= 0.f) { g.stats.health = 0; g.dead = true; }
                }
                f.vel = f.vel - N * (vn * 1.25f);           // small bounce
            }
            const float slopeA = std::acos(clampf(N.y, 0.f, 1.f));
            const float fr = lerpf(4.0f, 0.5f, smooth01((slopeA - rad(28.f)) / rad(25.f)));   // steep = slides on
            const V3 vt = f.vel - N * dot(f.vel, N);
            f.vel = f.vel - vt * (1.f - std::exp(-fr * h));
            // roll with the motion, and fall flat (body axis along the ground)
            const V3 roll = cross(N, f.vel) * (1.f / 0.35f);
            f.w = lerp(f.w, roll, 1.f - std::exp(-6.f * h));
            const float upright = dot(up, N);
            if (len(cross(up, N)) > 1e-3f) f.w = f.w + norm(cross(up, N)) * (-upright * 6.f * h);
            // bumping down the rocks hurts the faster you go
            const float vs = len(f.vel);
            if (vs > 8.f) { g.stats.health -= (vs - 8.f) * 0.012f * h; if (g.stats.health <= 0.f) { g.stats.health = 0; g.dead = true; } }
            if (slopeA < rad(32.f) && vs < 0.9f) f.stillT += h; else f.stillT = 0;
            if (slopeA < rad(32.f)) f.vel = f.vel * std::exp(-1.5f * h);   // grass / gentle ground stops the slide
        } else f.w = f.w * std::exp(-0.4f * h);
        (void)contact;
        const float wl = len(f.w);
        if (wl > 1e-4f) f.q = qaxis(f.w, wl * h) * f.q;
        { const float l = std::sqrt(f.q.x * f.q.x + f.q.y * f.q.y + f.q.z * f.q.z + f.q.w * f.q.w); f.q = { f.q.x / l, f.q.y / l, f.q.z / l, f.q.w / l }; }
        f.topY = std::max(f.topY, f.c.y - kHipY);
        f.flail = clampf(len(f.vel) / 6.f, 0.15f, 1.f) * (g.dead ? 0.2f : 1.f);
        if (f.stillT > 1.2f) {
            f.vel = V3(); f.w = V3(); f.flail = 0;
            const float drop = f.startY - (f.c.y - kHipY);
            if (drop > 8.f) { g.stats.health -= (drop - 8.f) * 0.008f; if (g.stats.health <= 0.f) { g.stats.health = 0; g.dead = true; } }
            if (drop > 3.f) { char b[64]; std::snprintf(b, sizeof b, g.dead ? "YOU FELL %.0f M AND DIED" : "YOU FELL %.0f M", drop); ShowToast(b); }
            if (!g.dead) f.upT = 0.001f;                     // get up
            f.stillT = -1e9f;
        }
    } else {
        // getting up: back to standing on the ground under the hips, facing the way the body lies
        f.upT += h;
        const V3 fw = qrot(f.q, V3(0, 1, 0));
        const float yaw = std::atan2(fw.x, fw.z);
        const float k = smooth01(f.upT / 1.6f);
        const float gy = terrain::groundAt(f.c.x, f.c.z);
        f.q = QNlerp(f.q, qaxis(V3(0, 1, 0), yaw), clampf(h * 3.f + k * 0.08f, 0.f, 1.f));
        f.c = lerp(f.c, V3(f.c.x, gy + kHipY, f.c.z), clampf(h * 3.f, 0.f, 1.f));
        if (f.upT > 1.6f) { f.on = false; g.yaw = yaw; g.pos = V3(f.c.x, gy, f.c.z); }
    }
    if (f.on) g.pos = V3(f.c.x, terrain::groundAt(f.c.x, f.c.z), f.c.z);
}

static void UpdateGame(float dt)
{
    const float sens = (0.0025f + 0.009f * g.set.sens) / std::max(0.5f, g.ui.S);
    const float invY = g.set.invertY ? -1.f : 1.f;
    // time of day
    const float dh = dt * 24.f / (DayMinutes() * 60.f);
    g.tod += dh;
    g.tod = std::fmod(g.tod, 24.f);
    if (g.set.dusk) g.tod = kDuskTod;
    UpdateWeather(dh);
    BuildWxTex(false);
    g.skyTime += dt;
    g.cloudClock += dt * (5.0 + 2.2 * g.wx.wind + 3.0 * g.wx.blizzard);
    g.sunLit += (g.sunLitT - g.sunLit) * std::min(1.f, dt * 0.9f);   // shadows fade over ~1-2 s as a cloud crosses the sun
    ComputeEnv(g.tod);
    // joystick value (screen up = forward)
    float jx = g.joyX, jy = -g.joyY;
    float mag = std::min(1.f, std::sqrt(jx * jx + jy * jy));
    if (mag < 0.08f || g.dead || g.fall.on || g.screen != Screen::Game) { jx = jy = 0; mag = 0; }
    AnimState& as = g.animState;

    g.camYaw -= g.lookDX * sens;
    {   // 0.12.1: while diving the camera can look far up (the surface, Snell's window, the sun); eases back after
        static float lo = rad(-30.f);
        const float want = g.dive ? rad(-68.f) : rad(-30.f);
        lo = want < lo ? want : lo + (want - lo) * clampf(dt * 3.f, 0.f, 1.f);
        g.camPitch = clampf(g.camPitch + g.lookDY * sens * invY, g.fpp ? rad(-70.f) : lo, g.fpp ? rad(75.f) : rad(65.f));
    }
    const V3 fg(std::sin(g.camYaw), 0, std::cos(g.camYaw));
    const V3 rg(-fg.z, 0, fg.x);
    V3 dir = fg * jy + rg * jx;
    // stamina: running drains it, resting refills it; empty = exhausted until it is back above 45%
    const bool wantRun = mag > 0.85f;
    float runSpeed = lerpf(2.9f, 4.0f, smooth01(as.stamina / 0.35f)) * lerpf(0.85f, 1.f, smooth01(g.stats.energy / 0.3f));
    float target = wantRun && !as.exhausted ? runSpeed : std::min(1.4f, 1.4f * (mag / 0.85f));
    if (as.exhausted) target = std::min(target, 1.0f);
    // ---- water: wading slows you down, deeper than the chest you swim (slow, tiring; sprint = fast crawl)
    const float depthHere = -terrain::groundAt(g.pos.x, g.pos.z);
    if (g.swim) target = (wantRun && !as.exhausted ? 1.7f : std::min(1.05f, 1.05f * mag / 0.85f)) * (as.exhausted ? 0.6f : 1.f);
    else if (depthHere > 0.3f) target *= lerpf(1.f, 0.45f, smooth01((depthHere - 0.3f) / 0.95f));
    if (g.fpp && jy < -0.1f) target = std::min(target, 1.6f);     // walking backwards is slower
    const float acc = target > g.speed ? 5.f : 7.f;
    g.speed += clampf(target - g.speed, -acc * dt, acc * dt);
    if (g.swim) as.stamina -= dt * (g.speed > 1.3f ? 0.075f : 0.018f + 0.012f * smooth01(g.speed));
    else if (g.speed > 2.4f) as.stamina -= dt * 0.105f;
    else as.stamina += dt * (g.speed < 0.2f ? 0.11f : 0.06f);
    as.stamina = clampf(as.stamina, 0.f, 1.f);
    if (as.stamina <= 0.01f) as.exhausted = true;
    if (as.exhausted && as.stamina > 0.45f) as.exhausted = false;

    // ---- slopes: the uphill grade along the way we move decides if we can walk it, slows us down, or needs the ice axe
    const bool axe = g.held >= 0 && g.hotbar[g.held].id == IT_ICEAXE && !as.exhausted;
    const V3 Ng = terrain::normalAt(g.pos.x, g.pos.z);
    const V3 upHill = len(V3(Ng.x, 0, Ng.z)) > 1e-4f ? norm(V3(-Ng.x, 0, -Ng.z)) : V3(0, 0, 1);
    const float tanSlope = std::sqrt(Ng.x * Ng.x + Ng.z * Ng.z) / std::max(0.05f, Ng.y);
    auto gradeAlong = [&](V3 d) { return std::atan(tanSlope * dot(upHill, d)); };   // + uphill, - downhill
    const float maxGrade = axe ? rad(72.f) : rad(38.f);
    // 0.12.9: small bumps (sand dunes, banks, little knolls) are steep only for a step or two. They used to block you
    // just like a real mountain face. Now the height you would actually have to climb decides: if the ground ahead
    // rises less than kSmallRise metres before it levels off or drops, you scramble up it (slower) instead.
    constexpr float kSmallRise = 2.6f;
    auto riseAhead = [&](V3 d) {
        float top = 0.f;
        for (int k = 1; k <= 12; ++k) {
            const V3 q = g.pos + d * (0.5f * (float)k);
            top = std::max(top, terrain::groundAt(q.x, q.z) - g.pos.y);
        }
        return top;
    };
    // the same idea for slipping: ground that is steep but low all around (a small mound) does not make you fall
    auto localRelief = [&]() {
        float lo = g.pos.y, hi = g.pos.y;
        for (int r = 1; r <= 3; ++r)
            for (int k = 0; k < 8; ++k) {
                const float a = (float)k * 0.785398f;
                const float h = terrain::groundAt(g.pos.x + std::cos(a) * 1.6f * r, g.pos.z + std::sin(a) * 1.6f * r);
                lo = std::min(lo, h); hi = std::max(hi, h);
            }
        return hi - lo;
    };
    auto limitMove = [&](V3 d, float& spd) -> V3 {
        if (g.swim) {   // swimming: free in the water, but climbing out needs ground that is not too steep
            const V3 nx = g.pos + d * 0.6f;
            const float gn = terrain::groundAt(nx.x, nx.z);
            if (gn > -1.0f && std::atan(tanSlope) > rad(40.f)) { spd = std::min(spd, 0.3f); return V3(); }
            return d;
        }
        const float gr = gradeAlong(d);
        if (gr > maxGrade && riseAhead(d) < kSmallRise) {
            // a small but steep bump: scramble up it, slowly (no ice axe needed)
            spd = std::min(spd * 0.55f, 1.1f);
            return d;
        }
        if (gr > maxGrade) {
            // too steep: only move along the contour (no going up), slowly
            V3 c = d - upHill * dot(d, upHill);
            spd = std::min(spd, 0.6f);
            if (g.steepToastT <= 0 && g.screen == Screen::Game) {
                ShowToast(axe ? "TOO STEEP EVEN WITH THE ICE AXE" : "TOO STEEP - YOU NEED AN ICE AXE TO CLIMB HERE");
                g.steepToastT = 4.f;
            }
            return len(c) > 1e-3f ? norm(c) * std::min(1.f, len(c)) : V3();
        }
        if (gr > rad(18.f)) spd *= lerpf(1.f, axe ? 0.35f : 0.5f, smooth01((gr - rad(18.f)) / rad(20.f)));
        // 0.12.9: steep descents are taken carefully (shorter, slower steps): no full sprint down a 35-45 deg slope,
        // where the legs could not reach the ground far below the next stride
        if (gr < -rad(26.f)) spd = std::min(spd, lerpf(4.2f, 1.5f, smooth01((-gr - rad(26.f)) / rad(14.f))));
        if (axe && gr > rad(31.f)) spd = std::min(spd, 0.75f);
        return d;
    };
    if (g.steepToastT > 0) g.steepToastT -= dt;
    float moveSpd = g.speed;
    if (g.fpp) {
        // first person: the body faces where the camera looks, the stick moves in that frame (strafe / back)
        const float diff = std::remainder(g.camYaw - g.yaw, 2.f * PI);
        const float step = clampf(diff, -14.f * dt, 14.f * dt);
        g.yaw += step;
        g.turnRate = lerpf(g.turnRate, dt > 0 ? step / dt : 0.f, 0.2f);
        if (mag > 0.01f) { const V3 d = limitMove(norm(dir), moveSpd); g.pos = g.pos + d * (moveSpd * dt); }
        as.aimOn = true; as.aimYaw = std::remainder(g.camYaw - g.yaw, 2.f * PI); as.aimPitch = g.camPitch;
    } else {
        if (mag > 0.01f) {
            const float want = std::atan2(dir.x, dir.z);
            float diff = std::remainder(want - g.yaw, 2.f * PI);
            const float step = clampf(diff, -9.f * dt, 9.f * dt) * smooth01(mag * 3.f);
            g.yaw += step;
            g.turnRate = lerpf(g.turnRate, dt > 0 ? step / dt : 0.f, 0.2f);
        } else g.turnRate = lerpf(g.turnRate, 0.f, 0.2f);
        const V3 fwd(std::sin(g.yaw), 0, std::cos(g.yaw));
        const V3 d = g.speed > 0.01f ? limitMove(fwd, moveSpd) : fwd;
        g.pos = g.pos + d * (moveSpd * dt);
        as.aimOn = false;
    }
    // the speed we really make on the slope feeds back so the animation matches (no running in place up a cliff)
    g.speed = std::min(g.speed, moveSpd + 0.25f);
    scatter::Collide(g.pos, 0.34f);   // the character's body (capsule) against trunks, stumps, logs and rocks
    if (g.fall.on) { g.speed = 0; g.pos = g.fall.c - V3(0, kHipY, 0); }
    g.pos.y = terrain::groundAt(g.pos.x, g.pos.z);
    {   // swim when the water is chest deep (hysteresis so it does not flicker at the drop-off)
        const float dep = -g.pos.y;
        if (!g.fall.on && !g.dead) {
            if (!g.swim && dep > 1.30f) { g.swim = true; if (g.held >= 0 && g.hotbar[g.held].id == IT_ICEAXE) g.held = -1; }
            else if (g.swim && dep < 1.10f) g.swim = false;
        }
        if (!g.swim) g.dive = false;
        const float surfY = -1.30f + 0.04f * std::sin((float)g.skyTime * 1.7f) + 0.08f * smooth01(g.speed / 1.2f);
        if (g.dive) {
            // under water: swim where the camera points (look down = dive deeper), slowly float up when still
            const float floorY = terrain::groundAt(g.pos.x, g.pos.z) + 0.45f;
            const float vy = mag > 0.05f ? -std::sin(g.camPitch) * g.speed * 1.1f : 0.25f;
            g.diveY = clampf(g.diveY + vy * dt, floorY, surfY);
            g.divePitch += (clampf(mag > 0.05f ? g.camPitch : 0.f, rad(-60.f), rad(70.f)) - g.divePitch) * clampf(dt * 3.f, 0.f, 1.f);
            g.pos.y = g.diveY;
            g.breath -= dt / 40.f;                         // about 40 s of air
            if (g.breath <= 0.f) {
                g.breath = 0;
                g.stats.health -= dt * 0.06f;
                if (g.drownToastT <= 0) { ShowToast("OUT OF AIR - SWIM UP"); g.drownToastT = 4.f; }
                if (g.stats.health <= 0.f) { g.stats.health = 0; g.dead = true; }
            }
            if (g.diveY >= surfY - 0.02f && vy > 0.f && g.breath < 0.9f && mag > 0.05f) g.dive = false;   // swam back up
        } else {
            g.breath = std::min(1.f, g.breath + dt / 6.f);
            g.divePitch *= std::max(0.f, 1.f - dt * 3.f);
            g.diveY = surfY;
        }
        if (g.swim && !g.dive) {
            // float with the head and shoulders out of the water, bobbing on the waves
            g.pos.y = surfY;
            if (as.stamina <= 0.01f) {   // too tired to stay up: drowning
                g.stats.health -= dt * 0.035f;
                if (g.drownToastT <= 0) { ShowToast("YOU ARE DROWNING - SWIM TO THE SHORE"); g.drownToastT = 5.f; }
                if (g.stats.health <= 0.f) { g.stats.health = 0; g.dead = true; }
            }
        }
        if (g.drownToastT > 0) g.drownToastT -= dt;
    }
    {
        const V3 fwd(std::sin(g.yaw), 0, std::cos(g.yaw));
        const float gr = gradeAlong(fwd);
        as.slope = gr;
        // 0.11.0: with the axe in hand on a slope (> 24 deg, walking or standing) it is used for balance
        const float gA = g.speed > 0.1f ? gr : std::atan(tanSlope);
        as.climb = (axe && gA > rad(24.f) && !g.fall.on && !g.swim) ? 1.f : 0.f;
        as.axeTrac = gA > rad(38.f) ? 1.f : gA < rad(35.f) ? 0.f : as.axeTrac;   // hysteresis between cane and traction
    }
    // ---- falling: climbing is hard work (more so up high, in thin cold air); out of stamina on a steep face you
    // lose your grip and tumble down. Without the ice axe very steep ground (> 50 deg) makes you slip.
    if (!g.fall.on && !g.dead && !g.swim && g.screen == Screen::Game) {
        const float slopeA = std::atan(tanSlope);
        if (as.climb > 0 && g.speed > 0.1f) as.stamina -= dt * (0.035f + 0.055f * smooth01((g.pos.y - 110.f) / 90.f));
        if (slopeA > rad(46.f) && (as.stamina <= 0.02f || as.exhausted) && (as.climb > 0 || (g.held >= 0 && g.hotbar[g.held].id == IT_ICEAXE)))
            StartFall("YOU LOST YOUR GRIP");
        else if (slopeA > rad(50.f) && !axe && localRelief() > kSmallRise + 1.4f)
            StartFall("YOU SLIPPED");
    }
    UpdateFall(dt);
    as.ragdoll = g.fall.on && g.fall.upT <= 0 ? 1.f : 0.f;
    as.ragFlail = g.fall.flail;
    // ---- item in the hands: pick-up animation, eating / drinking, items on the ground nearby
    if (g.held >= 0 && (!g.hotbar[g.held].id || g.dead)) { g.held = -1; g.useT = -1; }
    as.holdItem = g.held >= 0 && !g.fall.on && !g.swim ? HoldKind(g.hotbar[g.held].id) : 0;
    as.swim = g.swim && !g.fall.on ? 1.f : 0.f;
    as.holdPalmUp = g.held >= 0 && g.hotbar[g.held].id == IT_APPLE;
    if (as.climb > 0 && as.holdItem != 3) as.holdItem = 0;
    if (g.useT >= 0) {
        g.useT += dt / 1.9f;
        if (g.useT >= 1.f) {
            if (g.held >= 0) UseItem(g.hotbar[g.held]);
            g.useT = -1;
            if (g.held >= 0 && !g.hotbar[g.held].id) g.held = -1;
        }
    }
    as.useT = g.useT;
    g.nearDrop = -1;
    {
        float best = 1.7f;
        for (size_t i = 0; i < g.drops.size(); ++i) {
            const float d = len(V3(g.drops[i].p.x - g.pos.x, 0, g.drops[i].p.z - g.pos.z));
            if (d < best) { best = d; g.nearDrop = (int)i; }
        }
    }
    // environment feelings: cold up in the snow and at night, nervous in the dark
    const float alt = smooth01((g.pos.y - 175.f) / 60.f);
    UpdateStats(dt);
    as.cold = clampf(std::max((36.6f - g.stats.temp) / 1.4f, alt * 0.6f), 0.f, 1.f);
    as.fear = clampf(g.env.night * 0.85f, 0.f, 1.f);
    // feet on the real ground: height + slope under each foot (from the last pose), in the character's frame
    if (g.character && g.character->ok && !g.pose.world.empty()) {
        const Animator& an = g.character->anim;
        const M4 model = translate(g.pos) * rotY(g.yaw);
        for (int sd = 0; sd < 2; ++sd) {
            if (an.foot[sd] < 0) continue;
            const M4& fw = g.pose.world[an.foot[sd]];
            const V3 fp = xform(model, V3(fw(0, 3), 0, fw(2, 3)));
            const float gy = terrain::groundAt(fp.x, fp.z) - g.pos.y;
            g.footG[sd] += (gy - g.footG[sd]) * clampf(dt * 20.f, 0.f, 1.f);
            as.groundOfs[sd] = g.footG[sd];
            const V3 nw = terrain::normalAt(fp.x, fp.z);
            as.groundN[sd] = norm(xdir(rotY(-g.yaw), nw));
        }
    }
    {
        const float want = g.swim && !g.fall.on ? (g.dive ? 1.f : smooth01(g.speed / 0.9f)) : 0.f;
        g.swimLean += (want - g.swimLean) * clampf(dt * 3.f, 0.f, 1.f);
    }
    as.groundFn = &terrain::groundAt; as.wpos = g.pos; as.wyaw = g.yaw;   // 0.12.9: feet sampled in the animator
    as.speed = g.swim ? 0.f : g.speed; as.turn = g.turnRate; as.swimSpd = g.swim ? (g.dive ? std::max(g.speed, 0.7f) : g.speed) : 0.f;
    if (g.character && g.character->ok) g.character->anim.Update(g.character->model, as, dt, g.pose);
    // head bob phase follows the steps (idle = breathing sway), like the Idle / Walk / Run states of a head bob component
    g.bobPh = as.phase;
    {
        const float fms = 1000.f / TargetFps();
        StreamTerrain(g.pos, std::min(3.0f, fms * 0.16f));
        StreamGrass(g.pos, std::min(2.0f, fms * 0.11f)); scatter::Stream(g.pos, std::min(2.0f, fms * 0.11f), ScatterQ());
    }
    UpdateRadar();
    if (g.toastT > 0) g.toastT -= dt;
    UpdateSteam(dt);
}

static void GameView(View& v)
{
    v.world = true; v.farZ = ViewDistance() + 400.f;
    const float aspect = (float)g.W / std::max(1, g.H);
    v.proj = perspective(Fov(), aspect, g.fpp ? 0.05f : 0.08f, v.farZ);
    const V3 f(std::sin(g.camYaw) * std::cos(g.camPitch), -std::sin(g.camPitch), std::cos(g.camYaw) * std::cos(g.camPitch));
    const V3 right = norm(cross(f, V3(0, 1, 0)));
    const M4 model = CharModel();
    const float sp = g.speed;
    const float walkW = smooth01(sp / 0.35f), runW = smooth01((sp - 2.0f) / 1.6f);
    if (g.fpp && !g.fall.on && g.character && g.character->ok && !g.pose.world.empty()) {
        // eyes: in front of the head bone; the skeleton already moves with every step, the bob adds a little camera shake
        const int hb = g.character->anim.head;
        const M4& hw = g.pose.world[hb];
        V3 eye = xform(model, V3(hw(0, 3), hw(1, 3), hw(2, 3)) + qrot(qaxis(V3(0, 1, 0), g.animState.lookYaw), V3(0, 0.075f, 0.11f)));
        if (g.set.headBob) {
            const float t = g.animState.time;
            const float idle = (1.f - walkW) * 0.004f * std::sin(t * 2.f * PI * 0.25f);
            const float amp = lerpf(0.010f, 0.022f, runW) * walkW;
            eye = eye + V3(0, idle + amp * std::sin(4.f * PI * g.bobPh), 0) + right * (amp * 0.6f * std::sin(2.f * PI * g.bobPh));
        }
        v.eye = eye;
        V3 up(0, 1, 0);
        if (g.set.headBob) up = norm(up + right * (0.006f * walkW * (1.f + runW) * std::sin(2.f * PI * g.bobPh)));
        v.view = lookAt(eye, eye + f, up);
    } else {
        // third person, over the shoulder
        const float side = g.set.shoulder == 1 ? -1.f : 1.f;
        const V3 target = g.fall.on ? g.fall.c + V3(0, 0.55f, 0) : g.pos + V3(0, 1.55f, 0);
        const float dist = 2.5f + 0.25f * runW;
        const V3 sh = right * (0.55f * side);
        V3 eye = target - f * dist + sh;
        float bobY = 0;
        if (g.set.headBob) bobY = lerpf(0.006f, 0.014f, runW) * walkW * std::sin(4.f * PI * g.bobPh);
        eye.y += bobY;
        // keep the camera out of the mountain: walk from the head toward the camera and stop before the slope
        {
            const V3 from = target + sh * 0.3f;
            const V3 seg = eye - from; float keep = 1.f;
            for (int k = 1; k <= 14; ++k) {
                const float t = k / 14.f; const V3 q = from + seg * t;
                if (terrain::groundAt(q.x, q.z) + 0.32f > q.y) { keep = std::max(0.12f, (k - 1) / 14.f); break; }
            }
            eye = from + seg * keep;
        }
        float gy = terrain::groundAt(eye.x, eye.z) + 0.35f;
        if (!g.dive) gy = std::max(gy, terrain::kSeaLevel + 0.3f);              // above the sea unless diving
        else if (eye.y > -0.25f && eye.y < 0.25f) eye.y = -0.25f;               // diving: keep the lens off the surface
        if (eye.y < gy) eye.y = gy;
        v.eye = eye;
        v.view = lookAt(eye, target + sh + V3(0, bobY, 0), V3(0, 1, 0));
    }
    v.vp = v.proj * v.view;
}

// ============================================================================ UI screens
static const Col kWhite = rgba(235, 235, 235), kGrey = rgba(140, 140, 145), kDim = rgba(80, 80, 86), kAccent = rgba(255, 196, 46);
static const Col kPanel = rgba(14, 14, 16, 235);

static bool MenuItem(float x, float y, float size, const char* label, bool enabled = true)
{
    UI& u = g.ui;
    const float w = u.TextW(label, size) + 60 * u.S;
    Rect r{ x - 30 * u.S, y - 8 * u.S, w, size * 1.25f };
    const bool held = enabled && u.Held(r);
    if (held) u.RectF({ x - 30 * u.S, y + size * 0.18f, 8 * u.S, size * 0.8f }, kAccent);
    u.Text(x, y, size, label, enabled ? (held ? kAccent : kWhite) : kDim);
    return enabled && u.Tapped(r);
}

static bool Button(const Rect& r, const char* label, float size, bool primary = false)
{
    UI& u = g.ui;
    const bool held = u.Held(r);
    if (primary) u.RectF(r, held ? rgba(255, 215, 90) : kAccent);
    else { u.RectF(r, held ? rgba(60, 60, 66, 230) : rgba(28, 28, 32, 220)); u.Frame(r, 2 * u.S, held ? kAccent : rgba(90, 90, 96)); }
    u.Text(r.x + r.w * 0.5f, r.y + (r.h - size * 1.2f) * 0.5f, size, label, primary ? rgba(10, 10, 10) : kWhite, 1);
    return u.Tapped(r);
}

// word-wrap s to lines no wider than w
static std::vector<std::string> WrapText(const UI& u, const std::string& s, float size, float w)
{
    std::vector<std::string> lines; std::string line, word;
    auto flush = [&]() { if (!word.empty()) { std::string t = line.empty() ? word : line + " " + word; if (!line.empty() && u.TextW(t, size) > w) { lines.push_back(line); line = word; } else line = t; word.clear(); } };
    for (char c : s) { if (c == ' ') flush(); else word += c; }
    flush(); if (!line.empty()) lines.push_back(line);
    return lines;
}

// Loading screen (layout after classic survival-horror loaders): a dark, slowly pushing-in shot of the world, a tip
// (title + two sentences) at the upper left that cross-fades to the next one every 9 s + 20 ticks, and a spinning
// loading circle with NOW LOADING and the percentage at the lower left.
static void DrawLoading(App& a, float dt)
{
    UI& u = a.ui; const float S = u.S;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, a.W, a.H);
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    const bool full = a.loadDur > 0.f;
    if (a.loadTex && a.progBlit && full) {
        glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
        glUseProgram(a.progBlit);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, a.loadTex);
        glUniform1i(glGetUniformLocation(a.progBlit, "uTex"), 0);
        const float sa = (float)a.W / a.H, ia = (float)a.loadTexW / a.loadTexH;
        glUniform2f(glGetUniformLocation(a.progBlit, "uScale"), sa < ia ? sa / ia : 1.f, sa < ia ? 1.f : ia / sa);
        glUniform1f(glGetUniformLocation(a.progBlit, "uZoom"), 1.f + 0.06f * clampf(a.loadT / std::max(a.loadDur, 1.f), 0.f, 1.f));
        glUniform1f(glGetUniformLocation(a.progBlit, "uAlpha"), smooth01(a.loadT / 0.8f) * (1.f - smooth01((a.loadT - a.loadDur + 0.6f) / 0.6f)));
        glBindVertexArray(a.emptyVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
    }
    // spinner: 12 dots around a ring, the bright head chasing round (one turn per 1.2 s)
    const float cx = 150 * S, cy = u.H - 150 * S, R = 30 * S;
    const float spin = a.loadT / 1.2f;
    for (int i = 0; i < 12; ++i) {
        const float ang = (i / 12.f) * 2.f * PI;
        float k = std::fmod(spin * 12.f - i + 1200.f, 12.f) / 12.f;    // 0 = head
        const float al = 0.15f + 0.85f * (1.f - k);
        u.Disc(cx + std::sin(ang) * R, cy - std::cos(ang) * R, (3.0f + 2.5f * (1.f - k)) * S, withA(kWhite, al));
    }
    u.Text(cx + 60 * S, cy - 36 * S, 30 * S, "NOW LOADING", kWhite);
    u.RectF({ cx + 60 * S, cy + 2 * S, 300 * S, 2 * S }, withA(kWhite, 0.6f));
    const int pct = full ? (int)(100.f * clampf(a.loadT / a.loadDur, 0.f, 1.f)) : (a.pendingLoad >= 0 ? 10 : 100);
    u.Text(cx + 60 * S, cy + 10 * S, 24 * S, std::to_string(pct) + "%", kGrey);
    if (!full) return;
    // tip, cross-faded over the 20 delay ticks at the end of each cycle
    const int cyc = (int)(a.loadT / kTipSec);
    const float ph = a.loadT - cyc * kTipSec;
    const float al = smooth01(ph / (20 * kTick * 0.5f)) * (1.f - smooth01((ph - (kTipSec - 20 * kTick * 0.5f)) / (20 * kTick * 0.5f)));
    const LoadTip& t = kTips[(a.tipIdx + cyc * a.tipStep) % kTipN];
    const float tx = 200 * S, ty = u.H * 0.25f, ts = 32 * S, tw = std::min(u.W * 0.30f, 640 * S);
    u.Text(tx, ty, 36 * S, t.title, withA(kWhite, al));
    float y = ty + 60 * S;
    for (const std::string& line : WrapText(u, t.text, ts, tw)) { u.Text(tx, y, ts, line, withA(rgba(215, 215, 215), al)); y += ts * 1.45f; }
    (void)dt;
}

static void DrawMenu(App& a)
{
    UI& u = a.ui; const float S = u.S;
    const float x = 140 * S;
    u.Text(x, 120 * S, 170 * S, "ZUMIEZ", kWhite);
    u.RectF({ x + 4 * S, 330 * S, 120 * S, 5 * S }, kAccent);
    u.Text(x, 350 * S, 34 * S, "OPEN WORLD  -  PRE-ALPHA", kGrey);
    float y = 470 * S; const float step = 112 * S, size = 74 * S;
    if (MenuItem(x, y, size, a.hasSave ? "PLAY" : "PLAY")) {
        if (LoadGame()) RequestCharacter(a.charIndex, Screen::Game, true);
        else { a.selectIndex = a.charIndex; RequestCharacter(a.selectIndex, Screen::CharSelect); }
    }
    y += step;
    if (MenuItem(x, y, size, "NEW GAME")) { a.selectIndex = 0; RequestCharacter(0, Screen::CharSelect); }
    y += step;
    if (MenuItem(x, y, size, "SETTINGS")) { a.edit = a.set; a.settingsReturn = Screen::Menu; a.screen = Screen::Settings; }
    y += step;
    if (MenuItem(x, y, size, "QUIT")) { ANativeActivity_finish(a.app->activity); }
    u.Text(u.W - 40 * S, u.H - 70 * S, 30 * S, kVersion, kDim, 2);
    if (a.hasSave) u.Text(x, u.H - 70 * S, 28 * S, "PLAY CONTINUES YOUR SAVED GAME", kDim);
}

static void DrawCharSelect(App& a)
{
    UI& u = a.ui; const float S = u.S;
    u.Text(140 * S, 70 * S, 46 * S, "CHOOSE YOUR CHARACTER", kGrey);
    const CharInfo& ci = kRoster[a.selectIndex];
    u.Text(140 * S, 130 * S, 120 * S, ci.name, kWhite);
    u.Text(140 * S, 290 * S, 36 * S, ci.desc, kGrey);
    if (a.character && a.character->ok) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "%zu VERTICES   %zu TRIANGLES   %zu BONES", a.character->model.vertexCount, a.character->model.triCount, a.character->model.bones.size());
        u.Text(140 * S, 345 * S, 28 * S, buf, kAccent);
        u.Text(140 * S, 385 * S, 24 * S, a.character->lod == 2 ? "LEVEL OF DETAIL: ULTRA" : a.character->lod == 1 ? "LEVEL OF DETAIL: HIGH" : "LEVEL OF DETAIL: LOW", kDim);
    }
    // arrows
    const float cy = u.H * 0.55f, r = 60 * S;
    const float ccx = u.W * 0.655f, gap = std::min(400 * S, u.W * 0.3f);
    Rect left{ ccx - gap - r, cy - r, 2 * r, 2 * r }, right{ std::min(ccx + gap, u.W - 2 * r - 20 * S) - r + r, cy - r, 2 * r, 2 * r };
    Col lc = u.Held(left) ? kAccent : kWhite, rc = u.Held(right) ? kAccent : kWhite;
    u.Ring(left.x + r, cy, r, withA(lc, 0.6f)); u.Ring(right.x + r, cy, r, withA(rc, 0.6f));
    u.Tri(left.x + r + 16 * S, cy - 26 * S, left.x + r + 16 * S, cy + 26 * S, left.x + r - 20 * S, cy, lc);
    u.Tri(right.x + r - 16 * S, cy - 26 * S, right.x + r + 20 * S, cy, right.x + r - 16 * S, cy + 26 * S, rc);
    if (u.Tapped(left)) { a.selectIndex = (a.selectIndex + kRosterN - 1) % kRosterN; RequestCharacter(a.selectIndex, Screen::CharSelect); }
    if (u.Tapped(right)) { a.selectIndex = (a.selectIndex + 1) % kRosterN; RequestCharacter(a.selectIndex, Screen::CharSelect); }
    // dots
    for (int i = 0; i < kRosterN; ++i) u.Disc(ccx + (i - 1.5f) * 34 * S, u.H - 150 * S, 8 * S, i == a.selectIndex ? kAccent : kDim);
    if (Button({ 140 * S, u.H - 140 * S, 260 * S, 90 * S }, "BACK", 40 * S)) a.screen = Screen::Menu;
    if (Button({ u.W - 140 * S - 340 * S, u.H - 140 * S, 340 * S, 90 * S }, "START", 44 * S, true)) {
        SpawnNew(a.selectIndex);
        SaveGame();
        RequestCharacter(a.selectIndex, Screen::Game, true);
    }
    u.Text(ccx, u.H - 110 * S, 24 * S, "DRAG TO ROTATE", kDim, 1);
}

// ---- settings
enum RowType { R_CHOICE, R_TOGGLE, R_SLIDER, R_DROP };
struct Row { const char* label; RowType type; int* iv; float* fv; std::vector<const char*> opts; };

static std::vector<Row> SettingsRows(Settings& s, int tab)
{
    std::vector<Row> r;
    if (tab == 0) {
        r.push_back({ "GRAPHICS PRESET", R_DROP, &s.preset, nullptr, { "PERFORMANCE (NO EFFECTS)", "LOW", "MEDIUM", "HIGH", "ULTRA", "CUSTOM" } });
        r.push_back({ "RESOLUTION SCALE", R_CHOICE, &s.resScale, nullptr, { "50%", "75%", "100%" } });
        r.push_back({ "LEVEL OF DETAIL", R_CHOICE, &s.lod, nullptr, { "LOW", "HIGH", "ULTRA" } });
        r.push_back({ "TEXTURE QUALITY", R_CHOICE, &s.texQ, nullptr, { "64", "128", "256", "512", "1024" } });
        r.push_back({ "SHADOWS", R_CHOICE, &s.shadows, nullptr, { "OFF", "LOW", "HIGH", "ULTRA" } });
        r.push_back({ "ANTI-ALIASING", R_DROP, &s.aa, nullptr, { "OFF", "FXAA", "MSAA 2X", "MSAA 4X", "SMAA" } });
        r.push_back({ "UPSCALER (BELOW 100%)", R_CHOICE, &s.upscale, nullptr, { "BILINEAR", "FSR 1.0" } });
        r.push_back({ "FRAME GENERATION", R_CHOICE, &s.frameGen, nullptr, { "OFF", "2X" } });
        r.push_back({ "FRAME RATE", R_DROP, &s.fps, nullptr, { "30 FPS", "60 FPS", "120 FPS" } });
        r.push_back({ "V-SYNC", R_TOGGLE, &s.vsync, nullptr, {} });
        r.push_back({ "ADAPTIVE PERFORMANCE", R_TOGGLE, &s.dynPerf, nullptr, {} });
        r.push_back({ "WORLD STREAMING", R_CHOICE, &s.view, nullptr, { "450 M", "1 KM", "2 KM", "4.5 KM" } });
        r.push_back({ "GRASS QUALITY", R_CHOICE, &s.grassQ, nullptr, { "OFF", "LOW", "MEDIUM", "HIGH", "ULTRA" } });
        r.push_back({ "GRASS DISTANCE", R_CHOICE, &s.grassDist, nullptr, { "30 M", "60 M", "100 M", "150 M" } });
        r.push_back({ "SUN RAYS", R_CHOICE, &s.rays, nullptr, { "OFF", "LOW", "HIGH" } });
        r.push_back({ "VOLUMETRIC CLOUDS", R_CHOICE, &s.clouds, nullptr, { "OFF", "LOW", "HIGH", "ULTRA" } });
        r.push_back({ "DEPTH OF FIELD", R_CHOICE, &s.dof, nullptr, { "OFF", "LOW", "HIGH" } });
        r.push_back({ "HORIZON SHADOWS", R_TOGGLE, &s.farShadows, nullptr, {} });
        r.push_back({ "CONTACT SHADOWS", R_TOGGLE, &s.contactSh, nullptr, {} });
        r.push_back({ "SCREEN-SPACE REFLECTIONS", R_CHOICE, &s.ssr, nullptr, { "OFF", "LOW", "HIGH" } });
        r.push_back({ "RTGI (SCREEN-SPACE GI)", R_CHOICE, &s.rtgi, nullptr, { "OFF", "LOW", "HIGH" } });
        r.push_back({ "VOLUMETRIC FOG", R_CHOICE, &s.volFog, nullptr, { "OFF", "LOW", "HIGH" } });
        r.push_back({ "ATMOSPHERIC SCATTERING", R_TOGGLE, &s.scatterAtm, nullptr, {} });
        r.push_back({ "HEAT HAZE", R_TOGGLE, &s.heatHaze, nullptr, {} });
        r.push_back({ "CAMERA DITHER FADE", R_TOGGLE, &s.dither, nullptr, {} });
        r.push_back({ "TONE MAPPING", R_CHOICE, &s.tonemap, nullptr, { "ACES", "FILMIC", "REINHARD" } });
        r.push_back({ "VIGNETTE", R_CHOICE, &s.vignette, nullptr, { "OFF", "SUBTLE", "MEDIUM" } });
        r.push_back({ "FILTER LOOK", R_DROP, &s.look, nullptr, { "NATURAL", "CINEMATIC", "HORROR", "OPEN WORLD" } });
        r.push_back({ "SHADER FX PRESET (.FX)", R_DROP, &s.fxPreset, nullptr, { "OFF", "ZUMIEZ", "ONCE HUMAN", "IMPROVED VISUAL" } });
        r.push_back({ "SHADER FX STRENGTH", R_SLIDER, nullptr, &s.fxMix, {} });
        r.push_back({ "SHARPEN", R_TOGGLE, &s.sharpen, nullptr, {} });
        r.push_back({ "FILM GRAIN", R_TOGGLE, &s.grain, nullptr, {} });
        r.push_back({ "BRIGHTNESS", R_SLIDER, nullptr, &s.bright, {} });
        r.push_back({ "CONTRAST", R_SLIDER, nullptr, &s.contrast, {} });
        r.push_back({ "SATURATION", R_SLIDER, nullptr, &s.sat, {} });
    } else if (tab == 1) {
        r.push_back({ "MASTER VOLUME", R_SLIDER, nullptr, &s.volMaster, {} });
        r.push_back({ "AMBIENCE (WIND, SEA, BIRDS)", R_SLIDER, nullptr, &s.volAmb, {} });
        r.push_back({ "EFFECTS (FOOTSTEPS, WATER)", R_SLIDER, nullptr, &s.volSfx, {} });
        r.push_back({ "VOICE (BREATHING)", R_SLIDER, nullptr, &s.volVoice, {} });
    } else if (tab == 2) {
        r.push_back({ "LOOK SENSITIVITY", R_SLIDER, nullptr, &s.sens, {} });
        r.push_back({ "INVERT LOOK Y", R_TOGGLE, &s.invertY, nullptr, {} });
        r.push_back({ "JOYSTICK SIZE", R_SLIDER, nullptr, &s.joySize, {} });
        r.push_back({ "LEFT-HANDED (SWAP SIDES)", R_TOGGLE, &s.leftHanded, nullptr, {} });
    } else if (tab == 3) {
        r.push_back({ "DEFAULT VIEW", R_CHOICE, &s.fppDefault, nullptr, { "TPP", "FPP" } });
        r.push_back({ "TPP SHOULDER", R_CHOICE, &s.shoulder, nullptr, { "RIGHT", "LEFT" } });
        r.push_back({ "HEAD BOB", R_TOGGLE, &s.headBob, nullptr, {} });
        r.push_back({ "FIELD OF VIEW", R_SLIDER, nullptr, &s.fov, {} });
        r.push_back({ "SHOW FPS", R_TOGGLE, &s.showFps, nullptr, {} });
        r.push_back({ "ALWAYS DUSK (MISTY MOON)", R_TOGGLE, &s.dusk, nullptr, {} });
        r.push_back({ "DAY LENGTH", R_CHOICE, &s.dayLen, nullptr, { "12 MIN", "24 MIN", "48 MIN", "96 MIN" } });
        r.push_back({ "SEASON", R_CHOICE, &s.season, nullptr, { "CHANGING", "SPRING", "SUMMER", "AUTUMN", "WINTER" } });
        r.push_back({ "SEASON LENGTH", R_CHOICE, &s.seasonLen, nullptr, { "3 DAYS", "7 DAYS", "14 DAYS" } });
        r.push_back({ "NEW GAME STARTS AT", R_CHOICE, &s.startTime, nullptr, { "MORNING", "NOON", "EVENING", "NIGHT" } });
        r.push_back({ "RUN ANIMATION", R_CHOICE, &s.anim, nullptr, { "PROCEDURAL", "MOCAP" } });
    }
    return r;
}

// graphics presets. PERFORMANCE turns the shader effects off (no shadows, clouds, sun / moon rays, depth of field,
// anti-aliasing or extra far terrain detail); LOW .. ULTRA have them on in growing quality.
// 0.11.0 effects per preset (PERFORMANCE: all off)
static void ApplyPresetExtras(Settings& s, int p)
{
    struct E { int ssr, far, contact, rtgi, haze, vol, scat, wind, up; };
    static const E k[5] = { { 0, 0, 0, 0, 0, 0, 0, 0, 0 },     // performance
                            { 0, 0, 0, 0, 0, 0, 1, 1, 1 },     // low
                            { 1, 1, 0, 0, 1, 1, 1, 1, 1 },     // medium
                            { 1, 1, 1, 0, 1, 1, 1, 1, 1 },     // high
                            { 2, 1, 1, 1, 1, 2, 1, 1, 1 } };   // ultra
    if (p < 0 || p > 4) return;
    const E& q = k[p];
    s.ssr = q.ssr; s.farShadows = q.far; s.contactSh = q.contact; s.rtgi = q.rtgi; s.heatHaze = q.haze; s.volFog = q.vol;
    s.scatterAtm = q.scat; s.upscale = q.up;
}
static void ApplyPreset(Settings& s, int p)
{
    struct P { int res, lod, sh, aa, view, grass, gd, rays, clouds, dof; };
    static const P k[5] = { { 2, 0, 0, 0, 0, 1, 0, 0, 0, 0 },   // performance (0.12.0: stays at 100 % resolution)
                            { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 },   // low
                            { 2, 1, 1, 1, 1, 2, 1, 1, 2, 1 },   // medium
                            { 2, 2, 2, 1, 1, 3, 1, 2, 2, 1 },   // high
                            { 2, 2, 3, 3, 2, 4, 2, 2, 3, 2 } }; // ultra
    if (p < 0 || p > 4) return;
    const P& q = k[p];
    s.resScale = q.res; s.lod = q.lod; s.shadows = q.sh; s.aa = q.aa; s.view = q.view; s.grassQ = q.grass; s.grassDist = q.gd;
    s.rays = q.rays; s.clouds = q.clouds; s.dof = q.dof;
    s.texQ = p;   // 0.12.0: PERFORMANCE 64, LOW 128, MEDIUM 256, HIGH 512, ULTRA 1024 px textures
    ApplyPresetExtras(s, p);
}
// 0.12.0: the TEXTURE QUALITY setting changed: reload every tiered texture at the new size
static void ReloadTextures()
{
    static const char* tn[4] = { "terrain/grass.jpg", "terrain/meadow.jpg", "terrain/dirt.jpg", "terrain/rock.jpg" };
    for (int i = 0; i < 4; ++i) if (g.terrTex[i]) LoadTextureAsset(tn[i], nullptr, nullptr, g.terrTex[i]);
    if (g.moonTex) LoadTextureAsset("sky/moon.jpg", nullptr, nullptr, g.moonTex);
    if (g.fogNoiseTex) LoadTextureAsset("fx/fognoise.jpg", nullptr, nullptr, g.fogNoiseTex);
    if (g.character) for (auto& t : g.character->textures) if (t.second) LoadTextureAsset("characters/textures/" + t.first, nullptr, nullptr, t.second);
    scatter::ReloadTextures();
    ZLOG("textures reloaded at %d px", TexTierPx(g.set.texQ));
}
static void ApplySettings(const Settings& old)
{
    if (old.texQ != g.set.texQ) ReloadTextures();
    if (old.shadows != g.set.shadows) CreateShadowMap();
    if (old.vsync != g.set.vsync || old.fps != g.set.fps) ApplySwapInterval();
    if (old.view != g.set.view && (g.settingsReturn == Screen::Pause)) StreamTerrain(g.pos, -1.f);
    if (old.grassQ != g.set.grassQ || old.grassDist != g.set.grassDist) {
        FreeGrass();
        if (g.settingsReturn == Screen::Pause) { StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); }
    }
    if (old.anim != g.set.anim && g.character && g.character->ok && old.lod == g.set.lod) {
        if (g.set.anim == 1 && g.runClip.tracks.empty()) {
            std::vector<uint8_t> cd = LoadAsset("anim/run.zanim");
            if (cd.empty() || !ZLoadClip(g.runClip, cd.data(), cd.size())) ZERR("run.zanim: load failed");
        }
        g.character->anim.Bind(g.character->model, g.set.anim == 1 && !g.runClip.tracks.empty() ? &g.runClip : nullptr);
        g.pose.world.clear();
    }
    if (old.lod != g.set.lod && g.character) {
        const int idx = g.character->index;
        FreeCharacter();         // force reload with the new detail level
        RequestCharacter(idx, g.screen);
    }
    SaveSettings();
}

static void DrawSettings(App& a)
{
    UI& u = a.ui; const float S = u.S;
    u.RectF({ 0, 0, u.W, u.H }, a.settingsReturn == Screen::Pause ? rgba(8, 8, 10, 235) : rgba(0, 0, 0, 255));
    u.Text(120 * S, 50 * S, 70 * S, "SETTINGS", kWhite);
    const char* tabs[] = { "GRAPHICS", "AUDIO", "CONTROLS", "GAMEPLAY" };
    float tx = 120 * S;
    for (int i = 0; i < 4; ++i) {
        const float tw = u.TextW(tabs[i], 38 * S);
        Rect r{ tx - 20 * S, 150 * S, tw + 40 * S, 70 * S };
        const bool sel = a.settingsTab == i;
        u.Text(tx, 160 * S, 38 * S, tabs[i], sel ? kAccent : (u.Held(r) ? kWhite : kGrey));
        if (sel) u.RectF({ tx, 212 * S, tw, 4 * S }, kAccent);
        if (u.Tapped(r)) { a.settingsTab = i; a.dropOpen = -1; a.settingsScroll = 0; }
        tx += tw + 70 * S;
    }
    u.RectF({ 120 * S, 222 * S, u.W - 240 * S, 1.5f * S }, kDim);

    {
        std::vector<Row> rows = SettingsRows(a.edit, a.settingsTab);
        const int perCol = std::max(5, (int)(rows.size() + 1) / 2);
        const float colW = (u.W - 240 * S - 80 * S) * 0.5f, rowH = 88 * S, yTop = 240 * S;
        // the rows scroll (drag up / down) when a page has more of them than fit above the bottom buttons
        const float yBot = u.H - 150 * S, contentH = perCol * rowH + 20 * S;
        const float maxScroll = std::max(0.f, contentH - (yBot - yTop));
        if (a.dropOpen < 0) for (auto& d : u.downs) if (d.y > yTop && d.y < yBot) { a.settingsScroll -= a.dragDY; break; }
        a.settingsScroll = clampf(a.settingsScroll, 0.f, maxScroll);
        const float y0 = yTop + 20 * S - a.settingsScroll;
        // taps and touches outside the scrolling panel never reach the hidden rows
        std::vector<UI::Tap> outTaps;
        for (auto it = u.taps.begin(); it != u.taps.end();) {
            if (a.dropOpen < 0 && (it->y < yTop || it->y > yBot)) { outTaps.push_back(*it); it = u.taps.erase(it); } else ++it;
        }
        auto savedDowns = u.downs;
        u.downs.erase(std::remove_if(u.downs.begin(), u.downs.end(), [&](const auto& d) { return d.y < yTop || d.y > yBot; }), u.downs.end());
        u.Flush();
        glEnable(GL_SCISSOR_TEST); glScissor(0, (int)(u.H - yBot), (int)u.W, (int)(yBot - yTop));
        // an open dropdown takes every tap first: pick an option, or tap anywhere else to close it
        auto dropRect = [&](int i, int k) {
            const int col = i / perCol, ri = i % perCol;
            const float x = 120 * S + col * (colW + 80 * S), y = y0 + ri * rowH;
            return Rect{ x + colW * 0.52f, y + (rowH - 12 * S) + k * 72 * S, colW * 0.45f, 72 * S };
        };
        if (a.dropOpen >= (int)rows.size() || (a.dropOpen >= 0 && rows[a.dropOpen].type != R_DROP)) a.dropOpen = -1;
        if (a.dropOpen >= 0) {
            Row& row = rows[a.dropOpen];
            for (int k = 0; k < (int)row.opts.size(); ++k) if (u.Tapped(dropRect(a.dropOpen, k))) { *row.iv = k; a.dropOpen = -2; break; }
            if (a.dropOpen == -2 || !u.taps.empty()) { u.taps.clear(); if (a.dropOpen >= 0) a.dropOpen = -3; }
        }
        const bool dropJustClosed = a.dropOpen < -1; if (dropJustClosed) a.dropOpen = -1;
        for (size_t i = 0; i < rows.size(); ++i) {
            const int col = (int)i / perCol, ri = (int)i % perCol;
            const float x = 120 * S + col * (colW + 80 * S), y = y0 + ri * rowH;
            Row& row = rows[i];
            u.RectF({ x, y, colW, rowH - 12 * S }, rgba(22, 22, 26, 220));
            u.Text(x + 24 * S, y + (rowH - 12 * S - 34 * S) * 0.5f - 4 * S, 30 * S, row.label, kWhite);
            const float cx = x + colW * 0.52f, cw = colW * 0.45f, cy = y + (rowH - 12 * S) * 0.5f;
            if (row.type == R_CHOICE) {
                const int n = (int)row.opts.size();
                Rect l{ cx, y, cw * 0.25f, rowH - 12 * S }, r{ cx + cw * 0.75f, y, cw * 0.25f, rowH - 12 * S };
                u.Tri(cx + 34 * S, cy - 13 * S, cx + 34 * S, cy + 13 * S, cx + 14 * S, cy, u.Held(l) ? kAccent : kGrey);
                u.Tri(cx + cw - 34 * S, cy - 13 * S, cx + cw - 14 * S, cy, cx + cw - 34 * S, cy + 13 * S, u.Held(r) ? kAccent : kGrey);
                u.Text(cx + cw * 0.5f, cy - 19 * S, 30 * S, row.opts[*row.iv % n], kAccent, 1);
                if (u.Tapped(l)) *row.iv = (*row.iv + n - 1) % n;
                if (u.Tapped(r)) *row.iv = (*row.iv + 1) % n;
            } else if (row.type == R_DROP) {
                const int n = (int)row.opts.size();
                Rect box{ cx, y + 8 * S, cw, rowH - 28 * S };
                const bool open = a.dropOpen == (int)i;
                u.RectF(box, rgba(34, 34, 40, 240));
                u.Frame(box, 2 * S, open || u.Held(box) ? kAccent : rgba(90, 90, 96));
                u.Text(box.x + 24 * S, cy - 19 * S, 30 * S, row.opts[*row.iv % n], kAccent);
                // caret: down when closed, up when open
                const float kx = box.x + box.w - 40 * S;
                if (open) u.Tri(kx - 12 * S, cy + 7 * S, kx + 12 * S, cy + 7 * S, kx, cy - 8 * S, kGrey);
                else u.Tri(kx - 12 * S, cy - 7 * S, kx, cy + 8 * S, kx + 12 * S, cy - 7 * S, kGrey);
                if (!dropJustClosed && u.Tapped(box)) a.dropOpen = open ? -1 : (int)i;
            } else if (row.type == R_TOGGLE) {
                Rect box{ cx + cw - 54 * S, cy - 22 * S, 44 * S, 44 * S };
                Rect hit{ cx, y, cw, rowH - 12 * S };
                u.Frame(box, 3 * S, kGrey);
                if (*row.iv) u.RectF({ box.x + 9 * S, box.y + 9 * S, 26 * S, 26 * S }, kAccent);
                u.Text(cx, cy - 19 * S, 30 * S, *row.iv ? "ON" : "OFF", *row.iv ? kAccent : kGrey);
                if (u.Tapped(hit)) *row.iv = !*row.iv;
            } else {
                Rect track{ cx, cy - 4 * S, cw - 90 * S, 8 * S };
                Rect hit{ cx - 20 * S, y, cw - 50 * S, rowH - 12 * S };
                for (auto& d : u.downs) if (hit.in(d.x, d.y)) *row.fv = clampf((d.x - track.x) / track.w, 0.f, 1.f);
                u.RectF(track, kDim);
                u.RectF({ track.x, track.y, track.w * *row.fv, track.h }, kAccent);
                u.Disc(track.x + track.w * *row.fv, cy, 16 * S, kWhite);
                char b[16]; std::snprintf(b, sizeof b, "%d", (int)std::lround(*row.fv * 100));
                u.Text(cx + cw, cy - 19 * S, 30 * S, b, kWhite, 2);
                u.taps.erase(std::remove_if(u.taps.begin(), u.taps.end(), [&](const UI::Tap& t) { return hit.in(t.x, t.y); }), u.taps.end());
            }
        }
        if (maxScroll > 0.f) {   // scrollbar
            const float th = (yBot - yTop) * (yBot - yTop) / contentH, ty = yTop + (yBot - yTop - th) * (a.settingsScroll / maxScroll);
            u.RectF({ u.W - 96 * S, yTop, 6 * S, yBot - yTop }, rgba(40, 40, 46, 200));
            u.RectF({ u.W - 96 * S, ty, 6 * S, th }, kAccent);
        }
        u.Flush();
        glDisable(GL_SCISSOR_TEST);
        for (auto& t : outTaps) u.taps.push_back(t);
        u.downs = savedDowns;
        if (a.dropOpen >= 0) {
            const Row& row = rows[a.dropOpen];
            for (int k = 0; k < (int)row.opts.size(); ++k) {
                const Rect r = dropRect(a.dropOpen, k);
                const bool sel = *row.iv == k;
                u.RectF(r, sel ? rgba(52, 46, 24, 250) : rgba(28, 28, 32, 250));
                u.Frame(r, 1.5f * S, rgba(90, 90, 96));
                u.Text(r.x + 24 * S, r.y + r.h * 0.5f - 19 * S, 30 * S, row.opts[k], sel ? kAccent : kWhite);
            }
        }
    }
    // graphics preset: picking one sets the quality rows; changing a row by hand makes it CUSTOM
    {
        static int lastPreset = -1; static Settings lastEdit;
        Settings& e = a.edit;
        if (lastPreset >= 0 && e.preset != lastPreset && e.preset <= 4) ApplyPreset(e, e.preset);
        else if (lastPreset >= 0 && e.preset == lastPreset && e.preset <= 4) {
            const bool hand = e.resScale != lastEdit.resScale || e.lod != lastEdit.lod || e.shadows != lastEdit.shadows || e.aa != lastEdit.aa ||
                              e.view != lastEdit.view || e.grassQ != lastEdit.grassQ || e.grassDist != lastEdit.grassDist || e.rays != lastEdit.rays ||
                              e.clouds != lastEdit.clouds || e.dof != lastEdit.dof || e.ssr != lastEdit.ssr || e.farShadows != lastEdit.farShadows ||
                              e.contactSh != lastEdit.contactSh || e.rtgi != lastEdit.rtgi || e.heatHaze != lastEdit.heatHaze || e.volFog != lastEdit.volFog ||
                              e.scatterAtm != lastEdit.scatterAtm || e.upscale != lastEdit.upscale || e.texQ != lastEdit.texQ;
            if (hand) e.preset = 5;
        }
        lastPreset = e.preset; lastEdit = e;
    }
    // bottom buttons
    const float by = u.H - 130 * S, bh = 84 * S, bw = 380 * S;
    float bx = 120 * S;
    if (Button({ bx, by, bw, bh }, "SAVE CHANGES", 34 * S, true)) { Settings old = a.set; a.set = a.edit; ApplySettings(old); a.screen = a.settingsReturn; }
    bx += bw + 30 * S;
    if (Button({ bx, by, bw, bh }, "RESET TO DEFAULT", 34 * S)) a.edit = Settings();
    bx += bw + 30 * S;
    if (Button({ bx, by, bw, bh }, "DISCARD CHANGES", 34 * S)) { a.edit = a.set; a.screen = a.settingsReturn; }
}

// pause menu in the style of the Resident Evil 4 remake: the game frozen behind a dark blur (post shader), a plain
// vertical list on the left (the highlighted entry bigger and white, the rest grey), a status line bottom-left and a
// description of the highlighted entry bottom-centre. Touch only: no controller button hints.
static void DrawPause(App& a)
{
    UI& u = a.ui; const float S = u.S;
    struct Entry { const char* label; const char* desc; };
    static const Entry kE[5] = {
        { "RETURN TO GAME", "Exit the pause menu and return to the game." },
        { "SAVE GAME", "Save your survivor, the inventory and the world as they are right now." },
        { "OPTIONS", "Change the graphics, controls, camera and gameplay settings." },
        { "MAIN MENU", "Save the game and go back to the main menu." },
        { "QUIT GAME", "Save the game and close Zumiez." },
    };
    // a soft dark band behind the list (fades out to the right)
    for (int k = 0; k < 24; ++k) {
        const float x0 = k * 40 * S;
        u.RectF({ x0, 0, 40 * S, u.H }, rgba(0, 0, 0, (int)(120 * (1.f - k / 24.f) * (1.f - k / 24.f))));
    }
    const float x = 150 * S;
    float y = u.H * 0.5f - 300 * S;
    const float bigS = 58 * S, smallS = 40 * S, step = 96 * S;
    int act = -1;
    for (int k = 0; k < 5; ++k) {
        const bool sel = a.pauseSel == k;
        const float sz = sel ? bigS : smallS, xx = sel ? x : x + 34 * S;
        const Rect r{ x - 40 * S, y - 14 * S, 760 * S, step };
        if (u.Held(r)) a.pauseSel = k;
        if (sel) {   // highlight: thin glowing bar under the entry, fading to the right
            for (int b = 0; b < 16; ++b)
                u.RectF({ xx - 20 * S + b * 34 * S, y + sz * 1.22f, 34 * S, 2 * S }, rgba(255, 255, 255, (int)(150 * (1.f - b / 16.f))));
        }
        u.Text(xx, y + (bigS - sz) * 0.5f, sz, kE[k].label, sel ? kWhite : rgba(165, 165, 165, 235));
        if (u.Tapped(r)) { a.pauseSel = k; act = k; }
        y += step;
    }
    // bottom-left status line: day | time of day | survivor (like CHAPTER | DIFFICULTY | clock)
    {
        char b[160];
        const int day = (int)(a.wx.hours / 24.0) + 1;
        const int hh = (int)a.tod, mm = (int)((a.tod - hh) * 60.f);
        static const char* kSeasonName[4] = { "SPRING", "SUMMER", "AUTUMN", "WINTER" };
        std::snprintf(b, sizeof b, "DAY %d   |   %s   |   %02d:%02d   |   %s", day, kSeasonName[SeasonNow(a.wx.hours)], hh, mm, kRoster[a.charIndex].name);
        u.RectF({ 0, u.H - 92 * S, u.W, 1 * S }, rgba(255, 255, 255, 40));
        u.Text(60 * S, u.H - 66 * S, 28 * S, b, rgba(225, 225, 225, 235));
    }
    // bottom-centre: what the highlighted entry does
    u.Text(u.W * 0.5f + 120 * S, u.H - 160 * S, 30 * S, kE[std::clamp(a.pauseSel, 0, 4)].desc, rgba(235, 235, 235, 240), 1);
    switch (act) {
    case 0: a.screen = Screen::Game; break;
    case 1: SaveGame(); ShowToast("GAME SAVED"); a.screen = Screen::Game; break;
    case 2: a.edit = a.set; a.settingsReturn = Screen::Pause; a.screen = Screen::Settings; break;
    case 3: SaveGame(); a.screen = Screen::Menu; break;
    case 4: SaveGame(); ANativeActivity_finish(a.app->activity); break;
    default: break;
    }
}

static float JoyRadius() { return (105.f + 75.f * g.set.joySize) * g.ui.S; }
static void JoyDefault(float& x, float& y)
{
    const float R = JoyRadius(), m = 70 * g.ui.S;
    x = g.set.leftHanded ? g.ui.W - R - m - 60 * g.ui.S : R + m + 60 * g.ui.S;
    y = g.ui.H - R - m;
}
// mirror an x range for left-handed mode
static float MX(float x, float w) { return g.set.leftHanded ? g.ui.W - x - w : x; }
static void LayoutHud()
{
    const float S = g.ui.S, W = g.ui.W, H = g.ui.H, b = 64 * S, gap = 36 * S, m = 40 * S;
    // top-right, horizontal icon buttons: [TPP / FPP] [pause] (the survivor is chosen on the character screen only)
    g.hudPause = { MX(W - m - b, b), m, b, b };
    g.hudCam = { MX(W - m - 2 * b - gap, b), m, b, b };
    // radar under them
    g.radarR = 130 * S;
    g.radarCx = MX(W - m - g.radarR, 0); g.radarCy = m + b + 34 * S + g.radarR;
    // hotbar: 7 item slots + the inventory slot, bottom centre
    const float sz = 92 * S, sg = 10 * S, tw = (kHotbar + 1) * sz + kHotbar * sg;
    for (int i = 0; i <= kHotbar; ++i) g.hudHot[i] = { (W - tw) * 0.5f + i * (sz + sg), H - 40 * S - 26 * S - sz, sz, sz };
    g.hudRespawn = { W * 0.5f - 200 * S, H * 0.5f + 40 * S, 400 * S, 96 * S };
}
static bool HudHit(float x, float y)
{
    if (g.dead) return true;
    if (g.hudPause.in(x, y) || g.hudCam.in(x, y)) return true;
    { const float dx = x - g.radarCx, dy = y - g.radarCy; if (dx * dx + dy * dy < g.radarR * g.radarR) return true; }   // the minimap opens the map
    for (const Rect& r : g.hudHot) if (r.in(x, y)) return true;
    for (const Rect& r : g.hudAct) if (r.in(x, y)) return true;
    return false;
}

static Col StatCol(float f) { return f < 0.2f ? rgba(235, 70, 55) : f < 0.4f ? rgba(250, 200, 50) : kWhite; }

// one status icon: outline + solid silhouette filled from the bottom by the level
static void StatusIcon(int id, const Rect& r, float frac, Col c)
{
    UI& u = g.ui;
    u.Icon(id * 2, r, withA(c, 0.85f));
    u.IconFill(id * 2 + 1, r, frac, withA(c, 0.92f));
}
static Col TempCol(float t) { return t < 35.8f ? rgba(90, 170, 255) : t > 38.f ? rgba(235, 70, 55) : kWhite; }

static void DrawSlot(const Rect& r, const Slot& s, bool sel, float alpha = 1.f)
{
    UI& u = g.ui; const float S = u.S;
    u.RectF(r, rgba(0, 0, 0, (int)(105 * alpha)));
    u.Frame(r, 2 * S, sel ? kAccent : rgba(255, 255, 255, (int)(70 * alpha)));
    if (s.id > IT_NONE && s.id < IT_COUNT) {
        const float p = r.w * 0.16f;
        u.Icon(kItems[s.id].icon, { r.x + p, r.y + p, r.w - 2 * p, r.h - 2 * p }, withA(kWhite, alpha));
        if (s.n > 1) { char b[8]; std::snprintf(b, sizeof b, "%d", s.n); u.Text(r.x + r.w - 8 * S, r.y + r.h - 32 * S, 24 * S, b, kWhite, 2); }
    }
}

static void OpenInventory() { g.screen = Screen::Inventory; g.invSel = -1; g.invYaw = 0; g.joyId = -1; g.joyX = g.joyY = 0; }

static void DrawRadar(App& a)
{
    UI& u = a.ui; const float S = u.S;
    if (!a.radarTex) return;
    u.Flush();
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glUseProgram(a.progRadar);
    glUniform2f(glGetUniformLocation(a.progRadar, "uScreen"), u.W, u.H);
    glUniform2f(glGetUniformLocation(a.progRadar, "uCenter"), a.radarCx, a.radarCy);
    glUniform1f(glGetUniformLocation(a.progRadar, "uRadius"), a.radarR);
    glUniform2f(glGetUniformLocation(a.progRadar, "uOfs"), (a.pos.x - a.radarX) / kRadarSpan, (a.pos.z - a.radarZ) / kRadarSpan);
    // screen right / down -> world (camera forward is up)
    const V3 f(std::sin(a.camYaw), 0, std::cos(a.camYaw)), rt(-f.z, 0, f.x);
    glUniform4f(glGetUniformLocation(a.progRadar, "uAxes"), rt.x, -f.x, rt.z, -f.z);
    glUniform1f(glGetUniformLocation(a.progRadar, "uZoom"), 120.f / kRadarSpan);    // 120 m radius
    glUniform1f(glGetUniformLocation(a.progRadar, "uAlpha"), 0.82f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, a.radarTex);
    glUniform1i(glGetUniformLocation(a.progRadar, "uMap"), 0);
    glBindVertexArray(a.emptyVao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    // world direction -> radar screen offset
    auto toScr = [&](V3 w) { return std::pair<float, float>(dot(w, rt), -dot(w, f)); };
    // player arrow (heading relative to the camera)
    const V3 pf(std::sin(a.yaw), 0, std::cos(a.yaw)), pr(-pf.z, 0, pf.x);
    const float s = 20 * S;
    auto P = [&](float fw, float sd) { auto q = toScr(pf * fw + pr * sd); return std::pair<float, float>(a.radarCx + q.first * s, a.radarCy + q.second * s); };
    auto t0 = P(1.f, 0), t1 = P(-0.7f, 0.65f), t2 = P(-0.35f, 0), t3 = P(-0.7f, -0.65f);
    u.Tri(t0.first, t0.second, t1.first, t1.second, t2.first, t2.second, kWhite);
    u.Tri(t0.first, t0.second, t2.first, t2.second, t3.first, t3.second, kWhite);
    // waypoint on the minimap (on the rim when it is farther than the minimap shows)
    if (a.wpOn) {
        const float k = a.radarR / 120.f;   // px per metre (120 m radius)
        auto q = toScr(V3(a.wp.x - a.pos.x, 0, a.wp.z - a.pos.z));
        float mx = q.first * k, my = q.second * k; const float l = std::sqrt(mx * mx + my * my), lim = a.radarR * 0.86f;
        if (l > lim) { mx *= lim / l; my *= lim / l; }
        const float px = a.radarCx + mx, py = a.radarCy + my, r = 11 * S;
        u.Tri(px, py - r, px + r, py, px, py + r, kAccent); u.Tri(px, py - r, px, py + r, px - r, py, kAccent);
    }
    // compass letters on the rim: north (world -Z), east (+X), south (+Z), west (-X)
    static const struct { V3 d; const char* t; } kCard[4] = { { V3(0, 0, -1), "N" }, { V3(1, 0, 0), "E" }, { V3(0, 0, 1), "S" }, { V3(-1, 0, 0), "W" } };
    for (const auto& c : kCard) {
        auto n = toScr(c.d);
        u.Text(a.radarCx + n.first * a.radarR * 0.80f, a.radarCy + n.second * a.radarR * 0.80f - 15 * S, 26 * S, c.t, c.t[0] == 'N' ? kWhite : rgba(235, 235, 235, 200), 1);
    }
}

// 0.12.6: compass strip at the top of the screen (DayZ style): bearings every 15 degrees, the cardinal and
// intercardinal letters, small ticks every 5 degrees, a red mark at the centre for where the camera looks.
// Semi-transparent white like the rest of the HUD, a little below the top edge, fading out toward its ends.
static void DrawCompass(App& a)
{
    UI& u = a.ui; const float S = u.S * 0.74f;   // 0.12.8: about a quarter smaller
    const V3 f(std::sin(a.camYaw), 0, std::cos(a.camYaw));
    float head = std::atan2(f.x, -f.z) * 180.f / PI;   // 0 = north (-Z), 90 = east (+X)
    if (head < 0) head += 360.f;
    const float cx = u.W * 0.5f, top = 50 * u.S;
    const float halfW = std::min(u.W * 0.19f, 430 * S), span = 75.f;   // degrees each side
    const float ppd = halfW / span;
    auto alphaAt = [&](float x) { const float t = std::fabs(x - cx) / halfW; return clampf((1.f - t) / 0.35f, 0.f, 1.f); };
    for (int d = -90; d <= 450; d += 5) {
        float rel = (float)d - head;
        while (rel > 180.f) rel -= 360.f;
        while (rel < -180.f) rel += 360.f;
        if (std::fabs(rel) > span) continue;
        const int b = ((d % 360) + 360) % 360;
        if (d < 0 || d >= 360) continue;   // each bearing once
        const float x = cx + rel * ppd;
        const float al = alphaAt(x);
        if (al <= 0.01f) continue;
        const char* card = b == 0 ? "N" : b == 45 ? "NE" : b == 90 ? "E" : b == 135 ? "SE" : b == 180 ? "S" : b == 225 ? "SW" : b == 270 ? "W" : b == 315 ? "NW" : nullptr;
        if (card) {
            const float sz = (b % 90 == 0 ? 42.f : 34.f) * S;
            u.Text(x, top - sz * 0.10f, sz, card, rgba(255, 255, 255, (uint8_t)(235 * al)), 1);
        } else if (b % 15 == 0) {
            char t[8]; std::snprintf(t, sizeof t, "%d", b);
            u.Text(x, top + 4 * S, 27 * S, t, rgba(255, 255, 255, (uint8_t)(200 * al)), 1);
        } else {
            u.RectF({ x - 1.2f * S, top + 12 * S, 2.4f * S, 12 * S }, rgba(255, 255, 255, (uint8_t)(150 * al)));
        }
    }
    // centre mark (red) just above the numbers
    u.RectF({ cx - 2 * S, top - 12 * S, 4 * S, 16 * S }, rgba(225, 40, 32, 235));
}

// ---- waypoint
static void SaveWaypoint()
{
    FILE* f = std::fopen(DataPath("waypoint.txt").c_str(), "w"); if (!f) return;
    std::fprintf(f, "%d %f %f", g.wpOn ? 1 : 0, g.wp.x, g.wp.z); std::fclose(f);
}
static void LoadWaypoint()
{
    FILE* f = std::fopen(DataPath("waypoint.txt").c_str(), "r"); g.wpOn = false; if (!f) return;
    int on = 0; float x = 0, z = 0;
    if (std::fscanf(f, "%d %f %f", &on, &x, &z) == 3) { g.wpOn = on != 0; g.wp = V3(x, 0, z); }
    std::fclose(f);
}
static void OpenMap()
{
    g.screen = Screen::Map; g.mapCX = g.pos.x; g.mapCZ = g.pos.z; g.joyId = -1; g.joyX = g.joyY = 0;
    if (g.mapMpp <= 0.f) g.mapMpp = 0.8f;
}
// waypoint in the 3D view: a diamond over the spot with the distance, held at the screen edge when it is off screen
static void DrawWaypointHud(App& a)
{
    if (!a.wpOn || !a.hudVPok) return;
    UI& u = a.ui; const float S = u.S;
    const V3 w(a.wp.x, terrain::groundAt(a.wp.x, a.wp.z) + 2.0f, a.wp.z);
    const float* m = a.hudVP.m;
    const float cx = m[0] * w.x + m[4] * w.y + m[8] * w.z + m[12], cy = m[1] * w.x + m[5] * w.y + m[9] * w.z + m[13];
    const float cw = m[3] * w.x + m[7] * w.y + m[11] * w.z + m[15];
    float nx, ny; bool on = cw > 0.1f;
    if (on) { nx = cx / cw; ny = cy / cw; on = std::fabs(nx) < 1.f && std::fabs(ny) < 1.f; }
    else { nx = cx; ny = -std::fabs(cy) - std::fabs(cx) * 0.25f; }   // behind: keep the side (clip x keeps its sign), push to the bottom
    float sx = (nx * 0.5f + 0.5f) * u.W, sy = (0.5f - ny * 0.5f) * u.H;
    if (!on) {   // clamp to an ellipse inside the screen edges
        const float ex = u.W * 0.5f - 70 * S, ey = u.H * 0.5f - 70 * S;
        float dx = sx - u.W * 0.5f, dy = sy - u.H * 0.5f; if (cw <= 0.1f) { dx = nx; dy = -ny; }
        const float l = std::sqrt(dx * dx / (ex * ex) + dy * dy / (ey * ey)); if (l > 1e-4f) { dx /= l; dy /= l; }
        sx = u.W * 0.5f + dx; sy = u.H * 0.5f + dy;
    }
    const float r = 15 * S;
    u.Tri(sx, sy - r, sx + r, sy, sx, sy + r, withA(kAccent, 0.95f)); u.Tri(sx, sy - r, sx, sy + r, sx - r, sy, withA(kAccent, 0.95f));
    const float d = std::sqrt((a.wp.x - a.pos.x) * (a.wp.x - a.pos.x) + (a.wp.z - a.pos.z) * (a.wp.z - a.pos.z));
    char b[32]; if (d < 1000.f) std::snprintf(b, sizeof b, "%d m", (int)d); else std::snprintf(b, sizeof b, "%.1f km", d / 1000.f);
    u.Text(sx, sy + r + 4 * S, 26 * S, b, kWhite, 1);
}
// ---- the map screen: drag to look around, pinch or +/- to zoom, tap to set a waypoint, tap it again to remove it
static void DrawMap(App& a)
{
    UI& u = a.ui; const float S = u.S;
    u.RectF({ 0, 0, u.W, u.H }, rgba(6, 8, 10, 235));
    const Rect P{ 40 * S, 40 * S, u.W - 80 * S - 440 * S, u.H - 80 * S };   // map panel; the forecast on the right
    const float pcx = P.x + P.w * 0.5f, pcy = P.y + P.h * 0.5f;
    // buttons first (they take their taps before the map does)
    const float bs = 84 * S, bx = P.x + P.w - bs - 16 * S;
    const Rect bClose{ u.W - 40 * S - bs, 40 * S, bs, bs }, bPlus{ bx, P.y + 16 * S, bs, bs }, bMinus{ bx, P.y + 26 * S + bs, bs, bs };
    const Rect bHome{ bx, P.y + 36 * S + 2 * bs, bs, bs }, bWx{ P.x + 16 * S, P.y + 16 * S, 300 * S, 70 * S };
    if (u.Tapped(bClose)) { a.screen = Screen::Game; return; }
    if (u.Tapped(bPlus)) a.mapMpp /= 1.6f;
    if (u.Tapped(bMinus)) a.mapMpp *= 1.6f;
    if (u.Tapped(bHome)) { a.mapCX = a.pos.x; a.mapCZ = a.pos.z; }
    if (u.Tapped(bWx)) a.mapWx = !a.mapWx;
    // drag / pinch (pointers that started on the panel)
    {
        std::vector<const Pointer*> on;
        for (const auto& p : a.ptrs) if (P.in(p.sx, p.sy)) on.push_back(&p);
        if (on.size() >= 2) {
            const float d = std::sqrt((on[0]->x - on[1]->x) * (on[0]->x - on[1]->x) + (on[0]->y - on[1]->y) * (on[0]->y - on[1]->y));
            if (a.mapPinch > 0.f && d > 10.f) a.mapMpp *= a.mapPinch / d;
            a.mapPinch = d;
        } else {
            a.mapPinch = 0.f;
            if (on.size() == 1) { a.mapCX -= a.dragDX * a.mapMpp; a.mapCZ -= a.dragDY * a.mapMpp; }
        }
    }
    a.mapMpp = clampf(a.mapMpp, 0.1f, 3.f);   // 0.12.0: the small world fits the screen at ~2 m per pixel
    const float mpp = a.mapMpp;
    const float wx0 = a.mapCX - (pcx - P.x) * mpp, wz0 = a.mapCZ - (pcy - P.y) * mpp, ww = P.w * mpp, wh = P.h * mpp;
    // build the tiles that are on screen (region tiles first, then the close-up ones when zoomed in)
    const float rad = 0.5f * std::sqrt(ww * ww + wh * wh);
    zmap::Pump(1, a.mapCX, a.mapCZ, std::min(rad, 14000.f), 3.0);
    const bool fine = mpp < 5.f;
    if (fine) zmap::Pump(0, a.mapCX, a.mapCZ, rad, 4.0);
    // draw
    u.Flush();
    glEnable(GL_SCISSOR_TEST); glScissor((int)P.x, (int)(u.H - (P.y + P.h)), (int)P.w, (int)P.h);
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(a.progMap);
    glUniform2f(glGetUniformLocation(a.progMap, "uScreen"), u.W, u.H);
    glUniform1f(glGetUniformLocation(a.progMap, "uAlpha"), 1.f);
    glUniform1i(glGetUniformLocation(a.progMap, "uTex"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(a.emptyVao);
    const double now = Now();
    for (int lv = 1; lv >= (fine ? 0 : 1); --lv) {
        const float TS = zmap::kSpan[lv];
        const int tx0 = (int)std::floor(wx0 / TS), tx1 = (int)std::floor((wx0 + ww) / TS);
        const int tz0 = (int)std::floor(wz0 / TS), tz1 = (int)std::floor((wz0 + wh) / TS);
        for (int tz = tz0; tz <= tz1; ++tz) for (int tx = tx0; tx <= tx1; ++tx) {
            zmap::Tile* t = zmap::Find(lv, tx, tz);
            if (!t) continue;
            t->used = now;
            const float sx = pcx + (tx * TS - a.mapCX) / mpp, sy = pcy + (tz * TS - a.mapCZ) / mpp, sw = TS / mpp;
            glUniform4f(glGetUniformLocation(a.progMap, "uRect"), sx, sy, sw + 0.5f, sw + 0.5f);
            glBindTexture(GL_TEXTURE_2D, t->tex);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
    }
    if (a.mapWx && a.wxTex) {
        glUseProgram(a.progMapWx);
        glUniform2f(glGetUniformLocation(a.progMapWx, "uScreen"), u.W, u.H);
        glUniform4f(glGetUniformLocation(a.progMapWx, "uRect"), P.x, P.y, P.w, P.h);
        glUniform4f(glGetUniformLocation(a.progMapWx, "uWRect"), wx0, wz0, ww, wh);
        glUniform4f(glGetUniformLocation(a.progMapWx, "uWxXf"), a.wxCX, a.wxCZ, kWxSpan, 1.f);
        glUniform1f(glGetUniformLocation(a.progMapWx, "uAlpha"), 1.f);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, a.wxTex);
        glUniform1i(glGetUniformLocation(a.progMapWx, "uWx"), 0);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    // markers: the player arrow, the waypoint
    auto S2 = [&](float x, float z) { return std::pair<float, float>(pcx + (x - a.mapCX) / mpp, pcy + (z - a.mapCZ) / mpp); };
    {
        const auto c = S2(a.pos.x, a.pos.z);
        const float s = 24 * S, fx = std::sin(a.yaw), fz = std::cos(a.yaw);
        auto Pt = [&](float fw, float sd) { return std::pair<float, float>(c.first + (fx * fw - fz * sd) * s, c.second + (fz * fw + fx * sd) * s); };
        const auto t0 = Pt(1.f, 0), t1 = Pt(-0.7f, 0.65f), t2 = Pt(-0.35f, 0), t3 = Pt(-0.7f, -0.65f);
        u.Disc(c.first, c.second, 30 * S, rgba(0, 0, 0, 90));
        u.Tri(t0.first, t0.second, t1.first, t1.second, t2.first, t2.second, kWhite);
        u.Tri(t0.first, t0.second, t2.first, t2.second, t3.first, t3.second, kWhite);
    }
    // taps on the map: set the waypoint, or remove it when tapping on it
    for (auto it = u.taps.begin(); it != u.taps.end();) {
        if (!P.in(it->x, it->y)) { ++it; continue; }
        const float x = a.mapCX + (it->x - pcx) * mpp, z = a.mapCZ + (it->y - pcy) * mpp;
        bool removed = false;
        if (a.wpOn) { const auto w = S2(a.wp.x, a.wp.z); const float dx = it->x - w.first, dy = it->y - (w.second - 20 * S); if (dx * dx + dy * dy < 46 * S * 46 * S) { a.wpOn = false; removed = true; } }
        if (!removed) { a.wpOn = true; a.wp = V3(x, 0, z); }
        SaveWaypoint();
        it = u.taps.erase(it);
    }
    if (a.wpOn) {
        const auto w = S2(a.wp.x, a.wp.z);
        const float r = 16 * S, px = w.first, py = w.second - 20 * S;
        u.Tri(px - 10 * S, py + 8 * S, px + 10 * S, py + 8 * S, px, w.second, kAccent);
        u.Tri(px, py - r, px + r, py, px, py + r, kAccent); u.Tri(px, py - r, px, py + r, px - r, py, kAccent);
        u.Disc(px, py, 5 * S, rgba(20, 20, 20));
    }
    u.Flush();
    glDisable(GL_SCISSOR_TEST);
    u.Frame(P, 2 * S, rgba(90, 90, 96));
    // scale bar (bottom left)
    {
        static const float steps[] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        float m = steps[0]; for (float s : steps) if (s / mpp < 260 * S) m = s;
        const float L = m / mpp, x = P.x + 24 * S, y = P.y + P.h - 36 * S;
        u.RectF({ x, y, L, 5 * S }, kWhite);
        u.RectF({ x, y - 10 * S, 3 * S, 15 * S }, kWhite); u.RectF({ x + L - 3 * S, y - 10 * S, 3 * S, 15 * S }, kWhite);
        char b[32]; if (m < 1000) std::snprintf(b, sizeof b, "%d m", (int)m); else std::snprintf(b, sizeof b, "%d km", (int)(m / 1000));
        u.Text(x, y - 44 * S, 26 * S, b, kWhite);
    }
    // north + buttons
    u.Text(P.x + P.w * 0.5f, P.y + 12 * S, 30 * S, "N", kWhite, 1);
    auto btn = [&](const Rect& r, const char* t) {
        u.RectF(r, rgba(20, 20, 24, 220)); u.Frame(r, 2 * S, u.Held(r) ? kAccent : rgba(90, 90, 96));
        u.Text(r.x + r.w * 0.5f, r.y + r.h * 0.5f - 22 * S, 40 * S, t, kWhite, 1);
    };
    btn(bPlus, "+"); btn(bMinus, "-"); btn(bHome, "o"); btn(bClose, "X");
    u.RectF(bWx, rgba(20, 20, 24, 220)); u.Frame(bWx, 2 * S, a.mapWx ? kAccent : rgba(90, 90, 96));
    u.Text(bWx.x + 20 * S, bWx.y + 18 * S, 28 * S, a.mapWx ? "WEATHER RADAR ON" : "WEATHER RADAR OFF", a.mapWx ? kAccent : kGrey);
    // ---- forecast for where you are (the same weather field the sky and the radar use)
    const float fx = P.x + P.w + 30 * S, fw = u.W - 40 * S - fx;
    float fy = 150 * S;
    u.Text(fx, fy, 34 * S, "FORECAST", kWhite); fy += 56 * S;
    {
        const WxSample now = WxField(a.pos.x, a.pos.z, a.wx.hours);
        char b[64]; std::snprintf(b, sizeof b, "NOW  %s  %d C", WxName(now.kind), (int)std::lround(WxTemp(now, a.wx.hours)));
        u.Text(fx, fy, 30 * S, b, kAccent); fy += 50 * S;
        static const int hrs[] = { 1, 2, 3, 6, 9, 12, 24 };
        for (int k = 0; k < 7; ++k) {
            const double h = a.wx.hours + hrs[k];
            const WxSample w = WxField(a.pos.x, a.pos.z, h);
            const int hh = (int)std::fmod(h, 24.0);
            u.RectF({ fx, fy - 6 * S, fw, 50 * S }, rgba(22, 22, 26, 200));
            std::snprintf(b, sizeof b, "%02d:00", hh); u.Text(fx + 14 * S, fy, 26 * S, b, kGrey);
            u.Text(fx + 120 * S, fy, 26 * S, WxName(w.kind), w.kind == WX_RAIN ? rgba(120, 200, 255) : w.kind == WX_SUMMER ? rgba(255, 170, 70) : kWhite);
            std::snprintf(b, sizeof b, "%d C", (int)std::lround(WxTemp(w, h))); u.Text(fx + fw - 14 * S, fy, 26 * S, b, kWhite, 2);
            fy += 58 * S;
        }
        // legend
        fy += 14 * S;
        u.Text(fx, fy, 24 * S, "RAIN", kGrey);
        const Col rc[4] = { rgba(40, 190, 60), rgba(240, 225, 40), rgba(255, 110, 20), rgba(215, 20, 25) };
        for (int k = 0; k < 4; ++k) u.RectF({ fx + 90 * S + k * 50 * S, fy + 4 * S, 44 * S, 22 * S }, rc[k]);
        fy += 40 * S;
        u.RectF({ fx, fy + 4 * S, 44 * S, 22 * S }, rgba(205, 190, 225)); u.Text(fx + 56 * S, fy, 24 * S, "FOG", kGrey);
        u.RectF({ fx + 150 * S, fy + 4 * S, 44 * S, 22 * S }, rgba(255, 150, 60)); u.Text(fx + 206 * S, fy, 24 * S, "SUMMER", kGrey);
        fy += 50 * S;
        u.Text(fx, fy, 22 * S, a.wpOn ? "TAP THE MARKER TO REMOVE IT" : "TAP THE MAP TO SET A WAYPOINT", kGrey);
    }
}

static void DrawHud(App& a)
{
    UI& u = a.ui; const float S = u.S;
    LayoutHud();
    // ---- top-right icon buttons (no circles or outlines)
    auto iconBtn = [&](const Rect& r, int icon) {
        u.Icon(icon, r, u.Held(r) ? kAccent : rgba(255, 255, 255, 225));
        return !a.dead && u.Tapped(r);
    };
    if (iconBtn(a.hudPause, 15)) { a.screen = Screen::Pause; a.pauseSel = 0; SaveGame(); }
    if (iconBtn(a.hudCam, a.fpp ? 16 : 17)) {   // switch first / third person
        a.fpp = !a.fpp;
        if (a.fpp) a.camPitch = clampf(a.camPitch - rad(8.f), rad(-70.f), rad(75.f));
        else { a.camPitch = clampf(a.camPitch + rad(8.f), a.dive ? rad(-68.f) : rad(-30.f), rad(65.f)); }
    }
    DrawRadar(a);
    DrawCompass(a);
    if (!a.dead && u.Tapped({ a.radarCx - a.radarR, a.radarCy - a.radarR, 2 * a.radarR, 2 * a.radarR })) OpenMap();
    DrawWaypointHud(a);

    // ---- joystick: white ring + white knob only
    const float R = JoyRadius();
    float bx = a.joyBaseX, by = a.joyBaseY;
    if (a.joyId < 0) JoyDefault(bx, by);
    u.Ring(bx, by, R, rgba(255, 255, 255, a.joyId >= 0 ? 190 : 120));
    const float kx = bx + a.joyX * R, ky = by + a.joyY * R;
    u.Disc(kx, ky, R * 0.40f, rgba(255, 255, 255, a.joyId >= 0 ? 200 : 130));

    // ---- clock (top-left)
    {
        const float hx = a.set.leftHanded ? u.W - 40 * S : 40 * S; const int al = a.set.leftHanded ? 2 : 0;
        const float y0 = a.set.showFps ? 80 * S : 30 * S;
        const int hh = (int)a.tod, mm = (int)((a.tod - hh) * 60.f);
        char b[64]; std::snprintf(b, sizeof b, "%02d:%02d", hh, mm);
        u.Text(hx, y0, 44 * S, b, kWhite, al);
    }
    if (a.set.showFps) {
        char b[64];
        if (a.set.dynPerf && (a.perf.scale < 0.999f || a.perf.level)) std::snprintf(b, sizeof b, "%.0f FPS  (RES %.0f%%  FX -%d)", a.fpsShown, a.perf.scale * 100.f, a.perf.level);
        else std::snprintf(b, sizeof b, "%.0f FPS", a.fpsShown);
        u.Text(a.set.leftHanded ? u.W - 40 * S : 40 * S, 30 * S, 30 * S, b, kAccent, a.set.leftHanded ? 2 : 0);
    }

    // ---- status (bottom-right): temperature, energy, food, blood, hydration, health; stamina bar + sprint icon above
    {
        const Stats& st = a.stats;
        const float is = 58 * S, ig = 14 * S, total = 6 * is + 5 * ig;
        const float x0 = MX(u.W - 40 * S - total, total), y0 = u.H - 40 * S - is;
        const float tf = clampf((st.temp - 34.f) / 5.f, 0.f, 1.f);
        const float vals[6] = { tf, st.energy, st.food, st.blood, st.hydration, st.health };
        for (int i = 0; i < 6; ++i) {
            const Rect r{ x0 + i * (is + ig), y0, is, is };
            StatusIcon(i, r, vals[i], i == 0 ? TempCol(st.temp) : StatCol(vals[i]));
        }
        const float sy = y0 - 44 * S, ics = 36 * S;
        const float barX = x0 + ics + 12 * S, barW = total - ics - 12 * S, barH = 10 * S;
        const Col sc = a.animState.exhausted ? rgba(235, 70, 55) : a.animState.stamina < 0.3f ? rgba(250, 200, 50) : rgba(255, 255, 255, 220);
        u.Icon(12, { x0, sy - ics * 0.5f + barH * 0.5f, ics, ics }, a.speed > 2.4f ? kAccent : sc);
        u.RectF({ barX, sy, barW, barH }, rgba(0, 0, 0, 120));
        u.RectF({ barX, sy, barW * a.animState.stamina, barH }, sc);
        if (a.dive || a.breath < 0.999f) {   // breath while diving
            const float by = sy - 30 * S;
            const Col bc = a.breath < 0.25f ? rgba(235, 70, 55) : rgba(120, 200, 255, 230);
            u.Text(x0, by - 12 * S, 22 * S, "AIR", bc);
            u.RectF({ barX, by, barW, barH }, rgba(0, 0, 0, 120));
            u.RectF({ barX, by, barW * a.breath, barH }, bc);
        }
    }

    // ---- hotbar (bottom centre): 7 slots + inventory
    for (int i = 0; i < kHotbar; ++i) {
        const Rect& r = a.hudHot[i];
        DrawSlot(r, a.hotbar[i], i == a.hotSel);
        char b[4]; std::snprintf(b, sizeof b, "%d", i + 1);
        u.Text(r.x + r.w * 0.5f, r.y + r.h + 2 * S, 22 * S, b, i == a.hotSel ? kAccent : rgba(255, 255, 255, 150), 1);
        if (!a.dead && u.Tapped(r)) {
            // tap: take the item into the hands (pick-up animation); tap the same slot again: put it away
            a.hotSel = i;
            if (a.held == i) { a.held = -1; a.useT = -1; }
            else if (a.hotbar[i].id) { a.held = i; a.useT = -1; }
            else a.held = -1;
        }
    }
    {
        const Rect& r = a.hudHot[kHotbar];
        u.RectF(r, rgba(0, 0, 0, 105)); u.Frame(r, 2 * S, rgba(255, 255, 255, 70));
        const float p = r.w * 0.2f;
        u.Icon(20, { r.x + p, r.y + p, r.w - 2 * p, r.h - 2 * p }, u.Held(r) ? kAccent : kWhite);
        if (!a.dead && u.Tapped(r)) OpenInventory();
    }
    if (a.hotSel >= 0 && a.hotbar[a.hotSel].id > IT_NONE) {
        const Rect& r = a.hudHot[a.hotSel];
        u.Text(r.x + r.w * 0.5f, r.y - 40 * S, 26 * S, kItems[a.hotbar[a.hotSel].id].name, rgba(255, 255, 255, 210), 1);
    }
    if (a.toastT > 0) u.Text(u.W * 0.5f, 120 * S, 34 * S, a.toast, withA(kWhite, clampf(a.toastT / 0.4f, 0.f, 1.f)), 1);

    a.hudAct.clear();
    // ---- crosshair + actions next to it (like a PC prompt: a key box and the action, right of and a bit below the dot)
    if (!a.dead) {
        const float cx = u.W * 0.5f, cy = u.H * 0.5f;
        u.Disc(cx, cy, 3.5f * S, rgba(0, 0, 0, 120));
        u.Disc(cx, cy, 2.5f * S, rgba(255, 255, 255, 220));
        float py = cy + 34 * S;
        const float px = cx + 64 * S, bh = 54 * S;
        auto action = [&](int icon, const char* key, const char* label) {
            const float tw = u.TextW(label, 28 * S);
            const Rect r{ px, py, bh + 16 * S + tw + 22 * S, bh };
            const bool held = u.Held(r);
            u.RectF(r, rgba(0, 0, 0, held ? 170 : 115));
            const Rect kb{ r.x + 6 * S, r.y + 6 * S, bh - 12 * S, bh - 12 * S };
            u.RectF(kb, held ? kAccent : rgba(255, 255, 255, 225));
            if (icon >= 0) u.Icon(icon, { kb.x + 5 * S, kb.y + 5 * S, kb.w - 10 * S, kb.h - 10 * S }, rgba(10, 10, 12));
            else u.Text(kb.x + kb.w * 0.5f, kb.y + kb.h * 0.5f - 15 * S, 26 * S, key, rgba(10, 10, 12), 1);
            u.Text(r.x + bh + 10 * S, r.y + bh * 0.5f - 17 * S, 28 * S, label, held ? kAccent : kWhite, 0);
            py += bh + 10 * S;
            a.hudAct.push_back(r);
            return u.Tapped(r);
        };
        if (a.held >= 0 && a.hotbar[a.held].id && a.animState.holdW > 0.6f) {
            const int id = a.hotbar[a.held].id;
            if (const char* verb = UseVerb(id)) {
                if (a.useT < 0) { if (action(kItems[id].icon, "", verb)) a.useT = 0; }
                else {   // progress while eating / drinking
                    const Rect pr{ px, py, 220 * S, 8 * S };
                    u.RectF(pr, rgba(0, 0, 0, 120)); u.RectF({ pr.x, pr.y, pr.w * clampf(a.useT, 0, 1), pr.h }, kAccent);
                    py += 24 * S;
                }
            }
            if (a.useT < 0 && action(-1, "X", "DROP")) DropHeld();
        }
        if (a.swim && !a.fall.on) {   // dive under / come up for air
            if (!a.dive) { if (-terrain::groundAt(a.pos.x, a.pos.z) > 2.2f && action(-1, "V", "DIVE")) { a.dive = true; a.diveY = a.pos.y; } }
            else if (action(-1, "^", "SURFACE")) a.dive = false;
        }
        if (a.nearDrop >= 0 && a.nearDrop < (int)a.drops.size()) {
            std::string l = std::string("TAKE ") + kItems[a.drops[a.nearDrop].id].name;
            if (action(29, "", l.c_str())) TakeNear();
        }
    }

    // ---- death
    if (a.dead) {
        u.RectF({ 0, 0, u.W, u.H }, rgba(40, 0, 0, 170));
        u.Text(u.W * 0.5f, u.H * 0.5f - 140 * S, 110 * S, "YOU DIED", rgba(235, 70, 55), 1);
        if (Button(a.hudRespawn, "RESPAWN", 40 * S, true)) {
            ResetSurvival();
            a.pos = V3(0, terrain::groundAt(0, 0), 0); a.speed = 0; a.swim = false; a.swimLean = 0; a.dive = false; a.breath = 1.f;
            a.animState.stamina = 1; a.animState.exhausted = false;
            StreamTerrain(a.pos, -1.f); StreamGrass(a.pos, -1.f); scatter::Stream(a.pos, -1.f, ScatterQ());
            SaveGame();
        }
    }
}

// ---- inventory: player panel with a floating 3D character + stats, backpack grid, hotbar row
static void DrawInventoryCharacter(App& a, const Rect& r)
{
    UI& u = a.ui;
    if (!a.character || !a.character->ok || a.pose.skin.empty()) return;
    u.Flush();
    const int vx = (int)r.x, vy = (int)(u.H - (r.y + r.h)), vw = (int)r.w, vh = (int)r.h;
    glEnable(GL_SCISSOR_TEST); glScissor(vx, vy, vw, vh);
    glViewport(vx, vy, vw, vh);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    View v; v.world = false; v.farZ = 50.f;
    v.proj = perspective(rad(28.f), (float)vw / std::max(1, vh), 0.1f, 50.f);
    v.eye = V3(0, 0.95f, 3.95f);
    v.view = lookAt(v.eye, V3(0, 0.90f, 0), V3(0, 1, 0));
    v.vp = v.proj * v.view;
    glUseProgram(a.progSkin);
    SetLightUniforms(a.progSkin, v, M4(), true);
    glUniform1f(glGetUniformLocation(a.progSkin, "uShadowOn"), 0.f);
    DrawCharacter(a.progSkin, rotY(a.invYaw), false);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, g.W, g.H);
}

static void DrawInventory(App& a, float dt)
{
    UI& u = a.ui; const float S = u.S;
    u.RectF({ 0, 0, u.W, u.H }, rgba(0, 0, 0, 165));
    // tabs: backpack + 9 locked
    for (int i = 0; i < 10; ++i) {
        const Rect r{ 40 * S, 100 * S + i * 88 * S, 80 * S, 80 * S };
        u.RectF(r, i == 0 ? rgba(255, 196, 46, 60) : rgba(0, 0, 0, 120));
        u.Frame(r, 2 * S, i == 0 ? kAccent : rgba(255, 255, 255, 50));
        const float p = 18 * S;
        u.Icon(i == 0 ? 14 : 13, { r.x + p, r.y + p, r.w - 2 * p, r.h - 2 * p }, i == 0 ? kAccent : rgba(255, 255, 255, 90));
        if (u.Tapped(r) && i > 0) ShowToast("COMING SOON");
    }
    // player panel
    const Rect pp{ 150 * S, 100 * S, 520 * S, 880 * S };
    u.RectF(pp, rgba(16, 16, 20, 175));
    u.Text(pp.x + 30 * S, pp.y + 20 * S, 46 * S, kRoster[a.charIndex].name, kWhite);
    u.RectF({ pp.x + 32 * S, pp.y + 80 * S, 80 * S, 4 * S }, kAccent);
    const Rect cr{ pp.x, pp.y + 95 * S, pp.w, 520 * S };
    // drag on the character to rotate it
    a.invYaw += dt * 0.25f;
    for (auto& d : u.downs) if (cr.in(d.x, d.y)) { a.invYaw += a.dragDX * 0.01f / std::max(0.5f, S); break; }
    DrawInventoryCharacter(a, cr);
    u.Text(pp.x + pp.w - 30 * S, pp.y + 40 * S, 20 * S, "DRAG TO ROTATE", kDim, 2);   // in the header, clear of the feet
    {
        const Stats& st = a.stats;
        const char* names[6] = { "TEMPERATURE", "ENERGY", "FOOD", "BLOOD", "HYDRATION", "HEALTH" };
        const float vals[6] = { clampf((st.temp - 34.f) / 5.f, 0, 1), st.energy, st.food, st.blood, st.hydration, st.health };
        float y = cr.y + cr.h + 30 * S;
        for (int i = 0; i < 6; ++i, y += 38 * S) {
            const Col c = i == 0 ? TempCol(st.temp) : StatCol(vals[i]);
            StatusIcon(i, { pp.x + 30 * S, y, 32 * S, 32 * S }, vals[i], c);
            u.Text(pp.x + 80 * S, y, 26 * S, names[i], rgba(220, 220, 220), 0);
            char b[32];
            if (i == 0) std::snprintf(b, sizeof b, "%.1f C", st.temp); else std::snprintf(b, sizeof b, "%d%%", (int)std::lround(vals[i] * 100));
            u.Text(pp.x + pp.w - 30 * S, y, 26 * S, b, c, 2);
        }
    }
    // backpack grid + hotbar row
    const float gx = pp.x + pp.w + 40 * S, cell = 100 * S, sz = 92 * S;
    u.Text(gx, 100 * S, 40 * S, "BACKPACK", kWhite);
    auto slotAt = [&](int k) -> Slot& { return k < kBag ? a.bag[k] : a.hotbar[k - kBag]; };
    auto slotRect = [&](int k) -> Rect {
        if (k < kBag) return { gx + (k % kBagCols) * cell, 160 * S + (k / kBagCols) * cell, sz, sz };
        return { gx + (k - kBag) * cell, 640 * S, sz, sz };
    };
    u.Text(gx, 590 * S, 30 * S, "HOTBAR", kGrey);
    for (int k = 0; k < kBag + kHotbar; ++k) {
        const Rect r = slotRect(k);
        DrawSlot(r, slotAt(k), k == a.invSel);
        if (k >= kBag) { char b[4]; std::snprintf(b, sizeof b, "%d", k - kBag + 1); u.Text(r.x + 8 * S, r.y + 4 * S, 20 * S, b, kDim); }
        if (u.Tapped(r)) {
            if (a.invSel < 0) { if (slotAt(k).id) a.invSel = k; }
            else if (a.invSel == k) a.invSel = -1;
            else {
                Slot& s0 = slotAt(a.invSel); Slot& s1 = slotAt(k);
                if (s0.id == s1.id && s1.id) {   // merge stacks
                    const int mv = std::min(s0.n, kItems[s1.id].stack - s1.n);
                    if (mv > 0) { s1.n += mv; s0.n -= mv; if (s0.n <= 0) s0 = Slot(); } else std::swap(s0, s1);
                } else std::swap(s0, s1);
                a.invSel = -1;
            }
        }
    }
    // selected item details
    if (a.invSel >= 0 && slotAt(a.invSel).id) {
        const Slot& s = slotAt(a.invSel);
        const float dy = 760 * S;
        u.Text(gx, dy, 36 * S, kItems[s.id].name, kAccent);
        u.Text(gx, dy + 50 * S, 26 * S, kItems[s.id].desc, rgba(210, 210, 210));
        if (Button({ gx, dy + 100 * S, 240 * S, 80 * S }, "USE", 34 * S, true)) { UseItem(slotAt(a.invSel)); if (!slotAt(a.invSel).id) a.invSel = -1; }
    } else u.Text(gx, 760 * S, 26 * S, "TAP AN ITEM TO SELECT IT, TAP ANOTHER SLOT TO MOVE IT", kDim);
    // close
    const Rect cl{ u.W - 40 * S - 64 * S, 40 * S, 64 * S, 64 * S };
    u.Icon(21, cl, u.Held(cl) ? kAccent : kWhite);
    if (u.Tapped(cl)) { a.invSel = -1; a.screen = Screen::Game; }
    if (a.toastT > 0) u.Text(u.W * 0.5f, 40 * S, 34 * S, a.toast, withA(kWhite, clampf(a.toastT / 0.4f, 0.f, 1.f)), 1);
}

// ============================================================================ input
static void PointerDown(int id, float x, float y)
{
    Pointer p{ id, x, y, x, y, x, y, ROLE_UI, Now(), 0.f };
    if (g.screen == Screen::Game) {
        LayoutHud();
        const bool hud = HudHit(x, y);
        const bool joySide = g.set.leftHanded ? x > g.ui.W * 0.55f : x < g.ui.W * 0.45f;
        if (hud) p.role = ROLE_UI;
        else if (joySide && y > g.ui.H * 0.3f && g.joyId < 0) {
            p.role = ROLE_JOY; g.joyId = id;
            const float R = JoyRadius();
            float dx, dy; JoyDefault(dx, dy);
            // floating stick: the base jumps under the thumb (kept on screen)
            g.joyBaseX = clampf(x, R + 20 * g.ui.S, g.ui.W - R - 20 * g.ui.S);
            g.joyBaseY = clampf(y, R + 20 * g.ui.S, g.ui.H - R - 20 * g.ui.S);
            if (std::fabs(x - dx) < R * 1.2f && std::fabs(y - dy) < R * 1.2f) { g.joyBaseX = dx; g.joyBaseY = dy; }
            g.joyX = g.joyY = 0;
        } else p.role = ROLE_LOOK;
    }
    g.ptrs.push_back(p);
}
static void PointerMove(int id, float x, float y)
{
    for (auto& p : g.ptrs) if (p.id == id) {
        const float dx = x - p.lx, dy = y - p.ly;
        p.moved = std::max(p.moved, std::sqrt((x - p.sx) * (x - p.sx) + (y - p.sy) * (y - p.sy)));
        p.lx = p.x = x; p.ly = p.y = y;
        if (p.role == ROLE_LOOK) { g.lookDX += dx; g.lookDY += dy; }
        else if (p.role == ROLE_JOY) {
            const float R = JoyRadius();
            float jx = (x - g.joyBaseX) / R, jy = (y - g.joyBaseY) / R;
            const float l = std::sqrt(jx * jx + jy * jy);
            if (l > 1.f) { jx /= l; jy /= l; }
            g.joyX = jx; g.joyY = jy;
        } else { g.dragDX += dx; g.dragDY += dy; }
    }
}
static void PointerUp(int id, bool cancel)
{
    for (size_t i = 0; i < g.ptrs.size(); ++i) if (g.ptrs[i].id == id) {
        const Pointer p = g.ptrs[i];
        if (!cancel && p.role == ROLE_UI && p.moved < 40 * g.ui.S) { g.ui.taps.push_back({ p.x, p.y, false }); gaud::ev.click = g.screen != Screen::Game; }
        if (p.role == ROLE_JOY) { g.joyId = -1; g.joyX = g.joyY = 0; }
        g.ptrs.erase(g.ptrs.begin() + i);
        return;
    }
}

static void HandleBack()
{
    switch (g.screen) {
    case Screen::Game: g.screen = Screen::Pause; g.pauseSel = 0; SaveGame(); break;
    case Screen::Pause: g.screen = Screen::Game; break;
    case Screen::Inventory: g.invSel = -1; g.screen = Screen::Game; break;
    case Screen::Map: g.screen = Screen::Game; break;
    case Screen::Settings: g.edit = g.set; g.screen = g.settingsReturn; break;
    case Screen::CharSelect: g.screen = Screen::Menu; break;
    case Screen::Menu: ANativeActivity_finish(g.app->activity); break;
    }
}

static int32_t OnInput(android_app*, AInputEvent* e)
{
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(e) == AKEYCODE_BACK) {
            if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_UP) HandleBack();
            return 1;
        }
        return 0;
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t action = AMotionEvent_getAction(e);
    const int32_t a = action & AMOTION_EVENT_ACTION_MASK;
    const size_t pi = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    switch (a) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
        PointerDown(AMotionEvent_getPointerId(e, pi), AMotionEvent_getX(e, pi), AMotionEvent_getY(e, pi));
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < AMotionEvent_getPointerCount(e); ++i)
            PointerMove(AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i), AMotionEvent_getY(e, i));
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP:
        PointerUp(AMotionEvent_getPointerId(e, pi), false);
        break;
    case AMOTION_EVENT_ACTION_CANCEL:
        while (!g.ptrs.empty()) PointerUp(g.ptrs.back().id, true);
        break;
    default: break;
    }
    return 1;
}

static void OnCmd(android_app* app, int32_t cmd)
{
    switch (cmd) {
    case APP_CMD_INIT_WINDOW: if (app->window) InitDisplay(); break;
    case APP_CMD_TERM_WINDOW: TermSurface(); break;
    case APP_CMD_GAINED_FOCUS: g.focused = true; audio::StartDevice(); audio::SetPaused(false); break;
    case APP_CMD_LOST_FOCUS:
        audio::SetPaused(true);
        g.focused = false;
        while (!g.ptrs.empty()) PointerUp(g.ptrs.back().id, true);
        if (g.screen == Screen::Game) { g.screen = Screen::Pause; g.pauseSel = 0; SaveGame(); }
        break;
    case APP_CMD_PAUSE: case APP_CMD_SAVE_STATE: SaveGame(); break;
    case APP_CMD_CONFIG_CHANGED: case APP_CMD_WINDOW_RESIZED:
        if (g.glReady) { eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &g.W); eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &g.H); }
        break;
    default: break;
    }
}

// ============================================================================ frame
static V3 g_audEye;
static void Frame()
{
    const double now = Now();
    float dt = g.lastTime > 0 ? (float)(now - g.lastTime) : 1.f / 60.f;
    g.lastTime = now;
    dt = clampf(dt, 0.f, 0.1f);
    g.fpsAcc += dt; g.fpsFrames++;
    if (g.fpsAcc > 0.5f) { g.fpsShown = g.fpsFrames / g.fpsAcc; g.fpsAcc = 0; g.fpsFrames = 0; }

    eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &g.W);
    eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &g.H);
    UI& u = g.ui;
    u.Begin((float)g.W, (float)g.H);
    u.downs.clear();
    for (auto& p : g.ptrs) if (p.role == ROLE_UI) u.downs.push_back({ p.x, p.y, p.id });

    // deferred loading: the loading screen is drawn first, then the character / world load behind it
    if (g.loading) {
        if (g.pendingLoad >= 0 && g.loadingFrames-- <= 0) {
            LoadCharacter(g.pendingLoad);
            if (g.afterLoad == Screen::Game) { StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z); ComputeEnv(g.tod); }
            g.pendingLoad = -1;
            g.pose.world.clear();
            dt = 0;                                   // the load itself counts as one frame
        }
        g.loadT += dt;
        if (g.pendingLoad < 0 && g.loadT >= g.loadDur) {
            g.loading = false;
            g.screen = g.afterLoad;
            g.lastTime = Now();
        }
        DrawLoading(g, dt);
        u.taps.clear();
        u.End();
        g.lookDX = g.lookDY = g.dragDX = g.dragDY = 0;
        return;
    }

    switch (g.screen) {
    case Screen::Menu:
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, g.W, g.H);
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);    // empty background (coming soon)
        DrawMenu(g);
        break;
    case Screen::CharSelect: {
        g.previewYaw += g.dragDX * 0.008f / std::max(0.5f, u.S) + dt * 0.35f;
        g.animState.speed = 0;
        if (g.character && g.character->ok) g.character->anim.Update(g.character->model, g.animState, dt, g.pose);
        View v; v.world = false; v.farZ = 50.f;
        const float aspect = (float)g.W / std::max(1, g.H);
        v.proj = perspective(rad(30.f), aspect, 0.1f, 50.f);
        v.eye = V3(-0.25f, 1.05f, 4.4f);
        v.view = lookAt(v.eye, V3(-0.25f, 0.95f, 0), V3(0, 1, 0));
        v.vp = v.proj * v.view;
        const M4 model = translate(V3(0.55f, 0, 0)) * rotY(g.previewYaw);
        RenderScene(v, model, V3(0.55f, 0.95f, 0), true);
        DrawCharSelect(g);
        break;
    }
    case Screen::Game:
    case Screen::Pause:
    case Screen::Inventory:
    case Screen::Map:
    case Screen::Settings: {
        const bool inWorld = g.screen != Screen::Settings || g.settingsReturn == Screen::Pause;
        if (inWorld) {
            if (g.screen == Screen::Game || g.screen == Screen::Inventory || g.screen == Screen::Map) {
                UpdateGame(dt);
                g.saveTimer += dt;
                if (g.saveTimer > 10.0) { g.saveTimer = 0; SaveGame(); }
            } else if (g.pose.world.empty() && g.character && g.character->ok) {
                g.character->anim.Update(g.character->model, g.animState, 0.f, g.pose);
            }
            ComputeEnv(g.tod);
            View v; GameView(v);
            g_audEye = v.eye; g.hudVP = v.vp; g.hudVPok = true;
            const M4 model = CharModel();
            // frame generation: every other in-game frame is re-projected instead of rendered (menus always render)
            const bool gen = g.set.frameGen && g.fgOk && g.screen == Screen::Game && (g.fgPhase ^= 1) == 1;
            if (gen) GeneratedFrame(v);
            else RenderScene(v, model, g.fall.on ? g.fall.c : g.pos + V3(0, 0.9f, 0), false, g.fpp && !g.fall.on);
            if (g.screen != Screen::Game) g.fgOk = false;
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, g.W, g.H);
            glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        }
        if (g.screen == Screen::Game) { if (!g.hideHud) DrawHud(g); }
        else if (g.screen == Screen::Inventory) DrawInventory(g, dt);
        else if (g.screen == Screen::Map) DrawMap(g);
        else if (g.screen == Screen::Pause) DrawPause(g);
        else DrawSettings(g);
        break;
    }
    }
    if (g.screen == Screen::Game) birds::Update(dt, g.pos);
    gaud::Update(dt, g_audEye, g.camYaw);
    u.End();
    g.lookDX = g.lookDY = g.dragDX = g.dragDY = 0;
}

// ---- thermal monitor (idea from the cpu_monitor / chillout tools): a low-priority thread polls the platform
// thermal status (Android 10+ AThermal API through dlsym, so older phones still run) and the hottest CPU / GPU /
// SoC thermal zone. The adaptive performance steps the effects down early while the phone heats up, instead
// of waiting for the kernel to throttle the clocks (which shows as sudden stutter).
static void ThermalThread()
{
    typedef void* (*AcquireFn)(); typedef int (*StatusFn)(void*);
    static AcquireFn acq = (AcquireFn)dlsym(RTLD_DEFAULT, "AThermal_acquireManager");
    static StatusFn st = (StatusFn)dlsym(RTLD_DEFAULT, "AThermal_getCurrentThermalStatus");
    void* mgr = acq ? acq() : nullptr;
    std::vector<std::string> zones;
    for (int i = 0; i < 64; ++i) {
        char b[96]; std::snprintf(b, sizeof b, "/sys/class/thermal/thermal_zone%d/type", i);
        FILE* f = std::fopen(b, "r"); if (!f) continue;
        char t[64] = {}; if (std::fscanf(f, "%63s", t) != 1) t[0] = 0; std::fclose(f);
        std::string ty(t); for (char& c : ty) c = (char)std::tolower((unsigned char)c);
        if (ty.find("cpu") != std::string::npos || ty.find("gpu") != std::string::npos || ty.find("soc") != std::string::npos ||
            ty.find("tsens") != std::string::npos || ty.find("mtktscpu") != std::string::npos || ty.find("skin") != std::string::npos) {
            std::snprintf(b, sizeof b, "/sys/class/thermal/thermal_zone%d/temp", i); zones.push_back(b);
        }
    }
    while (true) {
        int level = 0;
        if (mgr && st) {   // NONE 0, LIGHT 1, MODERATE 2, SEVERE 3, CRITICAL 4 ...
            const int s = st(mgr);
            level = s >= 3 ? 3 : s == 2 ? 2 : s == 1 ? 1 : 0;
        }
        float hot = 0;
        for (const std::string& z : zones) {
            FILE* f = std::fopen(z.c_str(), "r"); if (!f) continue;
            long v = 0; if (std::fscanf(f, "%ld", &v) == 1) { const float c = v > 1000 ? v / 1000.f : (float)v; if (c < 150.f) hot = std::max(hot, c); }
            std::fclose(f);
        }
        if (hot > 0) level = std::max(level, hot > 88.f ? 3 : hot > 78.f ? 2 : hot > 68.f ? 1 : 0);
        g.thermal.store(level);
        usleep(3000000);
    }
}

void android_main(android_app* app)
{
    { static bool started = false; if (!started) { started = true; std::thread(ThermalThread).detach(); } }
    g.app = app;
    app->onAppCmd = OnCmd;
    app->onInputEvent = OnInput;
    g.dataDir = app->activity->internalDataPath ? app->activity->internalDataPath : ".";
    LoadSettings();
    LoadWaypoint();
    {
        FILE* f = std::fopen(DataPath("save.txt").c_str(), "r");
        if (f) { g.hasSave = true; std::fclose(f); }
    }
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);

    while (true) {
        int events; android_poll_source* src;
        const int timeout = (g.glReady && g.focused) ? 0 : 200;
        while (ALooper_pollOnce(timeout == 0 ? 0 : timeout, nullptr, &events, (void**)&src) >= 0) {
            if (src) src->process(app, src);
            if (app->destroyRequested) {
                audio::StopDevice();
                SaveGame();
                FreeCharacter();
                FreeTerrain();
                FreeGrass();
                g.ui.Destroy();
                DestroySceneTargets();
                if (g.dpy != EGL_NO_DISPLAY) {
                    eglMakeCurrent(g.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                    if (g.surf != EGL_NO_SURFACE) eglDestroySurface(g.dpy, g.surf);
                    if (g.ctx != EGL_NO_CONTEXT) eglDestroyContext(g.dpy, g.ctx);
                    eglTerminate(g.dpy);
                }
                return;
            }
            if (!(g.glReady && g.focused)) break;   // re-check the timeout
        }
        if (!g.glReady) continue;
        const double t0 = Now();
        {   // adaptive performance: frame interval vs the target; drop the render scale fast, raise it slowly
            static double last = 0;
            auto& pf = g.perf; pf.frame++;
            const double dtF = last > 0 ? t0 - last : 0; last = t0;
            if (pf.fpsSet != g.set.fps) { pf.fpsSet = g.set.fps; pf.ceil = 0; pf.avgStart = 0; }
            // a 60 Hz screen cannot show 120 fps: once lowering the quality is seen not to help, that rate is the ceiling
            const double T = 1.0 / (pf.ceil > 0 ? std::min<double>(TargetFps(), pf.ceil) : TargetFps());
            if (dtF > 0 && dtF < 0.5) pf.avg = pf.avg <= 0 ? dtF : pf.avg + (dtF - pf.avg) * 0.08;
            const bool inGame = g.screen == Screen::Game || g.screen == Screen::Inventory || g.screen == Screen::Map;
            if (pf.avg > T * 1.12) pf.missT += dtF; else pf.missT = 0;
            if (g.set.dynPerf && inGame && pf.avg > 0 && t0 - pf.lastChange > 1.0) {
                if (pf.missT > 0.75) {                                    // missing the target for a while (not one hitch)
                    pf.missT = 0;
                    if (t0 - pf.lastRaise < 12.0) pf.holdUntil = t0 + 60.0; // just raised and it failed: stay lower
                    if (pf.scale >= 0.999f && pf.level == 0) pf.avgStart = pf.avg;
                    if ((pf.scale <= 0.55f || g.set.preset == 0) && pf.level >= 3 && pf.avgStart > 0 && pf.avg > pf.avgStart * 0.9) {
                        pf.ceil = 1.0 / pf.avg * 1.03; pf.scale = 1.f; pf.level = 0;   // display-limited, not GPU-limited
                    } else if (pf.scale > 0.55f && g.set.preset != 0) pf.scale = std::max(0.5f, pf.scale - (pf.avg > T * 1.5 ? 0.2f : 0.1f));
                    else if (pf.level < 3) pf.level++;
                    pf.lastChange = pf.lastDrop = t0;
                } else if (pf.busy < T * 0.6 && t0 - pf.lastDrop > 8.0 && t0 - pf.lastChange > 4.0 && t0 > pf.holdUntil) {   // headroom
                    if (pf.level > 0) pf.level--;
                    else if (pf.scale < 1.f) pf.scale = std::min(1.f, pf.scale + 0.1f);
                    pf.lastChange = pf.lastRaise = t0;
                }
            }
            if (g.set.dynPerf && inGame) {   // heating up: step the effects down before the clocks get throttled
                const int th = g.thermal.load();
                if (th >= 2 && pf.level < th - 1) { pf.level = th - 1; pf.lastChange = pf.lastDrop = t0; pf.holdUntil = t0 + 45.0; }
                if (th >= 3 && pf.scale > 0.75f && g.set.preset != 0) pf.scale = 0.75f;
                if (th >= 2) pf.holdUntil = std::max(pf.holdUntil, t0 + 20.0);
            }
            if (!g.set.dynPerf) { pf.scale = 1.f; pf.level = 0; }
            if (g.set.preset == 0) pf.scale = 1.f;   // 0.12.0: PERFORMANCE never drops the render scale (only effects)
        }
        Frame();
        if (!eglSwapBuffers(g.dpy, g.surf)) {
            if (eglGetError() == EGL_CONTEXT_LOST) ZERR("EGL context lost");
        }
        // frame cap at the chosen 30 / 60 / 120 fps (with v-sync a little early, so the swap lands on the next vblank)
        {
            const double target = 1.0 / TargetFps() - (g.set.vsync ? 0.002 : 0.0);
            const double spent = Now() - t0;
            g.perf.busy = g.perf.busy <= 0 ? spent : g.perf.busy + (spent - g.perf.busy) * 0.08;
            if (spent < target) usleep((useconds_t)((target - spent) * 1e6));
        }
    }
}
