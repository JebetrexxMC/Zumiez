// Zumiez - native Android game (NativeActivity, OpenGL ES 3.0).
// Main menu (Play / New Game / Settings / Quit) on an empty black background, character select, settings,
// a terrain-only open world, realistic MakeHuman-based characters (>100k vertices each) with procedural
// human animation, a virtual joystick, drag-to-look and a free camera.
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <android/window.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <time.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <unordered_map>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "third_party/stb_image.h"

#include "gl_util.h"
#include "shaders.h"
#include "zmath.h"
#include "character.h"
#include "terrain.h"
#include "ui.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
#ifndef EGL_OPENGL_ES3_BIT_KHR
#define EGL_OPENGL_ES3_BIT_KHR 0x0040
#endif

static const char* kVersion = "v0.2.0";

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
    int aa = 1;            // 0 off, 1 FXAA, 2 MSAA 2x, 3 MSAA 4x
    int fps = 1;           // 0: 30, 1: 60, 2: unlimited
    int vsync = 1;
    int view = 0;          // world streaming distance: 0: 450 m, 1: 1 km, 2: 2 km, 3: 4.5 km
    float bright = 0.5f, contrast = 0.5f, sat = 0.5f;
    float sens = 0.5f; int invertY = 0; float joySize = 0.5f; int leftHanded = 0;
    int fppDefault = 0;    // 0 third person (shoulder), 1 first person
    int shoulder = 0;      // 0 right shoulder, 1 left shoulder
    int headBob = 1;
    int dayLen = 1;        // 0: 12 min, 1: 24 min, 2: 48 min, 3: 96 min per full day
    int startTime = 0;     // new game: 0 morning, 1 noon, 2 evening, 3 night
    int clouds = 1;
    float fov = 0.5f; int showFps = 0;
};


// ============================================================================ app state
enum class Screen { Menu, CharSelect, Settings, Game, Pause };

struct Pointer { int id; float sx, sy, x, y, lx, ly; int role; double t0; float moved; };
enum { ROLE_UI = 0, ROLE_JOY = 1, ROLE_LOOK = 2 };

struct GpuModel {
    ZModel model;
    Animator anim;
    int index = -1, lod = -1;
    std::vector<std::pair<std::string, GLuint>> textures;
    bool ok = false;
};

struct App {
    android_app* app = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY; EGLSurface surf = EGL_NO_SURFACE; EGLContext ctx = EGL_NO_CONTEXT; EGLConfig cfg = nullptr;
    int W = 0, H = 0;
    bool glReady = false, focused = false, visible = false;
    std::string dataDir;

    // GL resources
    GLuint progSkin = 0, progShadow = 0, progTerrain = 0, progSky = 0, progPost = 0;
    GLuint emptyVao = 0, terrainVao = 0;
    GLuint terrainIbo5[5] = { 0, 0, 0, 0, 0 }; GLsizei terrainIdx5[5] = { 0, 0, 0, 0, 0 };
    std::unordered_map<long long, terrain::Chunk> chunks;
    GLuint shadowFbo = 0, shadowTex = 0; int shadowSize = 0;
    GLuint sceneFbo = 0, sceneTex = 0, sceneDepth = 0, msFbo = 0, msColor = 0, msDepth = 0; int sceneW = 0, sceneH = 0, sceneSamples = 0;
    float maxAniso = 0;
    UI ui;

    // game
    Settings set, edit;
    Screen screen = Screen::Menu, settingsReturn = Screen::Menu;
    int settingsTab = 0;
    std::unique_ptr<GpuModel> character;
    int charIndex = 0, selectIndex = 0;
    int pendingLoad = -1; int loadingFrames = 0; Screen afterLoad = Screen::Game;
    V3 pos; float yaw = 0, speed = 0, turnRate = 0;
    AnimState animState; Pose pose;
    float camYaw = PI, camPitch = rad(14.f), camDist = 3.2f;
    bool fpp = false;                 // first person view
    float tod = 8.f;                  // time of day, hours
    float bobPh = 0, bobAmt = 0;      // camera head bob
    float skyTime = 0;
    float footG[2] = { 0, 0 };
    struct Env { V3 sun, moon, light, lightCol, sky, gnd, fog, zenith; float night = 0, day = 1, shadowW = 1; } env;
    float previewYaw = 0;
    double lastTime = 0, saveTimer = 0;
    float fpsAcc = 0; int fpsFrames = 0; float fpsShown = 0;
    bool hasSave = false;
    float menuFade = 0;

    // input
    std::vector<Pointer> ptrs;
    float lookDX = 0, lookDY = 0, dragDX = 0;
    int joyId = -1; float joyBaseX = 0, joyBaseY = 0, joyX = 0, joyY = 0;
    Rect hudPause, hudCam, hudChar;
};
static App g;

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
static std::string DataPath(const char* f) { return g.dataDir + "/" + f; }

// settings.txt: one "key value" per line (unknown keys are ignored, missing keys keep their defaults)
#define ZSET_FIELDS(X) X(resScale, i) X(lod, i) X(shadows, i) X(aa, i) X(fps, i) X(vsync, i) X(view, i) X(bright, f) X(contrast, f) X(sat, f) \
    X(sens, f) X(invertY, i) X(joySize, f) X(leftHanded, i) X(fppDefault, i) X(shoulder, i) X(headBob, i) X(dayLen, i) X(startTime, i) X(clouds, i) X(fov, f) X(showFps, i)
static void SaveSettings()
{
    FILE* f = std::fopen(DataPath("settings.txt").c_str(), "w"); if (!f) return;
    const Settings& s = g.set;
    std::fprintf(f, "zumiez_settings 2\n");
#define ZW_i(n) std::fprintf(f, #n " %d\n", s.n);
#define ZW_f(n) std::fprintf(f, #n " %f\n", s.n);
#define ZW(n, t) ZW_##t(n)
    ZSET_FIELDS(ZW)
    std::fclose(f);
}
static void LoadSettings()
{
    FILE* f = std::fopen(DataPath("settings.txt").c_str(), "r"); if (!f) return;
    Settings s; char key[64]; char val[64]; bool v2 = false;
    while (std::fscanf(f, "%63s %63s", key, val) == 2) {
        if (!std::strcmp(key, "zumiez_settings")) { v2 = true; continue; }
#define ZR_i(n) if (!std::strcmp(key, #n)) s.n = std::atoi(val);
#define ZR_f(n) if (!std::strcmp(key, #n)) s.n = clampf((float)std::atof(val), 0.f, 1.f);
#define ZR(n, t) ZR_##t(n)
        ZSET_FIELDS(ZR)
    }
    std::fclose(f);
    if (!v2) return;   // old 0.1.x file: start from the new defaults
    s.resScale = std::clamp(s.resScale, 0, 2); s.lod = std::clamp(s.lod, 0, 2); s.shadows = std::clamp(s.shadows, 0, 3); s.aa = std::clamp(s.aa, 0, 3);
    s.fps = std::clamp(s.fps, 0, 2); s.view = std::clamp(s.view, 0, 3); s.dayLen = std::clamp(s.dayLen, 0, 3); s.startTime = std::clamp(s.startTime, 0, 3);
    g.set = s;
}
static void SaveGame()
{
    if (g.screen != Screen::Game && g.screen != Screen::Pause && !(g.screen == Screen::Settings && g.settingsReturn == Screen::Pause)) return;
    FILE* f = std::fopen(DataPath("save.txt").c_str(), "w"); if (!f) return;
    std::fprintf(f, "%d %f %f %f %f %f %f %d %f\n", g.charIndex, g.pos.x, g.pos.z, g.yaw, g.camYaw, g.camPitch, g.tod, g.fpp ? 1 : 0, g.animState.stamina);
    std::fclose(f);
    g.hasSave = true;
}
static bool LoadGame()
{
    FILE* f = std::fopen(DataPath("save.txt").c_str(), "r"); if (!f) return false;
    int c, fp = 0; float x, z, y, cy, cp, tod = 8.f, st = 1.f;
    const int nread = std::fscanf(f, "%d %f %f %f %f %f %f %d %f", &c, &x, &z, &y, &cy, &cp, &tod, &fp, &st);
    std::fclose(f);
    if (nread < 6 || c < 0 || c >= kRosterN) return false;
    g.charIndex = c; g.pos = V3(x, 0, z); g.yaw = y; g.camYaw = cy; g.camPitch = cp;
    g.tod = nread >= 7 ? std::fmod(std::fabs(tod), 24.f) : 8.f;
    g.fpp = nread >= 8 ? fp != 0 : g.set.fppDefault == 1;
    g.animState = AnimState(); g.animState.seed = (float)c; g.animState.stamina = nread >= 9 ? clampf(st, 0.f, 1.f) : 1.f;
    return true;
}

// ============================================================================ textures + characters
static GLuint LoadTexture(const std::string& name)
{
    if (name.empty()) return 0;
    std::vector<uint8_t> d = LoadAsset("characters/textures/" + name);
    if (d.empty()) return 0;
    int w, h, n;
    uint8_t* px = stbi_load_from_memory(d.data(), (int)d.size(), &w, &h, &n, 4);
    if (!px) return 0;
    GLuint t; glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (g.maxAniso > 1) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.f, g.maxAniso));
    return t;
}

static void FreeCharacter()
{
    if (!g.character) return;
    for (auto& p : g.character->model.parts) {
        if (p.vbo) glDeleteBuffers(1, &p.vbo);
        if (p.ibo) glDeleteBuffers(1, &p.ibo);
        if (p.vao) glDeleteVertexArrays(1, &p.vao);
    }
    for (auto& t : g.character->textures) glDeleteTextures(1, &t.second);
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
    m->anim.Bind(m->model);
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
    if (g.sceneDepth) glDeleteRenderbuffers(1, &g.sceneDepth);
    if (g.msFbo) glDeleteFramebuffers(1, &g.msFbo);
    if (g.msColor) glDeleteRenderbuffers(1, &g.msColor);
    if (g.msDepth) glDeleteRenderbuffers(1, &g.msDepth);
    g.sceneFbo = g.sceneTex = g.sceneDepth = g.msFbo = g.msColor = g.msDepth = 0;
    g.sceneW = g.sceneH = 0;
}

static void EnsureSceneTargets()
{
    const float sc = g.set.resScale == 0 ? 0.5f : g.set.resScale == 1 ? 0.75f : 1.f;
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
    if (!samples) {
        glGenRenderbuffers(1, &g.sceneDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, g.sceneDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g.sceneDepth);
    } else {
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

static bool InitGL()
{
    g.progSkin = LinkProgram(kSkinVS, kSkinFS);
    g.progShadow = LinkProgram(kSkinVS, kShadowFS);
    g.progTerrain = LinkProgram(kTerrainVS, kTerrainFS);
    g.progSky = LinkProgram(kSkyVS, kSkyFS);
    g.progPost = LinkProgram(kPostVS, kPostFS);
    glGenVertexArrays(1, &g.emptyVao);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && std::strstr(ext, "GL_EXT_texture_filter_anisotropic")) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &g.maxAniso);
    ZLOG("GL %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    if (!g.ui.Init(LoadAsset("fonts/Oswald.ttf"))) ZERR("font init failed");
    InitTerrain();
    CreateShadowMap();
    return true;
}

// ============================================================================ EGL
static void ApplySwapInterval()
{
    if (g.dpy == EGL_NO_DISPLAY) return;
    int iv = g.set.vsync ? (g.set.fps == 0 ? 2 : 1) : 0;
    eglSwapInterval(g.dpy, iv);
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
static V3 mixc(V3 a, V3 b, float t) { return a + (b - a) * clampf(t, 0.f, 1.f); }
static void ComputeEnv(float tod)
{
    App::Env& e = g.env;
    const float h = (tod / 24.f) * 2.f * PI - PI;        // 0 at noon
    const float tilt = rad(32.f);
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
    if (e.light.y < 0.08f) e.light = norm(V3(e.light.x, 0.08f, e.light.z));   // keep shadows sane near the horizon
    e.sky = mixc(mixc(V3(0.020f, 0.028f, 0.050f), V3(0.30f, 0.26f, 0.30f), smooth01((el + 0.15f) / 0.15f)), V3(0.36f, 0.46f, 0.62f), smooth01(el / 0.3f));
    e.gnd = mixc(V3(0.010f, 0.010f, 0.012f), V3(0.16f, 0.15f, 0.11f), e.day);
    e.fog = mixc(mixc(V3(0.020f, 0.028f, 0.050f), V3(0.80f, 0.50f, 0.36f), smooth01((el + 0.15f) / 0.15f)), V3(0.60f, 0.68f, 0.80f), smooth01((el - 0.02f) / 0.22f));
    e.fog = mixc(e.fog, V3(0.80f, 0.50f, 0.36f), dusk * 0.35f * e.day);
    e.zenith = mixc(mixc(V3(0.004f, 0.007f, 0.018f), V3(0.16f, 0.20f, 0.42f), smooth01((el + 0.15f) / 0.15f)), V3(0.16f, 0.30f, 0.62f), smooth01(el / 0.3f));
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
        glUniform1f(glGetUniformLocation(p, "uFogDen"), 1.9f / ViewDistance());
        glUniform3f(glGetUniformLocation(p, "uFogCol"), e.fog.x, e.fog.y, e.fog.z);
    }
    glUniform3f(glGetUniformLocation(p, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
    glUniformMatrix4fv(glGetUniformLocation(p, "uLightVP"), 1, GL_FALSE, lightVP.m);
    glUniformMatrix4fv(glGetUniformLocation(p, "uVP"), 1, GL_FALSE, v.vp.m);
    glUniform1f(glGetUniformLocation(p, "uShadowOn"), g.shadowSize ? 1.f : 0.f);
    glUniform1f(glGetUniformLocation(p, "uShadowW"), studio ? 1.f : e.shadowW);
    glUniform1f(glGetUniformLocation(p, "uShadowTexel"), g.shadowSize ? 1.f / g.shadowSize : 0.f);
    glUniform1i(glGetUniformLocation(p, "uShadowTaps"), g.set.shadows >= 2 ? 9 : 1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g.shadowTex);
    glUniform1i(glGetUniformLocation(p, "uShadow"), 2);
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

static void RenderScene(const View& v, const M4& charModel, V3 shadowCenter, bool studio, bool hideHead = false)
{
    EnsureSceneTargets();
    // ---- shadow map around the character
    M4 lightVP;
    if (g.shadowSize && g.character && g.character->ok) {
        const V3 sun = studio ? norm(V3(0.6f, 0.55f, 0.75f)) : g.env.light;
        // the box covers the whole shadow: longer when the sun (or moon) is low, shifted toward where the shadow falls
        float ext = 2.2f;
        if (!studio) {
            const float tanEl = sun.y / std::max(0.05f, std::sqrt(sun.x * sun.x + sun.z * sun.z));
            const float shadowLen = std::min(14.f, 1.9f / std::max(0.14f, tanEl));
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
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    // ---- main pass
    glBindFramebuffer(GL_FRAMEBUFFER, g.sceneSamples ? g.msFbo : g.sceneFbo);
    glViewport(0, 0, g.sceneW, g.sceneH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);

    if (v.world) {
        glUseProgram(g.progTerrain);
        SetLightUniforms(g.progTerrain, v, lightVP, false);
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
    }

    glUseProgram(g.progSkin);
    SetLightUniforms(g.progSkin, v, lightVP, studio);
    DrawCharacter(g.progSkin, charModel, false, hideHead);

    if (v.world) {   // sky last, only where nothing was drawn (depth 0.9999 with LEQUAL)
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
        glUniform1f(glGetUniformLocation(g.progSky, "uTime"), (float)std::fmod(g.skyTime, 100000.0));
        glUniform1f(glGetUniformLocation(g.progSky, "uClouds"), g.set.clouds ? 1.f : 0.f);
        glUniform3f(glGetUniformLocation(g.progSky, "uCamPos"), v.eye.x, v.eye.y, v.eye.z);
        glBindVertexArray(g.emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
    }

    if (g.sceneSamples) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.msFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g.sceneFbo);
        glBlitFramebuffer(0, 0, g.sceneW, g.sceneH, 0, 0, g.sceneW, g.sceneH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    // ---- post to the screen
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g.W, g.H);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(g.progPost);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g.sceneTex);
    glUniform1i(glGetUniformLocation(g.progPost, "uScene"), 0);
    glUniform2f(glGetUniformLocation(g.progPost, "uTexel"), 1.f / g.sceneW, 1.f / g.sceneH);
    glUniform1i(glGetUniformLocation(g.progPost, "uFxaa"), g.set.aa == 1 ? 1 : 0);
    glUniform1f(glGetUniformLocation(g.progPost, "uBright"), g.set.bright);
    glUniform1f(glGetUniformLocation(g.progPost, "uContrast"), g.set.contrast);
    glUniform1f(glGetUniformLocation(g.progPost, "uSat"), g.set.sat);
    glUniform1f(glGetUniformLocation(g.progPost, "uVignette"), studio ? 0.6f : 0.35f);
    glBindVertexArray(g.emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

// ============================================================================ gameplay
static float Fov() { return rad(55.f + 30.f * g.set.fov); }

static void SpawnNew(int index)
{
    g.charIndex = index;
    g.pos = V3(0, 0, 0); g.yaw = 0; g.speed = 0;
    g.camYaw = 0; g.camPitch = rad(10.f);
    g.animState = AnimState(); g.animState.seed = (float)index;
    static const float starts[4] = { 7.5f, 12.f, 17.6f, 22.f };
    g.tod = starts[std::clamp(g.set.startTime, 0, 3)];
    g.fpp = g.set.fppDefault == 1;
}

static void RequestCharacter(int index, Screen after)
{
    g.pendingLoad = index; g.loadingFrames = 2; g.afterLoad = after;
}

static float DayMinutes() { static const float m[4] = { 12.f, 24.f, 48.f, 96.f }; return m[std::clamp(g.set.dayLen, 0, 3)]; }

static void UpdateGame(float dt)
{
    const float sens = (0.0025f + 0.009f * g.set.sens) / std::max(0.5f, g.ui.S);
    const float invY = g.set.invertY ? -1.f : 1.f;
    // time of day
    g.tod += dt * 24.f / (DayMinutes() * 60.f);
    g.tod = std::fmod(g.tod, 24.f);
    g.skyTime += dt;
    ComputeEnv(g.tod);
    // joystick value (screen up = forward)
    float jx = g.joyX, jy = -g.joyY;
    float mag = std::min(1.f, std::sqrt(jx * jx + jy * jy));
    if (mag < 0.08f) { jx = jy = 0; mag = 0; }
    AnimState& as = g.animState;

    g.camYaw -= g.lookDX * sens;
    g.camPitch = clampf(g.camPitch + g.lookDY * sens * invY, g.fpp ? rad(-70.f) : rad(-30.f), g.fpp ? rad(75.f) : rad(65.f));
    const V3 fg(std::sin(g.camYaw), 0, std::cos(g.camYaw));
    const V3 rg(-fg.z, 0, fg.x);
    V3 dir = fg * jy + rg * jx;
    // stamina: running drains it, resting refills it; empty = exhausted until it is back above 45%
    const bool wantRun = mag > 0.85f;
    float runSpeed = lerpf(2.9f, 4.0f, smooth01(as.stamina / 0.35f));
    float target = wantRun && !as.exhausted ? runSpeed : std::min(1.4f, 1.4f * (mag / 0.85f));
    if (as.exhausted) target = std::min(target, 1.0f);
    if (g.fpp && jy < -0.1f) target = std::min(target, 1.6f);     // walking backwards is slower
    const float acc = target > g.speed ? 5.f : 7.f;
    g.speed += clampf(target - g.speed, -acc * dt, acc * dt);
    if (g.speed > 2.4f) as.stamina -= dt * 0.105f;
    else as.stamina += dt * (g.speed < 0.2f ? 0.11f : 0.06f);
    as.stamina = clampf(as.stamina, 0.f, 1.f);
    if (as.stamina <= 0.01f) as.exhausted = true;
    if (as.exhausted && as.stamina > 0.45f) as.exhausted = false;

    if (g.fpp) {
        // first person: the body faces where the camera looks, the stick moves in that frame (strafe / back)
        const float diff = std::remainder(g.camYaw - g.yaw, 2.f * PI);
        const float step = clampf(diff, -14.f * dt, 14.f * dt);
        g.yaw += step;
        g.turnRate = lerpf(g.turnRate, dt > 0 ? step / dt : 0.f, 0.2f);
        if (mag > 0.01f) g.pos = g.pos + norm(dir) * (g.speed * dt);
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
        g.pos = g.pos + fwd * (g.speed * dt);
        as.aimOn = false;
    }
    g.pos.y = terrain::groundAt(g.pos.x, g.pos.z);
    // environment feelings: cold up in the snow and at night, nervous in the dark
    const float alt = smooth01((g.pos.y - 105.f) / 45.f);
    as.cold = clampf(alt + g.env.night * 0.25f - (g.speed > 2.f ? 0.3f : 0.f), 0.f, 1.f);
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
    as.speed = g.speed; as.turn = g.turnRate;
    if (g.character && g.character->ok) g.character->anim.Update(g.character->model, as, dt, g.pose);
    // head bob phase follows the steps (idle = breathing sway), like the Idle / Walk / Run states of a head bob component
    g.bobPh = as.phase;
    StreamTerrain(g.pos, 3.0f);
}

static void GameView(View& v)
{
    v.world = true; v.farZ = ViewDistance() + 400.f;
    const float aspect = (float)g.W / std::max(1, g.H);
    v.proj = perspective(Fov(), aspect, g.fpp ? 0.05f : 0.08f, v.farZ);
    const V3 f(std::sin(g.camYaw) * std::cos(g.camPitch), -std::sin(g.camPitch), std::cos(g.camYaw) * std::cos(g.camPitch));
    const V3 right = norm(cross(f, V3(0, 1, 0)));
    const M4 model = translate(g.pos) * rotY(g.yaw);
    const float sp = g.speed;
    const float walkW = smooth01(sp / 0.35f), runW = smooth01((sp - 2.0f) / 1.6f);
    if (g.fpp && g.character && g.character->ok && !g.pose.world.empty()) {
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
        const V3 target = g.pos + V3(0, 1.55f, 0);
        const float dist = 2.5f + 0.25f * runW;
        const V3 sh = right * (0.55f * side);
        V3 eye = target - f * dist + sh;
        float bobY = 0;
        if (g.set.headBob) bobY = lerpf(0.006f, 0.014f, runW) * walkW * std::sin(4.f * PI * g.bobPh);
        eye.y += bobY;
        const float gy = terrain::groundAt(eye.x, eye.z) + 0.35f;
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

static void DrawMenu(App& a)
{
    UI& u = a.ui; const float S = u.S;
    const float x = 140 * S;
    u.Text(x, 120 * S, 170 * S, "ZUMIEZ", kWhite);
    u.RectF({ x + 4 * S, 330 * S, 120 * S, 5 * S }, kAccent);
    u.Text(x, 350 * S, 34 * S, "OPEN WORLD  -  PRE-ALPHA", kGrey);
    float y = 470 * S; const float step = 112 * S, size = 74 * S;
    if (MenuItem(x, y, size, a.hasSave ? "PLAY" : "PLAY")) {
        if (LoadGame()) RequestCharacter(a.charIndex, Screen::Game);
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
        a.screen = Screen::Game;
        SaveGame();
    }
    u.Text(ccx, u.H - 110 * S, 24 * S, "DRAG TO ROTATE", kDim, 1);
}

// ---- settings
enum RowType { R_CHOICE, R_TOGGLE, R_SLIDER };
struct Row { const char* label; RowType type; int* iv; float* fv; std::vector<const char*> opts; };

static std::vector<Row> SettingsRows(Settings& s, int tab)
{
    std::vector<Row> r;
    if (tab == 0) {
        r.push_back({ "RESOLUTION SCALE", R_CHOICE, &s.resScale, nullptr, { "50%", "75%", "100%" } });
        r.push_back({ "LEVEL OF DETAIL", R_CHOICE, &s.lod, nullptr, { "LOW", "HIGH", "ULTRA" } });
        r.push_back({ "SHADOWS", R_CHOICE, &s.shadows, nullptr, { "OFF", "LOW", "HIGH", "ULTRA" } });
        r.push_back({ "ANTI-ALIASING", R_CHOICE, &s.aa, nullptr, { "OFF", "FXAA", "MSAA 2X", "MSAA 4X" } });
        r.push_back({ "FPS LIMIT", R_CHOICE, &s.fps, nullptr, { "30", "60", "UNLIMITED" } });
        r.push_back({ "V-SYNC", R_TOGGLE, &s.vsync, nullptr, {} });
        r.push_back({ "WORLD STREAMING", R_CHOICE, &s.view, nullptr, { "450 M", "1 KM", "2 KM", "4.5 KM" } });
        r.push_back({ "BRIGHTNESS", R_SLIDER, nullptr, &s.bright, {} });
        r.push_back({ "CONTRAST", R_SLIDER, nullptr, &s.contrast, {} });
        r.push_back({ "SATURATION", R_SLIDER, nullptr, &s.sat, {} });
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
        r.push_back({ "DAY LENGTH", R_CHOICE, &s.dayLen, nullptr, { "12 MIN", "24 MIN", "48 MIN", "96 MIN" } });
        r.push_back({ "NEW GAME STARTS AT", R_CHOICE, &s.startTime, nullptr, { "MORNING", "NOON", "EVENING", "NIGHT" } });
        r.push_back({ "CLOUDS", R_TOGGLE, &s.clouds, nullptr, {} });
    }
    return r;
}

static void ApplySettings(const Settings& old)
{
    if (old.shadows != g.set.shadows) CreateShadowMap();
    if (old.vsync != g.set.vsync || old.fps != g.set.fps) ApplySwapInterval();
    if (old.view != g.set.view && (g.settingsReturn == Screen::Pause)) StreamTerrain(g.pos, -1.f);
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
        if (u.Tapped(r)) a.settingsTab = i;
        tx += tw + 70 * S;
    }
    u.RectF({ 120 * S, 222 * S, u.W - 240 * S, 1.5f * S }, kDim);

    if (a.settingsTab == 1) {
        u.Text(120 * S, 300 * S, 44 * S, "AUDIO IS COMING SOON", kGrey);
        u.Text(120 * S, 360 * S, 30 * S, "Music, effects and voice volume will appear here.", kDim);
    } else {
        std::vector<Row> rows = SettingsRows(a.edit, a.settingsTab);
        const int perCol = 5;
        const float colW = (u.W - 240 * S - 80 * S) * 0.5f, rowH = 88 * S, y0 = 260 * S;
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

static void DrawPause(App& a)
{
    UI& u = a.ui; const float S = u.S;
    u.RectF({ 0, 0, u.W, u.H }, rgba(0, 0, 0, 170));
    u.RectF({ 0, 0, 760 * S, u.H }, rgba(0, 0, 0, 200));
    const float x = 140 * S;
    u.Text(x, 140 * S, 110 * S, "PAUSED", kWhite);
    u.RectF({ x + 4 * S, 280 * S, 100 * S, 5 * S }, kAccent);
    float y = 400 * S; const float step = 110 * S, size = 70 * S;
    if (MenuItem(x, y, size, "RESUME")) a.screen = Screen::Game;
    y += step;
    if (MenuItem(x, y, size, "SETTINGS")) { a.edit = a.set; a.settingsReturn = Screen::Pause; a.screen = Screen::Settings; }
    y += step;
    if (MenuItem(x, y, size, "MAIN MENU")) { SaveGame(); a.screen = Screen::Menu; }
}

static float JoyRadius() { return (105.f + 75.f * g.set.joySize) * g.ui.S; }
static void JoyDefault(float& x, float& y)
{
    const float R = JoyRadius(), m = 70 * g.ui.S;
    x = g.set.leftHanded ? g.ui.W - R - m - 60 * g.ui.S : R + m + 60 * g.ui.S;
    y = g.ui.H - R - m;
}
static void LayoutHud()
{
    const float S = g.ui.S, W = g.ui.W, b = 100 * S, m = 40 * S;
    const float x = g.set.leftHanded ? m : W - m - b;
    g.hudPause = { x, m, b, b };
    g.hudCam = { x, m + b + 24 * S, b, b };
    g.hudChar = { x, m + 2 * (b + 24 * S), b, b };
}

static void DrawHud(App& a)
{
    UI& u = a.ui; const float S = u.S;
    LayoutHud();
    auto roundBtn = [&](const Rect& r, const char* t) {
        const bool h = u.Held(r);
        u.Disc(r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w * 0.5f, h ? rgba(255, 196, 46, 120) : rgba(0, 0, 0, 110));
        u.Ring(r.x + r.w * 0.5f, r.y + r.h * 0.5f, r.w * 0.5f, rgba(255, 255, 255, 150));
        u.Text(r.x + r.w * 0.5f, r.y + r.h * 0.5f - 17 * S, 28 * S, t, kWhite, 1);
        return u.Tapped(r);
    };
    if (roundBtn(a.hudPause, "II")) { a.screen = Screen::Pause; SaveGame(); }
    if (roundBtn(a.hudCam, a.fpp ? "FPP" : "TPP")) {   // switch first / third person
        a.fpp = !a.fpp;
        if (a.fpp) a.camPitch = clampf(a.camPitch - rad(8.f), rad(-70.f), rad(75.f));
        else { a.camPitch = clampf(a.camPitch + rad(8.f), rad(-30.f), rad(65.f)); }
    }
    if (roundBtn(a.hudChar, "CHAR")) { a.charIndex = (a.charIndex + 1) % kRosterN; a.animState.seed = (float)a.charIndex; RequestCharacter(a.charIndex, Screen::Game); }

    // joystick
    const float R = JoyRadius();
    float bx = a.joyBaseX, by = a.joyBaseY;
    if (a.joyId < 0) JoyDefault(bx, by);
    u.Disc(bx, by, R, rgba(0, 0, 0, 70));
    u.Ring(bx, by, R, rgba(255, 255, 255, a.joyId >= 0 ? 170 : 90));
    const float kx = bx + a.joyX * R, ky = by + a.joyY * R;
    u.Disc(kx, ky, R * 0.42f, a.joyId >= 0 ? rgba(255, 255, 255, 190) : rgba(255, 255, 255, 110));
    if (a.joyId >= 0 && std::sqrt(a.joyX * a.joyX + a.joyY * a.joyY) > 0.85f) u.Ring(bx, by, R * 1.08f, withA(kAccent, 0.8f));

    // labels
    const float sx = a.set.leftHanded ? 40 * S : u.W - 40 * S;
    u.Text(sx, u.H - 80 * S, 26 * S, a.fpp ? "FIRST PERSON - DRAG TO LOOK, STICK TO WALK / STRAFE" : "DRAG TO LOOK - PUSH STICK FULLY TO RUN", rgba(255, 255, 255, 110), a.set.leftHanded ? 0 : 2);
    // clock, mood, stamina
    {
        const float hx = a.set.leftHanded ? u.W - 40 * S : 40 * S; const int al = a.set.leftHanded ? 2 : 0;
        const float y0 = a.set.showFps ? 80 * S : 30 * S;
        const int hh = (int)a.tod, mm = (int)((a.tod - hh) * 60.f);
        char b[64]; std::snprintf(b, sizeof b, "%02d:%02d", hh, mm);
        u.Text(hx, y0, 44 * S, b, kWhite, al);
        u.Text(hx, y0 + 58 * S, 26 * S, MoodName(a.animState.mood), a.animState.mood >= MOOD_EXHAUSTED ? kAccent : kGrey, al);
        const float bw = 220 * S, bh = 10 * S, bx = a.set.leftHanded ? hx - bw : hx, by = y0 + 100 * S;
        u.RectF({ bx, by, bw, bh }, rgba(0, 0, 0, 120));
        const Col sc = a.animState.exhausted ? rgba(230, 80, 60) : a.animState.stamina < 0.3f ? kAccent : rgba(235, 235, 235, 200);
        u.RectF({ bx, by, bw * a.animState.stamina, bh }, sc);
    }
    if (a.set.showFps) {
        char b[64]; std::snprintf(b, sizeof b, "%.0f FPS", a.fpsShown);
        u.Text(a.set.leftHanded ? u.W - 40 * S : 40 * S, 30 * S, 30 * S, b, kAccent, a.set.leftHanded ? 2 : 0);   // clock goes below
    }
}

// ============================================================================ input
static void PointerDown(int id, float x, float y)
{
    Pointer p{ id, x, y, x, y, x, y, ROLE_UI, Now(), 0.f };
    if (g.screen == Screen::Game) {
        LayoutHud();
        const bool hud = g.hudPause.in(x, y) || g.hudCam.in(x, y) || g.hudChar.in(x, y);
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
        } else g.dragDX += dx;
    }
}
static void PointerUp(int id, bool cancel)
{
    for (size_t i = 0; i < g.ptrs.size(); ++i) if (g.ptrs[i].id == id) {
        const Pointer p = g.ptrs[i];
        if (!cancel && p.role == ROLE_UI && p.moved < 40 * g.ui.S) g.ui.taps.push_back({ p.x, p.y, false });
        if (p.role == ROLE_JOY) { g.joyId = -1; g.joyX = g.joyY = 0; }
        g.ptrs.erase(g.ptrs.begin() + i);
        return;
    }
}

static void HandleBack()
{
    switch (g.screen) {
    case Screen::Game: g.screen = Screen::Pause; SaveGame(); break;
    case Screen::Pause: g.screen = Screen::Game; break;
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
    case APP_CMD_GAINED_FOCUS: g.focused = true; break;
    case APP_CMD_LOST_FOCUS:
        g.focused = false;
        while (!g.ptrs.empty()) PointerUp(g.ptrs.back().id, true);
        if (g.screen == Screen::Game) { g.screen = Screen::Pause; SaveGame(); }
        break;
    case APP_CMD_PAUSE: case APP_CMD_SAVE_STATE: SaveGame(); break;
    case APP_CMD_CONFIG_CHANGED: case APP_CMD_WINDOW_RESIZED:
        if (g.glReady) { eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &g.W); eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &g.H); }
        break;
    default: break;
    }
}

// ============================================================================ frame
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

    // deferred character loading: show a loading frame first
    if (g.pendingLoad >= 0) {
        if (g.loadingFrames-- <= 0) {
            LoadCharacter(g.pendingLoad);
            if (g.afterLoad == Screen::Game) { StreamTerrain(g.pos, -1.f); ComputeEnv(g.tod); }
            g.pendingLoad = -1;
            g.screen = g.afterLoad;
            g.lastTime = Now();
            g.pose.world.clear();
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, g.W, g.H);
        glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        u.Text(u.W - 140 * u.S, u.H - 140 * u.S, 44 * u.S, "LOADING...", kGrey, 2);
        u.taps.clear();
        u.End();
        g.lookDX = g.lookDY = g.dragDX = 0;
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
    case Screen::Settings: {
        const bool inWorld = g.screen != Screen::Settings || g.settingsReturn == Screen::Pause;
        if (inWorld) {
            if (g.screen == Screen::Game) {
                UpdateGame(dt);
                g.saveTimer += dt;
                if (g.saveTimer > 10.0) { g.saveTimer = 0; SaveGame(); }
            } else if (g.pose.world.empty() && g.character && g.character->ok) {
                g.character->anim.Update(g.character->model, g.animState, 0.f, g.pose);
            }
            ComputeEnv(g.tod);
            View v; GameView(v);
            const M4 model = translate(g.pos) * rotY(g.yaw);
            RenderScene(v, model, g.pos + V3(0, 0.9f, 0), false, g.fpp);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, g.W, g.H);
            glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        }
        if (g.screen == Screen::Game) DrawHud(g);
        else if (g.screen == Screen::Pause) DrawPause(g);
        else DrawSettings(g);
        break;
    }
    }
    u.End();
    g.lookDX = g.lookDY = g.dragDX = 0;
}

void android_main(android_app* app)
{
    g.app = app;
    app->onAppCmd = OnCmd;
    app->onInputEvent = OnInput;
    g.dataDir = app->activity->internalDataPath ? app->activity->internalDataPath : ".";
    LoadSettings();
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
                SaveGame();
                FreeCharacter();
                FreeTerrain();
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
        Frame();
        if (!eglSwapBuffers(g.dpy, g.surf)) {
            if (eglGetError() == EGL_CONTEXT_LOST) ZERR("EGL context lost");
        }
        // software frame cap when v-sync is off
        if (!g.set.vsync && g.set.fps != 2) {
            const double target = g.set.fps == 0 ? 1.0 / 30.0 : 1.0 / 60.0;
            const double spent = Now() - t0;
            if (spent < target) usleep((useconds_t)((target - spent) * 1e6));
        }
    }
}
