// Renders Zumiez screens offscreen on a desktop (Mesa llvmpipe) to check UI, lighting and animation.
// g++ -std=c++17 -O2 -Itools/host -Isrc tools/host/harness.cpp src/character.cpp src/ui.cpp -lEGL -lGLESv2 -o zharness
#define android_main zumiez_android_main
#include "../../src/main.cpp"
#include <EGL/eglext.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static void Shot(const char* name)
{
    std::vector<uint8_t> px((size_t)g.W * g.H * 4), fl(px.size());
    glReadPixels(0, 0, g.W, g.H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < g.H; ++y) std::memcpy(&fl[(size_t)y * g.W * 4], &px[(size_t)(g.H - 1 - y) * g.W * 4], (size_t)g.W * 4);
    stbi_write_png(name, g.W, g.H, 4, fl.data(), g.W * 4);
    std::fprintf(stderr, "wrote %s\n", name);
}
static void Frames(int n, float dt) { for (int i = 0; i < n; ++i) { g.lastTime = Now() - dt; Frame(); } glFinish(); }

int main(int argc, char** argv)
{
    static AAssetManager am{ argc > 1 ? argv[1] : "assets" };
    static ANativeActivity act{ &am, "/tmp/zumiez_data" };
    static android_app app{ &act, nullptr, nullptr, nullptr, 0 };
    std::system("mkdir -p /tmp/zumiez_data && rm -f /tmp/zumiez_data/*");
    g.app = &app; g.dataDir = act.internalDataPath; g.focused = true;
    g.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(g.dpy, nullptr, nullptr)) { std::fprintf(stderr, "egl init failed\n"); return 1; }
    const EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE };
    EGLint n = 0; eglChooseConfig(g.dpy, ca, &g.cfg, 1, &n);
    if (!n) { std::fprintf(stderr, "no config\n"); return 1; }
    const EGLint pa[] = { EGL_WIDTH, 1600, EGL_HEIGHT, 720, EGL_NONE };
    g.surf = eglCreatePbufferSurface(g.dpy, g.cfg, pa);
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint cx[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    g.ctx = eglCreateContext(g.dpy, g.cfg, EGL_NO_CONTEXT, cx);
    eglMakeCurrent(g.dpy, g.surf, g.surf, g.ctx);
    g.W = 1600; g.H = 720; g.glReady = true;
    InitGL();
    const std::string only = argc > 2 ? argv[2] : "all";
    auto want = [&](const char* s) { return only == "all" || only.find(s) != std::string::npos; };

    g.fastLoad = only.find("loading") == std::string::npos;   // the 25 s world loading screen only in its own test
    Frames(1, 0.016f);
    if (want("menu")) { PointerDown(1, 300, 3500 * 0 + 590 * 720 / 1080.f + 20); Frames(1, 0.016f); Shot("/tmp/z_menu.png"); PointerUp(1, true); }
    if (want("settings")) {
        g.edit = g.set; g.settingsReturn = Screen::Menu; g.screen = Screen::Settings; Frames(1, 0.016f); Shot("/tmp/z_settings.png");
        g.settingsTab = 2; Frames(1, 0.016f); Shot("/tmp/z_settings_controls.png"); g.settingsTab = 0; g.screen = Screen::Menu;
    }
    if (want("select")) { g.selectIndex = 0; RequestCharacter(0, Screen::CharSelect); Frames(4, 0.016f); Frames(30, 0.033f); Shot("/tmp/z_select.png"); }
    if (want("face")) {
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        RequestCharacter(ci, Screen::CharSelect); Frames(4, 0.016f);
        g.character->anim.Update(g.character->model, g.animState, 0.016f, g.pose);
        const int hb = g.character->model.bone("head");
        const V3 hp(g.pose.world[hb](0, 3), g.pose.world[hb](1, 3), g.pose.world[hb](2, 3));
        for (int k = 0; k < 2; ++k) {
            View v; v.world = false; v.farZ = 50.f;
            v.proj = perspective(rad(22.f), (float)g.W / g.H, 0.02f, 50.f);
            const V3 c = hp + V3(0, 0.09f, 0.05f);
            v.eye = c + (k == 0 ? V3(0, 0.0f, 0.75f) : V3(0.5f, 0.05f, 0.55f));
            v.view = lookAt(v.eye, c, V3(0, 1, 0)); v.vp = v.proj * v.view;
            RenderScene(v, M4(), c, true); glFinish();
            Shot(k == 0 ? "/tmp/z_face.png" : "/tmp/z_face34.png");
        }
    }
    if (want("anim")) {   // studio strips: side + front views over one cycle, per pose kind (fast, no world)
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        const std::string kind = argc > 4 ? argv[4] : "run";
        g.selectIndex = ci; RequestCharacter(ci, Screen::CharSelect); Frames(3, 0.016f);
        AnimState& as = g.animState; as = AnimState(); as.seed = (float)ci;
        float sp = kind == "walk" ? 1.4f : kind == "run" ? 3.9f : kind == "climb" ? 0.6f : 0.f;
        if (kind == "tired") { as.exhausted = true; as.stamina = 0.05f; }
        if (kind == "climb") { as.climb = 1.f; as.slope = rad(50.f); as.holdItem = 3; g.heldPreview = IT_ICEAXE; }
        if (kind == "axe") { as.holdItem = 3; g.heldPreview = IT_ICEAXE; sp = 1.4f; }
        if (kind.rfind("hold", 0) == 0) { as.holdItem = kind == "hold2" ? 2 : 1; as.holdW = 1; g.heldPreview = kind == "hold2" ? IT_BEANS : IT_WATER; }
        if (kind == "apple") { as.holdItem = 1; as.holdW = 1; as.holdPalmUp = true; g.heldPreview = IT_APPLE; }
        if (kind == "eat") { as.holdPalmUp = true; as.holdItem = 1; as.holdW = 1; as.useT = 0.5f; g.heldPreview = IT_APPLE; }
        if (kind == "slope") { as.groundOfs[0] = 0.35f; as.groundOfs[1] = -0.30f; as.groundN[0] = as.groundN[1] = norm(V3(0, 1, -0.7f)); }
        float spd = 0; M4 mdl;
        if (kind == "swim" || kind == "tread") { as.swim = 1; spd = kind == "swim" ? 1.0f : 0.f;
            if (kind == "swim") mdl = translate(V3(0, 1.25f, 0)) * fromQ(qaxis(V3(1, 0, 0), rad(72.f))) * translate(V3(0, -1.25f, 0)); }
        as.swimSpd = spd;
        for (int i = 0; i < 90; ++i) { as.speed = sp; g.character->anim.Update(g.character->model, as, 0.033f, g.pose); }
        for (int view = 0; view < 3; ++view)
            for (int k = 0; k < 6; ++k) {
                for (int i = 0; i < 4; ++i) { as.speed = sp; g.character->anim.Update(g.character->model, as, 0.0333f * (sp > 0 ? 1.f : 3.f) / 1.f, g.pose); }
                View v; v.world = false; v.farZ = 50.f;
                v.proj = perspective(rad(30.f), 1600.f / 720.f, 0.1f, 50.f);
                v.eye = view == 0 ? V3(4.4f, 1.0f, 0.f) : view == 1 ? V3(0.6f, 1.2f, 4.4f) : V3(-1.2f, 1.4f, 1.6f);
                v.view = lookAt(v.eye, V3(0, 0.9f, 0), V3(0, 1, 0)); v.vp = v.proj * v.view;
                g.ui.Begin(1600, 720);
                RenderScene(v, mdl, V3(0, 0.9f, 0), true);
                g.ui.End(); glFinish();
                char nm[64]; std::snprintf(nm, sizeof nm, "/tmp/za_%s_%d_%d.png", kind.c_str(), view, k); Shot(nm);
            }
    }
    if (want("mapdump")) {   // heights over the map plus the continuation past its edges (for the preview image)
        const terrain::MapData& d = terrain::map();
        const float m = 5000.f, st = 30.f;
        const float x0 = d.x0 - m, z0 = d.z0 - m, x1 = d.x0 + (d.w - 1) * d.cell + m, z1 = d.z0 + (d.h - 1) * d.cell + m;
        const int W = (int)((x1 - x0) / st), H = (int)((z1 - z0) / st);
        FILE* f = std::fopen("/tmp/mapdump.bin", "wb");
        float hdr[6] = { (float)W, (float)H, x0, z0, st, 0 }; hdr[5] = 0; std::fwrite(hdr, 4, 6, f);
        std::vector<float> row(W);
        for (int j = 0; j < H; ++j) { for (int i = 0; i < W; ++i) row[i] = terrain::heightAt(x0 + i * st, z0 + j * st); std::fwrite(row.data(), 4, W, f); }
        std::fclose(f);
        std::fprintf(stderr, "map %dx%d cell %.0f origin %.0f %.0f; spawn h %.1f\n", d.w, d.h, d.cell, d.x0, d.z0, terrain::heightAt(0, 0));
    }
    if (want("sea")) {   // the new map: spawn, a beach, swimming
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        SpawnNew(ci); RequestCharacter(ci, Screen::Game); Frames(4, 0.016f);
        g.tod = 10.5f; Frames(6, 0.033f); Shot("/tmp/z_sea_spawn.png");
        // find the nearest shoreline from the spawn
        V3 best; float bd = 1e9f;
        for (int a = 0; a < 72; ++a) for (float r = 20; r < 3000; r += 10) {
            const float x = std::sin(a * 0.0873f) * r, z = std::cos(a * 0.0873f) * r;
            if (terrain::groundAt(x, z) < -0.2f) { if (r < bd) { bd = r; best = V3(x, 0, z); } break; }
        }
        std::fprintf(stderr, "shore at %.0f m (%.0f %.0f)\n", bd, best.x, best.z);
        const V3 dir = norm(V3(best.x, 0, best.z));
        // stand on the sand a few metres before the water, look out to sea
        V3 p = best - dir * 12.f;
        g.pos = V3(p.x, terrain::groundAt(p.x, p.z), p.z); g.yaw = std::atan2(dir.x, dir.z); g.camYaw = g.yaw; g.camPitch = rad(8.f);
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); BuildRadar(g.pos.x, g.pos.z);
        Frames(8, 0.033f); Shot("/tmp/z_sea_beach.png");
        g.camYaw = g.yaw + PI * 0.6f; Frames(4, 0.033f); Shot("/tmp/z_sea_beach2.png");
        g.camYaw = g.yaw; g.tod = 18.2f; Frames(4, 0.033f); Shot("/tmp/z_sea_sunset.png"); g.tod = 10.5f;
        // walk into the sea
        g.camYaw = g.yaw;
        g.joyX = 0; g.joyY = -0.7f;
        for (int i = 0; i < 300 && !g.swim; ++i) Frames(1, 0.033f);
        Frames(60, 0.033f);
        std::fprintf(stderr, "swim %d y %.2f ground %.2f temp %.2f stamina %.2f\n", g.swim, g.pos.y, terrain::groundAt(g.pos.x, g.pos.z), g.stats.temp, g.animState.stamina);
        Shot("/tmp/z_sea_wade.png");
        { const V3 q = best + dir * 45.f; g.pos = V3(q.x, terrain::groundAt(q.x, q.z), q.z); }
        Frames(40, 0.033f);
        std::fprintf(stderr, "swim %d y %.2f ground %.2f\n", g.swim, g.pos.y, terrain::groundAt(g.pos.x, g.pos.z));
        g.camYaw = g.yaw + 2.4f; g.camPitch = rad(12.f); Frames(6, 0.033f); Shot("/tmp/z_sea_swim.png");
        g.joyY = 0; Frames(40, 0.033f); Shot("/tmp/z_sea_tread.png");
        g.screen = Screen::Pause; g.pauseSel = 0; Frames(10, 0.033f); Shot("/tmp/z_pause_re4.png");
        g.pauseSel = 2; Frames(2, 0.033f); Shot("/tmp/z_pause_re4b.png");
    }
    if (want("under")) {   // diving: under the sea, looking around and up at the surface
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        V3 best; float bd = 1e9f;
        for (int a = 0; a < 72; ++a) for (float r = 20; r < 3000; r += 10) {
            const float x = std::sin(a * 0.0873f) * r, z = std::cos(a * 0.0873f) * r;
            if (terrain::groundAt(x, z) < -0.2f) { if (r < bd) { bd = r; best = V3(x, 0, z); } break; }
        }
        const V3 dir = norm(V3(best.x, 0, best.z));
        V3 q = best + dir * 70.f;
        for (int i = 0; i < 40 && terrain::groundAt(q.x, q.z) > -9.f; ++i) q = q + dir * 10.f;
        g.pos = V3(q.x, -1.3f, q.z); g.yaw = std::atan2(dir.x, dir.z); g.swim = true; g.tod = 11.f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); BuildRadar(g.pos.x, g.pos.z);
        Frames(6, 0.033f);
        g.dive = true; g.diveY = -5.f; g.pos.y = -5.f; g.breath = 0.7f;
        std::fprintf(stderr, "under at %.0f %.0f ground %.1f\n", q.x, q.z, terrain::groundAt(q.x, q.z));
        g.camYaw = g.yaw + 0.8f; g.camPitch = rad(-2.f); g.camDist = 4.f; Frames(8, 0.033f); Shot("/tmp/z_under.png");
        g.camPitch = rad(-35.f); Frames(4, 0.033f); Shot("/tmp/z_under_up.png");
        g.camPitch = rad(25.f); Frames(4, 0.033f); Shot("/tmp/z_under_down.png");
    }
    if (want("hud")) {
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        SpawnNew(ci); RequestCharacter(ci, Screen::Game); Frames(4, 0.016f);
        const double t0 = Now(); Frames(10, 0.033f); std::fprintf(stderr, "10 frames %.2fs, grass tiles %zu\n", Now() - t0, g.grassTiles.size());
        g.stats.hydration = 0.33f; g.stats.food = 0.62f; g.stats.blood = 0.9f; g.stats.health = 0.15f; g.stats.energy = 0.8f;
        g.hotSel = 1; Frames(2, 0.033f); Shot("/tmp/z_hud.png");
        LayoutHud(); g.ui.taps.push_back({ g.hudHot[1].x + 10, g.hudHot[1].y + 10, false }); Frames(20, 0.033f);
        std::fprintf(stderr, "held %d\n", g.held); Shot("/tmp/z_hud_hold.png");
        g.fpp = true; Frames(10, 0.033f); Shot("/tmp/z_hud_hold_fpp.png"); g.fpp = false;
        LayoutHud(); g.ui.taps.push_back({ g.hudHot[1].x + 10, g.hudHot[1].y + 10, false }); Frames(4, 0.033f);
        std::fprintf(stderr, "held after 2nd tap %d\n", g.held);
        // grass close-up: low camera
        g.camPitch = rad(-4.f); g.tod = 9.f; Frames(4, 0.033f); Shot("/tmp/z_grass.png");
        // sunrise rays: look toward the rising sun (east = +X)
        g.tod = 6.6f; ComputeEnv(g.tod); g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) + 0.25f; g.camPitch = rad(-6.f); Frames(4, 0.033f); Shot("/tmp/z_sunrise.png");
        g.tod = 17.7f; ComputeEnv(g.tod); g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) - 0.2f; Frames(4, 0.033f); Shot("/tmp/z_sunset_rays.png");
        g.tod = 10.f; g.camPitch = rad(10.f);
        // inventory
        LayoutHud(); g.ui.taps.push_back({ g.hudHot[kHotbar].x + 10, g.hudHot[kHotbar].y + 10, false }); Frames(2, 0.033f);
        std::fprintf(stderr, "screen inventory %d\n", (int)(g.screen == Screen::Inventory));
        g.invSel = 1; Frames(20, 0.033f); Shot("/tmp/z_inventory.png");
        g.screen = Screen::Game; g.stats.health = 0; Frames(3, 0.033f); Shot("/tmp/z_dead.png");
        g.screen = Screen::Settings; g.edit = g.set; g.settingsReturn = Screen::Pause; g.settingsTab = 0; Frames(1, 0.033f); Shot("/tmp/z_settings_gfx.png");
        g.settingsTab = 3; Frames(1, 0.033f); Shot("/tmp/z_settings_gameplay.png");
    }
    if (want("sky")) {   // volumetric clouds + night sky
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats();
        struct S { float tod, pitch, yawOff; int q; const char* f; } shots[] = {
            { 12.f, -30.f, 0.f, 2, "/tmp/z_clouds_noon.png" }, { 10.f, -8.f, 1.f, 2, "/tmp/z_clouds_horizon.png" },
            { 17.6f, -10.f, -0.3f, 2, "/tmp/z_clouds_sunset.png" }, { 12.f, -30.f, 0.f, 1, "/tmp/z_clouds_low.png" },
            { 23.5f, -40.f, 0.f, 2, "/tmp/z_stars.png" }, { 1.5f, -12.f, 2.f, 2, "/tmp/z_stars_horizon.png" } };
        for (const S& s : shots) {
            g.set.clouds = s.q; g.tod = s.tod; ComputeEnv(g.tod);
            g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) + s.yawOff; g.camPitch = rad(s.pitch);
            const double t0 = Now(); Frames(3, 0.033f); std::fprintf(stderr, "%s %.2fs/3f\n", s.f, Now() - t0); Shot(s.f);
        }
    }
    if (want("bgshot")) {   // background for the loading screen
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.fpp = true; g.set.clouds = 2; g.screen = Screen::Game; g.loading = false;
        float best = -1e9f; V3 bp;
        for (int z = -1200; z <= 1200; z += 40) for (int x = -1200; x <= 1200; x += 40) { float h = terrain::groundAt((float)x, (float)z); if (h > best) { best = h; bp = V3((float)x, h, (float)z); } }
        const float ts[] = { 6.4f, 17.9f, 19.0f };
        for (int k = 0; k < 3; ++k) {
            g.tod = ts[k]; ComputeEnv(g.tod);
            const V3 dlt = bp - g.pos; g.camYaw = std::atan2(dlt.x, dlt.z); g.camPitch = rad(-4.f);
            Frames(8, 0.033f); char f[64]; std::snprintf(f, sizeof f, "/tmp/z_bg%d.png", k); Shot(f);
        }
        g.hideHud = false; g.fpp = false;
    }
    if (want("stripes")) {   // top-down ground check (old screenshot: dashed grid lines on the grass)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.camPitch = rad(62.f); g.camDist = 6.f;
        const float ts[] = { 12.f, 17.5f, 19.2f, 23.f };
        const char* mode = argc > 3 ? argv[3] : "";
        if (std::strchr(mode, 'S')) g.set.shadows = 0;
        if (std::strchr(mode, 'G')) g.set.grassQ = 0;
        if (std::strchr(mode, 'H')) { g.camPitch = rad(85.f); g.camDist = 14.f; }
        StreamGrass(g.pos, -1.f);
        for (int k = 0; k < 4; ++k) {
            g.tod = ts[k]; ComputeEnv(g.tod); Frames(6, 0.033f);
            char f[64]; std::snprintf(f, sizeof f, "/tmp/z_str%d.png", k); Shot(f);
        }
        g.hideHud = false;
    }
    if (want("loading")) {
        SpawnNew(0); RequestCharacter(0, Screen::Game, true);
        Frames(30, 0.1f); Shot("/tmp/z_loading_a.png");
        Frames(80, 0.1f); Shot("/tmp/z_loading_b.png");      // 11 s: second tip
        Frames(100, 0.1f); std::fprintf(stderr, "loading t=%.1f screen game %d\n", g.loadT, (int)(g.screen == Screen::Game));
        Frames(50, 0.1f); std::fprintf(stderr, "after 26 s: loading %d screen game %d\n", (int)g.loading, (int)(g.screen == Screen::Game));
    }
    if (want("weather")) {
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.set.dayLen = 3;
        g.tod = 10.f; g.wx.hours = 24.0 + 10.0; g.wx.rolledDay = 1; g.wx.rainStart = g.wx.hours - 2; g.wx.rainEnd = g.wx.hours + 3;
        g.wx.rain = 1; g.wx.wet = 1; g.wx.puddle = 1;
        g.camPitch = rad(22.f); Frames(20, 0.033f); Shot("/tmp/z_rain.png");
        g.camPitch = rad(-8.f); Frames(5, 0.033f); Shot("/tmp/z_rain_sky.png");
        g.wx.rainEnd = g.wx.hours - 0.8; g.wx.rain = 0; g.wx.puddle = 0.75f; g.wx.wet = 0.6f; g.wx.sinceRain = 0.8f;
        g.tod = 11.f; g.wx.hours = 24.0 + 11.0; g.camPitch = rad(20.f); Frames(90, 0.033f); Shot("/tmp/z_drying.png");
        g.tod = 15.5f; g.wx.hours = 24.0 + 15.5; g.wx.puddle = 0.f; g.wx.wet = 0; g.wx.sinceRain = 9.f; g.wx.rainEnd = g.wx.hours - 5;
        g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z); g.camPitch = rad(-12.f); Frames(10, 0.033f); Shot("/tmp/z_flare.png");
    }
    if (want("fall")) {   // ragdoll: drop the character on a steep face and follow the tumble
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.tod = 11.f; ComputeEnv(g.tod);
        V3 best; float bs = 0;
        for (int z = -60; z <= 60; ++z) for (int x = -60; x <= 60; ++x) {
            const float px = x * 12.f, pz = z * 12.f; const V3 N = terrain::normalAt(px, pz);
            if (N.y < std::cos(rad(52.f)) && N.y > bs) { bs = N.y; best = V3(px, 0, pz); }
        }
        g.pos = V3(best.x, terrain::groundAt(best.x, best.z), best.z);
        std::fprintf(stderr, "steep spot %.0f %.0f slope %.1f deg\n", best.x, best.z, std::acos(bs) * 180 / PI);
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f);
        g.camPitch = rad(15.f); Frames(3, 0.033f);
        StartFall("TEST");
        for (int k = 0; k < 6; ++k) {
            Frames(k == 0 ? 8 : 15, 0.033f);
            std::fprintf(stderr, "t%d fall %d c %.1f %.1f %.1f v %.1f health %.2f\n", k, (int)g.fall.on, g.fall.c.x, g.fall.c.y, g.fall.c.z, len(g.fall.vel), g.stats.health);
            char f[64]; std::snprintf(f, sizeof f, "/tmp/z_fall%d.png", k); Shot(f);
        }
        for (int k = 0; k < 900 && g.fall.on; ++k) { Frames(1, 0.033f); if (k % 60 == 0) std::fprintf(stderr, "  k%d c %.1f %.1f %.1f v %.2f still %.2f up %.2f\n", k, g.fall.c.x, g.fall.c.y, g.fall.c.z, len(g.fall.vel), g.fall.stillT, g.fall.upT); }
        std::fprintf(stderr, "end fall %d dead %d health %.2f drop %.1f\n", (int)g.fall.on, (int)g.dead, g.stats.health, g.fall.startY - g.pos.y);
        Shot("/tmp/z_fall_end.png");
        g.hideHud = false;
    }
    if (want("flare")) {   // texture lens flare, sun off-centre (afternoon and low evening sun)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0;
        const float ts[] = { 15.5f, 17.6f };
        for (int k = 0; k < 2; ++k) {
            g.tod = ts[k]; g.wx.hours = 24.0 + ts[k]; ComputeEnv(g.tod);
            g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) + 0.35f; g.camPitch = -std::asin(g.env.sun.y) * 0.8f;
            Frames(10, 0.033f); char f[64]; std::snprintf(f, sizeof f, "/tmp/z_flare%d.png", k); Shot(f);
        }
        g.hideHud = false;
    }
    if (want("game")) {
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        SpawnNew(ci); RequestCharacter(ci, Screen::Game); Frames(4, 0.016f);
        Frames(30, 0.033f); Shot("/tmp/z_game_idle.png");
        // joystick: push forward-left, then fully forward (run)
        float bx, by; JoyDefault(bx, by);
        PointerDown(7, bx, by); PointerMove(7, bx, by - JoyRadius() * 0.6f);
        Frames(50, 0.033f); Shot("/tmp/z_game_walk.png");
        PointerMove(7, bx, by - JoyRadius());
        Frames(40, 0.033f); Shot("/tmp/z_game_run.png");
        // look around: drag on the right side while running to the side
        PointerMove(7, bx + JoyRadius(), by);
        PointerDown(8, 1200, 300); for (int i = 0; i < 10; ++i) { PointerMove(8, 1200 - i * 20.f, 300 + i * 2.f); Frames(1, 0.033f); }
        PointerUp(8, false); Frames(10, 0.033f); Shot("/tmp/z_game_look.png");
        // keep running until out of breath
        PointerMove(7, bx, by - JoyRadius()); Frames(330, 0.033f);
        std::fprintf(stderr, "stamina %.2f exhausted %d mood %s\n", g.animState.stamina, (int)g.animState.exhausted, MoodName(g.animState.mood));
        PointerUp(7, false); Frames(40, 0.033f); Shot("/tmp/z_game_tired.png");
        g.animState.stamina = 1; g.animState.exhausted = false;
        // first person
        LayoutHud(); g.ui.taps.push_back({ g.hudCam.x + 10, g.hudCam.y + 10, false }); Frames(2, 0.033f);
        std::fprintf(stderr, "fpp %d\n", (int)g.fpp);
        Frames(20, 0.033f); Shot("/tmp/z_game_fpp.png");
        PointerDown(9, bx, by); PointerMove(9, bx, by - JoyRadius() * 0.6f); Frames(30, 0.033f); PointerUp(9, false);
        g.camPitch = rad(50.f); Frames(3, 0.033f); Shot("/tmp/z_game_fpp_down.png"); g.camPitch = rad(10.f);
        LayoutHud(); g.ui.taps.push_back({ g.hudCam.x + 10, g.hudCam.y + 10, false }); Frames(2, 0.033f);
        // mountain slope (find the highest ground nearby)
        { float best = -1e9f; V3 bp;
          for (int z = -1500; z <= 1500; z += 25) for (int x = -1500; x <= 1500; x += 25) { float hgt = terrain::groundAt((float)x, (float)z); if (hgt > best && hgt < 140) { best = hgt; bp = V3((float)x, hgt, (float)z); } }
          std::fprintf(stderr, "mountain at %.0f %.0f h %.0f\n", bp.x, bp.z, best);
          g.pos = bp + V3(12, 0, 0); g.tod = 16.5f; StreamTerrain(g.pos, -1.f); g.camYaw = 1.2f;
          PointerDown(9, bx, by); PointerMove(9, bx, by - JoyRadius() * 0.6f); Frames(40, 0.033f); PointerUp(9, false);
          Frames(30, 0.033f); Shot("/tmp/z_game_mountain.png"); }
        g.pos = V3(0, terrain::groundAt(0, 0), 0); StreamTerrain(g.pos, -1.f);
        g.tod = 18.4f; Frames(20, 0.033f); Shot("/tmp/z_game_sunset.png");
        g.tod = 23.0f; Frames(60, 0.033f); Shot("/tmp/z_game_night.png");
        std::fprintf(stderr, "night mood %s\n", MoodName(g.animState.mood));
        g.tod = 12.f; g.camPitch = rad(-25.f); Frames(5, 0.033f); Shot("/tmp/z_game_sky.png"); g.camPitch = rad(10.f);
        g.screen = Screen::Pause; Frames(1, 0.033f); Shot("/tmp/z_pause.png");
    }
    return 0;
}
