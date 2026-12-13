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
        if (kind == "climb") { as.climb = 1.f; as.axeTrac = 1.f; as.slope = rad(50.f); as.holdItem = 3; g.heldPreview = IT_ICEAXE; }
        if (kind == "cane") { as.climb = 1.f; as.axeTrac = 0.f; as.slope = rad(34.f); as.holdItem = 3; g.heldPreview = IT_ICEAXE; sp = 0.9f; }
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
    if (want("pack125")) {   // 0.12.5: the backpack on every character: back, 3/4 back, side, front; idle / walk / run
        const int c0 = argc > 3 ? std::atoi(argv[3]) : 0, c1 = argc > 3 ? c0 + 1 : 4;
        for (int ci = c0; ci < c1; ++ci) {
            g.selectIndex = ci; RequestCharacter(ci, Screen::CharSelect); Frames(3, 0.016f);
            g.hotbar[4] = { IT_ICEAXE, 1 };
            const float H = g.character->model.height;
            for (int kind = 0; kind < 3; ++kind) {
                AnimState& as = g.animState; as = AnimState(); as.seed = (float)ci;
                const float sp = kind == 0 ? 0.f : kind == 1 ? 1.4f : 3.9f;
                for (int i = 0; i < 60 + kind * 7; ++i) { as.speed = sp; g.character->anim.Update(g.character->model, as, 0.033f, g.pose); }
                const int nv = kind == 0 ? 5 : 2;
                for (int view = 0; view < nv; ++view) {
                    View v; v.world = false; v.farZ = 50.f;
                    v.proj = perspective(rad(kind == 0 && view == 4 ? 14.f : 24.f), 1600.f / 720.f, 0.05f, 50.f);
                    const V3 at(0, H * (kind == 0 && view == 4 ? 0.72f : 0.62f), 0);
                    const float d = H * 1.55f;
                    const V3 dirs[5] = { V3(0, 0.15f, -1), V3(0.75f, 0.2f, -0.7f), V3(1, 0.1f, 0), V3(-0.45f, 0.15f, 1), V3(-0.8f, 0.25f, -0.6f) };
                    v.eye = at + norm(dirs[kind == 0 ? view : view == 0 ? 2 : 1]) * d;
                    v.view = lookAt(v.eye, at, V3(0, 1, 0)); v.vp = v.proj * v.view;
                    g.ui.Begin(1600, 720);
                    RenderScene(v, M4(), at, true);
                    g.ui.End(); glFinish();
                    char nm[64]; std::snprintf(nm, sizeof nm, "/tmp/zp_%d_%d_%d.png", ci, kind, view); Shot(nm);
                }
            }
        }
    }
    if (want("profile")) {   // shore profiles: heights from the open sea toward land along several rays
        for (int a = 0; a < 90; a += 9) { V3 best; bool got = false;
            for (float r = 200; r < 12000; r += 40) { const float x = 4500.f + std::sin(a * 0.0698f) * r, z = std::cos(a * 0.0698f) * r;
                if (terrain::heightAt(x, z) < -6.f) { best = V3(x, 0, z); got = true; break; } }
            if (!got) continue;
            V3 dir = norm(V3(4500.f - best.x, 0, -best.z)), p = best;
            for (int k = 0; k < 3000 && terrain::groundAt(p.x, p.z) < -2.f; ++k) p = p + dir * 1.f;
            std::fprintf(stderr, "a%d:", a); for (int k = 0; k < 40; ++k) { V3 q = p + dir * (k * 2.f); std::fprintf(stderr, " %.1f", terrain::groundAt(q.x, q.z)); } std::fprintf(stderr, "\n"); }
        return 0;
    }
    if (want("mapdump")) {   // heights over the map plus the continuation past its edges (for the preview image)
        const terrain::MapData& d = terrain::map();
        const float m = 10000.f, st = 40.f;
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
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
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
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        Frames(6, 0.033f);
        g.dive = true; g.diveY = -5.f; g.pos.y = -5.f; g.breath = 0.7f;
        std::fprintf(stderr, "under at %.0f %.0f ground %.1f\n", q.x, q.z, terrain::groundAt(q.x, q.z));
        g.camYaw = g.yaw + 0.8f; g.camPitch = rad(-2.f); g.camDist = 4.f; Frames(8, 0.033f); Shot("/tmp/z_under.png");
        g.camPitch = rad(-35.f); Frames(4, 0.033f); Shot("/tmp/z_under_up.png");
        g.camPitch = rad(25.f); Frames(4, 0.033f); Shot("/tmp/z_under_down.png");
        {   // 0.12.1: look toward the sun from under the surface (the sun disk through Snell's window)
            g.tod = 7.6f; Frames(4, 0.033f);
            const V3 s = g.env.sun; const float hx = s.x / 1.33f, hz = s.z / 1.33f, ly = std::sqrt(std::max(0.05f, 1.f - hx * hx - hz * hz));
            g.camYaw = std::atan2(-s.x, -s.z); g.camPitch = -std::min(rad(66.f), std::asin(ly) * 0.9f);   // toward the refracted sun
            std::fprintf(stderr, "sun y %.2f refracted elev %.0f deg\n", s.y, std::asin(ly) * 57.3f);
            Frames(6, 0.033f); Shot("/tmp/z_under_sun.png");
            g.camYaw += PI; Frames(4, 0.033f); Shot("/tmp/z_under_sun2.png");
        }
    }
    if (want("yr126")) {   // 0.12.6: the four seasons (grass, trees, bushes, sky), the compass strip, shadows under cloud
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.set.clouds = std::max(g.set.clouds, 2);
        // a spot near the spawn with trees around (most forest within 60 m)
        const V3 sp = g.pos; V3 best = sp; float bf = -1;
        for (int j = -12; j <= 12; ++j) for (int i = -12; i <= 12; ++i) {
            const float x = sp.x + i * 25.f, z = sp.z + j * 25.f, h0 = terrain::heightAt(x, z);
            if (h0 < 4.f || h0 > 30.f) continue;
            float h; const float sl = scatter::SlopeAt(x, z, h0, h);
            if (sl > 0.15f || scatter::ForestAt(x, z, h, sl) > 0.35f) continue;   // a clearing / edge
            float f = 0; for (int q = 0; q < 12; ++q) { const float a = q * 0.5236f; float hh; const float xx = x + std::sin(a) * 40.f, zz = z + std::cos(a) * 40.f; const float s2 = scatter::SlopeAt(xx, zz, terrain::heightAt(xx, zz), hh); f += scatter::ForestAt(xx, zz, hh, s2); }
            if (f > bf) { bf = f; best = V3(x, 0, z); }
        }
        if (argc > 4) best = V3((float)std::atof(argv[3]), 0, (float)std::atof(argv[4]));
        g.pos = V3(best.x, terrain::groundAt(best.x, best.z), best.z);
        std::fprintf(stderr, "season126 at %.0f %.0f forest %.2f\n", best.x, best.z, bf);
        g.tod = 10.5f; g.yaw = 0.3f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        char nm[64];
        for (int se = 0; se < 4; ++se) {
            g_seasonOverride = se; g_covOverride = se == 2 ? 0.72f : 0.35f;
            UpdateWeather(1.f);
            for (int v = 0; v < 3; ++v) {
                g.camYaw = g.yaw + v * 2.1f; g.camPitch = rad(v == 2 ? -4.f : -10.f); g.camDist = 3.4f;
                Frames(8, 0.033f);
                std::snprintf(nm, sizeof nm, "/tmp/z_season_%d_%d.png", se, v); Shot(nm);
            }
        }
        g_seasonOverride = -1; g_covOverride = -1.f;
    }
    if (want("grass127")) {   // 0.12.7: photo grass cards in a meadow: close, medium and wide views, summer / autumn / spring / winter
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.set.grassQ = argc > 5 ? std::atoi(argv[5]) : 3;
        const V3 sp = g.pos; V3 best = sp; float bs = 1e9f;
        for (int j = -10; j <= 10; ++j) for (int i = -10; i <= 10; ++i) {
            const float x = sp.x + i * 20.f, z = sp.z + j * 20.f, h0 = terrain::heightAt(x, z);
            if (h0 < 6.f || h0 > 40.f) continue;
            float h; const float sl = scatter::SlopeAt(x, z, h0, h);
            if (sl > 0.08f || scatter::ForestAt(x, z, h, sl) > 0.15f) continue;
            const float sc = std::fabs(x - sp.x) + std::fabs(z - sp.z);
            if (sc < bs) { bs = sc; best = V3(x, 0, z); }
        }
        if (argc > 4) best = V3((float)std::atof(argv[3]), 0, (float)std::atof(argv[4]));
        g.pos = V3(best.x, terrain::groundAt(best.x, best.z), best.z);
        std::fprintf(stderr, "grass127 at %.0f %.0f\n", best.x, best.z);
        g.tod = 10.f; g.yaw = 0.8f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        std::fprintf(stderr, "grass tiles %zu\n", g.grassTiles.size());
        char nm[64];
        for (int se : { 1, 2, 0, 3 }) {
            g_seasonOverride = se; g_covOverride = 0.3f; UpdateWeather(1.f);
            for (int v = 0; v < (se == 1 ? 3 : 1); ++v) {
                g.camYaw = g.yaw + v * 1.9f; g.camPitch = rad(v == 0 ? -3.f : v == 1 ? -12.f : -25.f); g.camDist = v == 0 ? 2.6f : 3.6f;
                Frames(8, 0.033f);
                std::snprintf(nm, sizeof nm, "/tmp/z_grass_%d_%d.png", se, v); Shot(nm);
            }
        }
        g_seasonOverride = -1; g_covOverride = -1.f;
    }
    if (want("fxpost128")) {   // 0.12.8: the same views with every shader FX preset (assets/Shaders), plus the grass spread
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.set.grassQ = 3; g.tod = 10.f; g.yaw = 0.8f;
        g_seasonOverride = 1; g_covOverride = 0.3f; UpdateWeather(1.f);
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        char nm[64];
        for (int v = 0; v < 2; ++v)
            for (int pr = 0; pr <= 3; ++pr) {
                g.set.fxPreset = pr; g.set.fxMix = 1.f;
                g.camYaw = g.yaw + v * 2.4f; g.camPitch = rad(v == 0 ? -6.f : -16.f); g.camDist = 3.6f;
                Frames(6, 0.033f);
                std::snprintf(nm, sizeof nm, "/tmp/z_fx_%d_%d.png", v, pr); Shot(nm);
            }
        g_seasonOverride = -1; g_covOverride = -1.f;
    }
    if (want("flower127")) {   // 0.12.7: close look at each photo flower kind, summer
        scatter::keepFlowerCpu = true;
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.tod = 10.5f; g_seasonOverride = 1; g_covOverride = 0.3f; UpdateWeather(1.f);
        StreamTerrain(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
        char nm[64];
        for (int k = scatter::FL_POPPY; k <= scatter::FL_HAREBELL; ++k) {
            V3 found; bool ok = false; float bd = 1e18f;
            for (auto& kv : scatter::layers[scatter::L_FLOWER].tiles) {
                const scatter::Tile& t = kv.second;
                for (int j = t.first[k]; j < t.first[k] + t.count[k] && j < (int)t.cpu.size(); ++j) {
                    const scatter::Inst& i = t.cpu[j];
                    const float d = (i.a[0] - g.pos.x) * (i.a[0] - g.pos.x) + (i.a[2] - g.pos.z) * (i.a[2] - g.pos.z);
                    if (d < bd) { bd = d; found = V3(i.a[0], 0, i.a[2]); ok = true; }
                }
            }
            if (!ok) { std::fprintf(stderr, "flower %d: none\n", k); continue; }
            g.pos = V3(found.x - 1.3f, terrain::groundAt(found.x - 1.3f, found.z), found.z); g.yaw = PI * 0.5f;
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
            g.fpp = true; g.camYaw = PI * 0.5f; g.camPitch = rad(32.f); Frames(5, 0.033f);
            std::snprintf(nm, sizeof nm, "/tmp/z_flower_%d.png", k - scatter::FL_POPPY); Shot(nm);
        }
        g_seasonOverride = -1; g_covOverride = -1.f;
    }
    if (want("bush126")) {   // 0.12.6: close look at the nearest bushes and tree variants, summer and autumn
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.tod = 10.5f; StreamTerrain(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
        char nm[64];
        for (int k : { (int)scatter::BUSH, (int)scatter::BUSH2, (int)scatter::JUNIPER, (int)scatter::OAK2, (int)scatter::LINDEN }) {
            const scatter::Inst* bi = nullptr; float bd = 1e18f;
            for (auto& kv : scatter::layers[scatter::L_TREE].tiles) for (const scatter::Inst& i : kv.second.cpu)
                if ((int)i.b[3] == k) { const float d = (i.a[0] - g.pos.x) * (i.a[0] - g.pos.x) + (i.a[2] - g.pos.z) * (i.a[2] - g.pos.z); if (d < bd) { bd = d; bi = &i; } }
            if (!bi) { std::fprintf(stderr, "kind %d: none\n", k); continue; }
            const float far = k == scatter::OAK2 || k == scatter::LINDEN ? 14.f : 5.f;
            const V3 c(bi->a[0], bi->a[1], bi->a[2]);
            g.pos = V3(c.x - far, terrain::groundAt(c.x - far, c.z), c.z); g.yaw = PI * 0.5f;
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
            for (int se : { 1, 2, 3 }) {
                g_seasonOverride = se; UpdateWeather(1.f);
                g.camYaw = PI * 0.5f + 0.35f; g.camPitch = rad(k == scatter::OAK2 || k == scatter::LINDEN ? -16.f : -6.f); g.camDist = 3.f; Frames(6, 0.033f);
                std::snprintf(nm, sizeof nm, "/tmp/z_bush_%d_%d.png", k, se); Shot(nm);
            }
        }
        g_seasonOverride = -1;
    }
    if (want("packw125")) {   // 0.12.5: the backpack in the world (sun, shadows), third person around the player, first person
        const int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        SpawnNew(ci); RequestCharacter(ci, Screen::Game); Frames(4, 0.016f);
        g.tod = 9.5f; g.yaw = 0.6f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        Frames(8, 0.033f);
        const float yaws[4] = { 0.f, 0.9f, 2.2f, PI };
        char nm[64];
        for (int a = 0; a < 4; ++a) { g.camYaw = g.yaw + yaws[a]; g.camPitch = rad(-14.f); g.camDist = 3.2f; Frames(6, 0.033f);
            std::snprintf(nm, sizeof nm, "/tmp/z_packw_%d_%d.png", ci, a); Shot(nm); }
        g.fpp = true; g.camYaw = g.yaw; g.camPitch = rad(-70.f); Frames(6, 0.033f);
        std::snprintf(nm, sizeof nm, "/tmp/z_packw_%d_fpp.png", ci); Shot(nm);
        g.fpp = false;
    }
    if (want("shore123")) {   // 0.12.3: just under the surface near the shore, looking at the land and up at the sky
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        V3 best; float bd = 1e9f;
        for (int a = 0; a < 72; ++a) for (float r = 20; r < 3000; r += 10) {
            const float x = std::sin(a * 0.0873f) * r, z = std::cos(a * 0.0873f) * r;
            if (terrain::groundAt(x, z) < -0.2f) { if (r < bd) { bd = r; best = V3(x, 0, z); } break; }
        }
        const V3 dir = norm(V3(best.x, 0, best.z));
        V3 q = best + dir * 25.f;
        for (int i = 0; i < 40 && terrain::groundAt(q.x, q.z) > -4.f; ++i) q = q + dir * 5.f;
        g.pos = V3(q.x, -1.3f, q.z); g.yaw = std::atan2(dir.x, dir.z); g.swim = true; g.tod = 8.7f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        Frames(6, 0.033f);
        g.dive = true; g.diveY = -2.f; g.pos.y = -2.f; g.breath = 0.5f;
        std::fprintf(stderr, "shore123 at %.0f %.0f ground %.1f\n", q.x, q.z, terrain::groundAt(q.x, q.z));
        const float land = std::atan2(-dir.x, -dir.z);
        const float yaws[3] = { land, land + 1.2f, land + PI };
        const float pitches[3] = { rad(-10.f), rad(-40.f), rad(-66.f) };
        char nm[64];
        for (int a = 0; a < 3; ++a) for (int b = 0; b < 3; ++b) {
            g.camYaw = yaws[a]; g.camPitch = pitches[b]; g.camDist = 4.f; Frames(6, 0.033f);
            std::snprintf(nm, sizeof nm, "/tmp/z_shore_%d%d.png", a, b); Shot(nm);
        }
    }
    if (want("lake123")) {   // 0.12.3: the inland pond near the spawn (calm, mirror-like) vs. the open sea (waves)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.set.clouds = std::max(g.set.clouds, 2); g.set.ssr = std::max(g.set.ssr, 1); g.tod = 9.5f;
        gaud::g_beachT = 1.9f;   // the top of a wave run-up: any swash on the pond shore would show now
        Frames(4, 0.033f);
        const V3 sp = g.pos;
        float bd = 1e9f; int bi = -1, bj = -1;
        for (int j = 0; j < g_lakeH; ++j) for (int i = 0; i < g_lakeW; ++i) if (g_lake[(size_t)j * g_lakeW + i]) {
            const float x = g_lakeX0 + i * g_lakeCell, z = g_lakeZ0 + j * g_lakeCell;
            const float d = (x - sp.x) * (x - sp.x) + (z - sp.z) * (z - sp.z);
            if (d < bd) { bd = d; bi = i; bj = j; }
        }
        std::fprintf(stderr, "spawn %.0f %.0f, nearest lake cell %d %d at %.0f m\n", sp.x, sp.z, bi, bj, std::sqrt(bd));
        if (bi >= 0) {
            // the lake's centre: average the connected cells around the nearest one
            float cx = 0, cz = 0; int n = 0;
            for (int j = std::max(0, bj - 60); j < std::min(g_lakeH, bj + 60); ++j) for (int i = std::max(0, bi - 60); i < std::min(g_lakeW, bi + 60); ++i)
                if (g_lake[(size_t)j * g_lakeW + i]) { cx += g_lakeX0 + i * g_lakeCell; cz += g_lakeZ0 + j * g_lakeCell; ++n; }
            cx /= n; cz /= n;
            std::fprintf(stderr, "lake centre %.0f %.0f (%d cells)\n", cx, cz, n);
            // stand on dry ground a few metres from the water, facing the lake (with the sun behind the lake if possible)
            for (int a = 0; a < 2; ++a) {
                const float an = a * 2.4f;
                V3 q(cx, 0, cz); const V3 dir(std::cos(an), 0, std::sin(an));
                for (int k = 0; k < 200 && terrain::groundAt(q.x, q.z) < 0.4f; ++k) q = q + dir * 1.f;
                q = q + dir * 3.f;
                g.pos = V3(q.x, terrain::groundAt(q.x, q.z), q.z); g.swim = false; g.dive = false;
                g.yaw = std::atan2(-dir.x, -dir.z); g.camYaw = g.yaw; g.camPitch = rad(14.f); g.camDist = 4.f;
                StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
                Frames(10, 0.033f);
                char nm[64]; std::snprintf(nm, sizeof nm, "/tmp/z_lake_%d.png", a); Shot(nm);
            }
        }
        {   // the open sea from a beach, for comparison
            V3 best; float bd2 = 1e9f;
            for (int a = 0; a < 72; ++a) for (float r = 20; r < 3000; r += 10) {
                const float x = std::sin(a * 0.0873f) * r, z = std::cos(a * 0.0873f) * r;
                if (terrain::groundAt(x, z) < -0.2f && !LakeAt(x, z)) { if (r < bd2) { bd2 = r; best = V3(x, 0, z); } break; }
            }
            const V3 dir = norm(V3(best.x, 0, best.z));
            V3 q = best - dir * 6.f;
            g.pos = V3(q.x, terrain::groundAt(q.x, q.z), q.z); g.yaw = std::atan2(dir.x, dir.z); g.camYaw = g.yaw; g.camPitch = rad(12.f);
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
            Frames(10, 0.033f); Shot("/tmp/z_lake_sea.png");
            g.tod = 7.4f; Frames(4, 0.033f);
            g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z); g.camPitch = rad(6.f); Frames(10, 0.033f); Shot("/tmp/z_lake_seasun.png");
        }
    }
    if (want("rocks121")) {   // 0.12.1: rocks on steep mountain sides (lean with the slope, no gaps) + light pause blur
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        // a steep scree slope: high and steep, nearest to the spawn
        V3 best(0, 0, 0); float bs = -1;
        for (float z = -600; z < 900; z += 6) for (float x = -150; x < 1300; x += 6) {
            const float h = terrain::heightAt(x, z); if (h < 36.f || h > 55.f) continue;
            const float sx = (terrain::heightAt(x + 4, z) - terrain::heightAt(x - 4, z)) / 8.f, sz = (terrain::heightAt(x, z + 4) - terrain::heightAt(x, z - 4)) / 8.f;
            const float sl = std::sqrt(sx * sx + sz * sz); if (sl > 0.7f && sl < 1.1f && sl > bs) { bs = sl; best = V3(x, h, z); }
        }
        const float sx = terrain::heightAt(best.x + 4, best.z) - terrain::heightAt(best.x - 4, best.z), sz = terrain::heightAt(best.x, best.z + 4) - terrain::heightAt(best.x, best.z - 4);
        const V3 down = norm(V3(-sx, 0, -sz));
        const V3 p = best + down * 14.f;
        std::fprintf(stderr, "rock slope at %.0f %.0f h %.1f slope %.2f\n", best.x, best.z, best.y, bs);
        g.pos = V3(p.x, terrain::groundAt(p.x, p.z), p.z); g.tod = 10.5f;
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        const V3 side = V3(down.z, 0, -down.x);
        g.yaw = std::atan2(-down.x, -down.z);
        g.camYaw = std::atan2(side.x, side.z); g.camPitch = rad(4.f); g.camDist = 5.f; Frames(10, 0.033f); Shot("/tmp/z_rocks_side.png");
        g.camYaw = std::atan2(-down.x, -down.z); g.camPitch = rad(-8.f); Frames(6, 0.033f); Shot("/tmp/z_rocks_up.png");
        g.camYaw = std::atan2(-side.x, -side.z); g.camPitch = rad(4.f); Frames(6, 0.033f); Shot("/tmp/z_rocks_side2.png");
        {   // the biggest tilted rock nearby: stand next to it and look at it across the slope
            const scatter::Inst* bi = nullptr; float bsc = 0;
            for (auto& kv : scatter::layers[scatter::L_ROCK].tiles) for (const scatter::Inst& i : kv.second.cpu) {
                if (i.b[1] < 500.f) continue;
                const float v = i.b[1] - 1000.f, qx = std::floor(v / 256.f), qz = v - qx * 256.f;
                const float gl = std::hypot((qx / 255.f - 0.5f) * 2.f, (qz / 255.f - 0.5f) * 2.f);
                const float d = std::hypot(i.a[0] - g.pos.x, i.a[2] - g.pos.z);
                if (gl > 0.45f && d < 250.f && i.a[3] > bsc) { bsc = i.a[3]; bi = &i; }
            }
            if (bi) {
                const float v = bi->b[1] - 1000.f, qx = std::floor(v / 256.f), qz = v - qx * 256.f;
                const V3 gr = norm(V3((qx / 255.f - 0.5f) * 2.f, 0, (qz / 255.f - 0.5f) * 2.f));   // uphill
                const V3 sd = V3(gr.z, 0, -gr.x);
                std::fprintf(stderr, "tilted rock at %.0f %.0f scale %.2f kind %d\n", bi->a[0], bi->a[2], bi->a[3], (int)bi->b[3]);
                const V3 q = V3(bi->a[0], 0, bi->a[2]) + sd * (bi->a[3] * 1.6f + 2.f);
                g.pos = V3(q.x, terrain::groundAt(q.x, q.z), q.z);
                StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
                g.yaw = std::atan2(-sd.x, -sd.z); g.camYaw = std::atan2(-sd.x, -sd.z) + 0.5f; g.camPitch = rad(6.f); g.camDist = 5.f;
                Frames(8, 0.033f); Shot("/tmp/z_rocks_close.png");
                g.camYaw = std::atan2(-sd.x, -sd.z) - 0.5f; Frames(4, 0.033f); Shot("/tmp/z_rocks_close2.png");
            }
        }
        g.screen = Screen::Pause; g.pauseSel = 0; Frames(12, 0.033f); Shot("/tmp/z_pause_121.png");
        g.screen = Screen::Game;
    }
    if (want("perfsky")) {   // 0.12.1: the sky / sun in each preset, above water and diving (red ring / missing clouds check)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        for (int pr : { 0, 3 }) {
            const Settings old = g.set; ApplyPreset(g.set, pr); ApplySettings(old);
            for (float tod : { 11.f, 7.6f }) {
                g.tod = tod; g.swim = false; g.dive = false; g.pos = V3(0, terrain::groundAt(0, 0), 0); Frames(4, 0.033f);
                const V3 s = g.env.sun; g.camYaw = std::atan2(-s.x, -s.z) + PI; g.camPitch = -std::min(rad(28.f), std::asin(clampf(s.y, 0.f, 1.f)));
                Frames(6, 0.033f);
                char nm[64]; std::snprintf(nm, sizeof nm, "/tmp/z_psky_%d_%d.png", pr, (int)tod); Shot(nm);
            }
        }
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
        StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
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
        g.tod = 10.f; g.wx.hours = 24.0 + 10.0; g.wx.rolledDay = 1; g_rainOverride = 1.f;
        g.wx.rain = 1; g.wx.wet = 1; g.wx.puddle = 1;
        g.camPitch = rad(22.f); Frames(20, 0.033f); Shot("/tmp/z_rain.png");
        g.camPitch = rad(-8.f); Frames(5, 0.033f); Shot("/tmp/z_rain_sky.png");
        g_rainOverride = 0.f; g.wx.rain = 0; g.wx.puddle = 0.75f; g.wx.wet = 0.6f; g.wx.sinceRain = 0.8f;
        g.tod = 11.f; g.wx.hours = 24.0 + 11.0; g.camPitch = rad(20.f); Frames(90, 0.033f); Shot("/tmp/z_drying.png");
        g.tod = 15.5f; g.wx.hours = 24.0 + 15.5; g.wx.puddle = 0.f; g.wx.wet = 0; g.wx.sinceRain = 9.f; g.wx.rainEnd = g.wx.hours - 5;
        g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z); g.camPitch = rad(-12.f); Frames(10, 0.033f); Shot("/tmp/z_flare.png");
        g_rainOverride = -1.f;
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
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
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
    if (want("clouds")) {   // cloud shadows on the land: view from a hilltop at four cloud covers
        g.set.view = 3; SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0;
        V3 best = g.pos; float bh = -1e9f;
        for (int i = -20; i <= 20; ++i) for (int j = -20; j <= 20; ++j) {
            const float x = g.pos.x + i * 60.f, z = g.pos.z + j * 60.f, h = terrain::groundAt(x, z);
            if (h < 90.f || h > 200.f) continue;
            float ring = 0; for (int a = 0; a < 8; ++a) ring += terrain::groundAt(x + 700.f * std::cos(a * 0.785f), z + 700.f * std::sin(a * 0.785f));
            const float sc = h - ring / 8.f;   // a hilltop that stands above its surroundings
            if (sc > bh) { bh = sc; best = V3(x, h, z); }
        }
        g.pos = best; StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        const float cv[4] = { 0.3f, 0.45f, 0.6f, 0.92f };
        for (int k = 0; k < 4; ++k) {
            g_covOverride = cv[k]; g.wx.cov = cv[k];
            g.tod = 15.0f; g.wx.hours = 48.0 + 15.0; g.wx.rainStart = -1; g.wx.rainEnd = -1; ComputeEnv(g.tod);
            g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) + 2.6f + (k & 1) * 0.9f; g.camPitch = rad(12.f); g.camDist = 5.f;
            Frames(8, 0.033f); char f[64]; std::snprintf(f, sizeof f, "/tmp/z_clouds%d.png", k); Shot(f);
            {   // the cloud shadow map itself
                std::vector<uint8_t> px(256 * 256 * 4);
                glBindFramebuffer(GL_FRAMEBUFFER, g.cloudShFbo);
                glReadPixels(0, 0, 256, 256, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                std::snprintf(f, sizeof f, "/tmp/z_cloudsh%d.png", k); stbi_write_png(f, 256, 256, 4, px.data(), 256 * 4);
            }
        }
        g_covOverride = -1.f; g.hideHud = false;
    }
    if (want("cloudview")) {   // README shot: from a summit, look out over the land with drifting cloud shadow patches
        g.set.view = 3; SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0;
        V3 best = g.pos; float bh = -1e9f;
        for (int i = -30; i <= 30; ++i) for (int j = -30; j <= 30; ++j) {
            const float x = g.pos.x + i * 60.f, z = g.pos.z + j * 60.f, h = terrain::groundAt(x, z);
            if (h < 60.f || h > 200.f) continue;
            float ring = 0; for (int a = 0; a < 8; ++a) ring = std::max(ring, terrain::groundAt(x + 300.f * std::cos(a * 0.785f), z + 300.f * std::sin(a * 0.785f)));
            const float sc = h - ring;   // nothing higher within 300 m: a real summit
            if (sc > bh) { bh = sc; best = V3(x, h, z); } }
        float lowA = 0, low = 1e9f;
        for (int a = 0; a < 16; ++a) { const float an = a * PI / 8.f; float s2 = 0;
            bool land = true;
            for (int r = 1; r <= 6; ++r) { const float hh = terrain::groundAt(best.x + std::sin(an) * r * 400.f, best.z + std::cos(an) * r * 400.f); s2 += hh; land = land && hh > 3.f; }
            if (land && s2 < low) { low = s2; lowA = an; } }
        std::fprintf(stderr, "summit %.0f %.0f h %.0f margin %.0f look %.2f\n", best.x, best.z, best.y, bh, lowA);
        g.pos = best; StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
        const float cv[3] = { 0.42f, 0.55f, 0.66f };
        const float tods[2] = { 10.0f, 15.5f };
        for (int k = 0; k < 6; ++k) {
            g_covOverride = cv[k % 3]; g.wx.cov = cv[k % 3];
            g.tod = tods[k / 3]; g.wx.hours = 48.0 + g.tod; g.wx.rainStart = -1; g.wx.rainEnd = -1; ComputeEnv(g.tod);
            g.skyTime += 900.0;
            g.camYaw = lowA; g.camPitch = rad(9.f); g.camDist = 6.f;
            Frames(8, 0.033f); char f[64]; std::snprintf(f, sizeof f, "/tmp/z_cview%d.png", k); Shot(f);
        }
        g_covOverride = -1.f; g.hideHud = false;
    }
    if (want("flare")) {   // texture lens flare, sun off-centre (afternoon and low evening sun)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0;
        const float ts[] = { 15.5f, 17.6f, 15.5f, 15.5f, 15.5f, 15.5f };
        for (int k = 0; k < 6; ++k) {
            g.tod = ts[k]; g.wx.hours = 24.0 + ts[k]; ComputeEnv(g.tod); if (k >= 2) g.skyTime += 1500.0 * k;
            g.camYaw = std::atan2(g.env.sun.x, g.env.sun.z) + (k >= 2 ? 0.75f : 0.35f); g.camPitch = -std::asin(g.env.sun.y) * (k >= 2 ? 0.45f : 0.8f);
            Frames(10, 0.033f); char f[64]; std::snprintf(f, sizeof f, "/tmp/z_flare%d.png", k); Shot(f);
        }
        g.hideHud = false;
    }
    if (want("birds")) {   // flocks: perched gulls on the beach, alert, flee when you run at them, fly, land again
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0; g.tod = 10.f; g.wx.hours = 34.0;
        g_covOverride = 0.3f; g.wx.cov = 0.3f;
        { float best = 1e9f; V3 bp;   // a beach near the spawn
          for (int z = -3000; z <= 3000; z += 10) for (int x = -3000; x <= 3000; x += 10) {
              float h = terrain::groundAt((float)x, (float)z);
              if (h > 0.8f && h < 2.f && terrain::groundAt(x + 25.f, (float)z) < -0.5f) { float d = std::fabs((float)x) + std::fabs((float)z); if (d < best) { best = d; bp = V3((float)x, h, (float)z); } } }
          g.pos = bp; StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); }
        for (int i = 0; i < 60; ++i) Frames(1, 0.05f);
        int gi = -1;
        for (int k = 0; k < 4; ++k) if (birds::flocks[k].alive) {
            const birds::Flock& f = birds::flocks[k];
            std::fprintf(stderr, "flock %d sp %d n %d mode %d at %.0f %.0f %.1f\n", k, f.sp, (int)f.b.size(), f.mode, f.home.x, f.home.z, f.home.y);
            if (f.sp == birds::GULL && gi < 0) gi = k; }
        if (gi < 0) { std::fprintf(stderr, "no gull flock\n"); return 1; }
        birds::Flock& f = birds::flocks[gi];
        if (f.mode != 0) birds::Spawn(f, birds::GULL, f.home, false);
        auto Aim = [&](V3 at, float back) {   // stand `back` m from `at`, look at it
            V3 d = at - g.pos; d.y = 0; d = norm(d);
            g.yaw = std::atan2(d.x, d.z); g.camYaw = g.yaw; g.camPitch = rad(6.f); g.camDist = back; };
        V3 c = birds::FlockCenter(f);
        V3 dir = norm(V3(1, 0, 0.3f));
        for (int k = 0; k < 12; ++k) { V3 pp = c - dir * 11.f; if (terrain::groundAt(pp.x, pp.z) > 0.2f) break; dir = norm(V3(std::cos(k * 0.52f), 0, std::sin(k * 0.52f))); }
        g.pos = c - dir * 11.f; g.pos.y = terrain::groundAt(g.pos.x, g.pos.z); birds::havePlayer = false;
        Aim(c, 3.5f); Frames(3, 0.033f); Shot("/tmp/z_birds0.png");          // perched, feeding
        Frames(40, 0.033f); Aim(c, 3.5f); Shot("/tmp/z_birds1.png");         // alert: heads up, facing you
        // run at them
        for (int i = 0; i < 40; ++i) { g.pos = g.pos + dir * (5.5f * 0.033f); g.pos.y = terrain::groundAt(g.pos.x, g.pos.z); Frames(1, 0.033f); }
        std::fprintf(stderr, "after run: mode %d\n", f.mode);
        Aim(birds::FlockCenter(f), 3.5f); g.camPitch = rad(-12.f); Frames(1, 0.033f); Shot("/tmp/z_birds2.png");   // take-off burst
        for (int i = 0; i < 30; ++i) Frames(1, 0.033f);
        Aim(birds::FlockCenter(f), 3.5f); g.camPitch = rad(-25.f); Frames(1, 0.033f); Shot("/tmp/z_birds3.png");   // flying
        for (int i = 0; i < 150; ++i) Frames(1, 0.033f);
        Aim(birds::FlockCenter(f), 3.5f); g.camPitch = rad(-20.f); Frames(1, 0.033f); Shot("/tmp/z_birds4.png");   // circling over the beach
        std::fprintf(stderr, "flying: mode %d centre %.0f %.0f %.0f\n", f.mode, birds::FlockCenter(f).x, birds::FlockCenter(f).y, birds::FlockCenter(f).z);
        f.airT = 0; for (int i = 0; i < 600 && f.mode != 0; ++i) Frames(1, 0.033f);
        std::fprintf(stderr, "landed: mode %d\n", f.mode);
        c = birds::FlockCenter(f); g.pos = c - dir * 9.f; g.pos.y = terrain::groundAt(g.pos.x, g.pos.z); birds::havePlayer = false;
        Aim(c, 3.f); Frames(2, 0.033f); Shot("/tmp/z_birds5.png");
        g_covOverride = -1.f; g.hideHud = false;
    }
    if (want("trees")) {   // close look at each tree kind: spruce, pine, larch, oak, stump, log, and inside the forest
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0; g.tod = 10.5f; g.wx.hours = 34.0;
        g_covOverride = 0.25f; g.wx.cov = 0.25f;
        const V3 sp = g.pos;
        static const char* names[6] = { "spruce", "pine", "larch", "oak", "stump", "log" };
        static const float dists[6] = { 16.f, 20.f, 16.f, 20.f, 4.5f, 6.f };
        for (int k = 0; k < 6; ++k) {
            V3 best; float bd = 1e9f;
            for (float rr = 0; rr < 6000.f && bd > 1e8f; rr += 700.f)
                for (int a = 0; a < 8 && bd > 1e8f; ++a) {
                    V3 c = sp + V3(std::cos(a * 0.785f) * rr, 0, std::sin(a * 0.785f) * rr);
                    g.pos = c; scatter::Stream(c, -1.f, ScatterQ());
                    for (auto& kv : scatter::layers[scatter::L_TREE].tiles)
                        for (const auto& i : kv.second.cpu)
                            if ((int)i.b[3] == k) {
                                // prefer a free standing one (no other tree within 5 m in front)
                                const float d = len(V3(i.a[0], 0, i.a[2]) - V3(c.x, 0, c.z));
                                if (d < bd) { bd = d; best = V3(i.a[0], i.a[1], i.a[2]); }
                            }
                }
            if (bd > 1e8f) { std::fprintf(stderr, "no %s found\n", names[k]); continue; }
            const float D = dists[k];
            V3 p = best + V3(D * 0.7f, 0, D * 0.7f);
            g.pos = p; g.pos.y = terrain::groundAt(p.x, p.z);
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
            g.camDist = 3.5f;
            for (int f = 0; f < 4; ++f) {
                V3 d = best - g.pos; d.y = 0; d = norm(d);
                g.yaw = std::atan2(d.x, d.z); g.camYaw = g.yaw; g.camPitch = rad(k >= 4 ? -12.f : 10.f); g.camDist = 3.5f; Frames(1, 0.033f); }
            char fn[96]; std::snprintf(fn, sizeof fn, "/tmp/z_tree_%s.png", names[k]);
            std::fprintf(stderr, "%s at %.0f %.0f tris %d draws %d\n", fn, best.x, best.z, scatter::treeTris, scatter::lastDraws);
            Shot(fn);
        }
        g_covOverride = -1.f; g.hideHud = false;
    }
    if (want("horror")) {
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f); g.hideHud = true; g.set.dusk = 0; g.set.look = 2; g.tod = 21.f; ComputeEnv(g.tod);
        g.pos = V3(-25, 0, -250); g.pos.y = terrain::groundAt(g.pos.x, g.pos.z); StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
        g.yaw = g.camYaw = 0.6f; g.camPitch = rad(2.f); g.camDist = 4.5f; Frames(4, 0.033f); Shot("/tmp/z_look_2.png"); g.set.look = 0;
    }
    if (want("dusk")) {   // 0.9.0: misty dusk, textured moon, scanned rocks close up + their collision
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.set.dusk = 1;
        auto Go = [&](V3 p, float yaw, float pitch, float dist, const char* file) {
            g.pos = p; g.pos.y = terrain::groundAt(p.x, p.z);
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
            g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(pitch); g.camDist = dist;
            Frames(3, 0.033f); g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(pitch); Frames(1, 0.033f);
            Shot(file); };
        ComputeEnv(g.tod);
        const float my = std::atan2(g.env.moon.x, g.env.moon.z);
        Go(g.pos, my, -14.f, 4.5f, "/tmp/z_dusk_moon.png");
        // a big rock: search river banks around the spawn
        V3 best; float bsc = 0; int bk = 0; float byaw = 0;
        for (int ring = 0; ring < 6 && bsc < 1.3f; ++ring) {
            V3 q(2259.f + ring * 40.f, 0, -634.f + ring * 30.f);
            g.pos = q; scatter::Stream(q, -1.f, ScatterQ());
            for (auto& t : scatter::layers[scatter::L_ROCK].tiles) for (const auto& i : t.second.cpu)
                if (i.a[3] > bsc && i.a[1] > terrain::kSeaLevel + 0.3f) { bsc = i.a[3]; best = V3(i.a[0], i.a[1], i.a[2]); bk = (int)i.b[3]; byaw = i.b[0]; }
        }
        std::fprintf(stderr, "rock var %d scale %.2f at %.0f %.0f\n", bk, bsc, best.x, best.z);
        if (bsc > 0) {
            Go(best + V3(-3.2f, 0, -3.2f), 0.785f, 12.f, 3.0f, "/tmp/z_dusk_rock.png");
            V3 p = best + V3(0.05f, 0, 0.05f); p.y = terrain::groundAt(p.x, p.z);
            const V3 p0 = p; scatter::Collide(p, 0.34f);
            std::fprintf(stderr, "collide: pushed %.2f m\n", std::sqrt((p.x - p0.x) * (p.x - p0.x) + (p.z - p0.z) * (p.z - p0.z)));
        }
        g.fpp = true; Go(best + V3(-6.f, 0, -6.f), 0.785f, 4.f, 3.f, "/tmp/z_dusk_fpp.png"); g.fpp = false;
        // the normal cycle: the night mood follows the sun's afterglow and the moon
        g.set.dusk = 0;
        const float ts[4] = { 17.8f, 18.6f, 20.0f, 23.0f };
        char fn[64];
        for (int k = 0; k < 4; ++k) {
            g.tod = ts[k]; ComputeEnv(g.tod);
            std::snprintf(fn, sizeof fn, "/tmp/z_mood_%d.png", k);
            std::fprintf(stderr, "tod %.1f mood %.2f mist %.4f moon.y %.2f\n", g.tod, g.env.mood, g.env.mist, g.env.moon.y);
            Go(V3(-25, 0, -250), std::atan2(g.env.moon.x, g.env.moon.z), -6.f, 4.5f, fn);
        }
        for (int k = 1; k < 4; ++k) {
            g.set.look = k; g.tod = 21.f; ComputeEnv(g.tod);
            std::snprintf(fn, sizeof fn, "/tmp/z_look_%d.png", k);
            Go(V3(-25, 0, -250), 0.6f, 2.f, 4.5f, fn);
        }
        g.set.look = 0;
        g.hideHud = false;
    }
    if (want("map10")) {   // 0.10.0 map: terrain-matched tiles, waypoint, weather radar, forecast; minimap
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.tod = 11.f; g.wx.hours = 24.0 * 6 + 11.0; ComputeEnv(g.tod); BuildWxTex(true);
        const V3 fp(-25.f, 0.f, -250.f);
        g.pos = fp; g.pos.y = terrain::groundAt(fp.x, fp.z);
        StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
        double t0 = Now(); BuildRadar(g.pos.x, g.pos.z);
        std::fprintf(stderr, "minimap tiles %.0f ms (%zu tiles)\n", (Now() - t0) * 1000.0, zmap::tiles.size());
        g.wpOn = true; g.wp = V3(fp.x + 90.f, 0, fp.z - 60.f);
        Frames(3, 0.033f); Shot("/tmp/z_m10_hud.png");
        { const V3 w(g.wp.x, terrain::groundAt(g.wp.x, g.wp.z) + 2.0f, g.wp.z); const float* m = g.hudVP.m;
          const float cx = m[0]*w.x+m[4]*w.y+m[8]*w.z+m[12], cy = m[1]*w.x+m[5]*w.y+m[9]*w.z+m[13], cw = m[3]*w.x+m[7]*w.y+m[11]*w.z+m[15];
          std::fprintf(stderr, "wp proj %f %f %f ok=%d W=%f S=%f\n", cx/cw, cy/cw, cw, (int)g.hudVPok, g.ui.W, g.ui.S); }
        if (std::getenv("ZMAPONLY")) return 0;
        OpenMap(); g.mapMpp = 1.0f; g.mapWx = false;
        t0 = Now(); zmap::Pump(0, g.mapCX, g.mapCZ, 1100.f, 1e7); zmap::Pump(1, g.mapCX, g.mapCZ, 9000.f, 1e7);
        std::fprintf(stderr, "map tiles %.0f ms (%zu tiles)\n", (Now() - t0) * 1000.0, zmap::tiles.size());
        Frames(2, 0.033f); Shot("/tmp/z_m10_close.png");
        g.mapMpp = 12.f; g.mapWx = true; BuildWxTex(true); Frames(2, 0.033f); Shot("/tmp/z_m10_region.png");
        g.mapMpp = 14.f; zmap::Pump(1, g.mapCX, g.mapCZ, 14000.f, 1e7); BuildWxTex(true); Frames(2, 0.033f); Shot("/tmp/z_m10_radar.png");
        g.screen = Screen::Game;
    }
    if (want("v10")) {   // 0.10.0: day fog (reference image), summer, regional clouds, cloud detail near mountains, settings scroll
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0; g_rainOverride = 0.f;
        g.set.clouds = 3;
        // the highest ground within 3 km: look at it from the spawn
        float best = -1; V3 hp;
        for (int z = -3000; z <= 3000; z += 50) for (int x = -3000; x <= 3000; x += 50) { const float h = terrain::heightAt(g.pos.x + x, g.pos.z + z); if (h > best) { best = h; hp = V3(g.pos.x + x, h, g.pos.z + z); } }
        const float yawM = std::atan2(hp.x - g.pos.x, hp.z - g.pos.z);
        std::fprintf(stderr, "hill %.0f m at %.0f %.0f\n", best, hp.x, hp.z);
        struct C { const char* f; float tod, fog, heat, cov, pitch; int frames; };
        const C cs[] = { { "/tmp/z_v10_dayfog.png", 10.5f, 0.0f, 0.0f, 0.35f, 6.f, 30 }, { "/tmp/z_v10_fogbank.png", 9.0f, 1.0f, 0.0f, 0.55f, 6.f, 30 },
                         { "/tmp/z_v10_summer.png", 13.0f, 0.0f, 1.0f, 0.2f, 6.f, 30 }, { "/tmp/z_v10_clouds.png", 15.0f, 0.0f, 0.0f, 0.55f, -10.f, 40 },
                         { "/tmp/z_v10_clouds_low.png", 16.5f, 0.0f, 0.0f, 0.7f, -4.f, 40 } };
        for (const C& c : cs) {
            g_fogOverride = c.fog; g_heatOverride = c.heat; g_covOverride = c.cov; g.wx.cov = c.cov;
            g.tod = c.tod; g.wx.hours = 72.0 + c.tod; ComputeEnv(g.tod);
            g.yaw = yawM; g.camYaw = yawM; g.camPitch = rad(c.pitch); g.camDist = 4.f;
            Frames(c.frames, 0.033f); Shot(c.f);
        }
        // the regional weather: free clouds (no fixed cover), late afternoon
        g_fogOverride = g_heatOverride = -1.f; g_covOverride = -1.f; g_rainOverride = -1.f;
        for (int k = 0; k < 3; ++k) {
            g.tod = 11.f + k * 2.f; g.wx.hours = 24.0 * (5 + k) + g.tod; ComputeEnv(g.tod); BuildWxTex(true);
            const WxSample w = WxField(g.pos.x, g.pos.z, g.wx.hours);
            std::fprintf(stderr, "wx day %d: %s cover %.2f rain %.2f fog %.2f heat %.2f\n", 5 + k, WxName(w.kind), w.cover, w.rain, w.fog, w.heat);
            g.camPitch = rad(-14.f); Frames(40, 0.033f);
            char f[64]; std::snprintf(f, sizeof f, "/tmp/z_v10_wx%d.png", k); Shot(f);
        }
        // world shadows of the trees / rocks / flowers: forest edge by day and under the moon
        {
            g_covOverride = 0.15f; g.wx.cov = 0.15f; g_fogOverride = 0.f; g_heatOverride = 0.f; g_rainOverride = 0.f;
            const V3 fp(-25.f, 0.f, -250.f);
            g.pos = fp; g.pos.y = terrain::groundAt(fp.x, fp.z);
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
            const float ts[] = { 9.5f, 15.5f, 23.0f };
            const char* fs[] = { "/tmp/z_v10_shadow_am.png", "/tmp/z_v10_shadow_pm.png", "/tmp/z_v10_shadow_night.png" };
            for (int k = 0; k < 3; ++k) {
                g.tod = ts[k]; g.wx.hours = 72.0 + ts[k]; ComputeEnv(g.tod);
                const float yaw = std::atan2(-g.env.light.x, -g.env.light.z) + 0.6f;
                g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(24.f); g.camDist = 6.f;
                Frames(12, 0.033f); Shot(fs[k]);
            }
            g_covOverride = -1.f; g_fogOverride = g_heatOverride = g_rainOverride = -1.f;
        }
        // settings: graphics page scrolled to the bottom
        g.hideHud = false;
        g.screen = Screen::Settings; g.edit = g.set; g.settingsReturn = Screen::Pause; g.settingsTab = 0; g.settingsScroll = 1e5f;
        Frames(1, 0.033f); Shot("/tmp/z_v10_settings.png"); g.screen = Screen::Game;
    }
    if (want("v11")) {   // 0.11.0: horizon shadows + volumetric fog at sunrise, SSR puddles, snow, grass shadows, settings
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0; g_rainOverride = 0.f;
        ApplyPreset(g.set, 4); g.set.preset = 4; g.set.dynPerf = 0; g.set.aa = 4; CreateShadowMap();
        const char* only11 = getenv("V11");
        auto w11 = [&](const char* k) { return !only11 || std::strstr(only11, k); };
        float best = -1; V3 hp;
        for (int z = -3000; z <= 3000; z += 50) for (int x = -3000; x <= 3000; x += 50) { const float h = terrain::heightAt(g.pos.x + x, g.pos.z + z); if (h > best) { best = h; hp = V3(g.pos.x + x, h, g.pos.z + z); } }
        if (w11("sunrise")) {   // low sun behind the camera's left: long hill shadows + shafts in the morning haze
            g_covOverride = 0.25f; g.wx.cov = 0.25f; g_fogOverride = 0.45f; g_heatOverride = 0.f;
            g.tod = 6.7f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            const float yaw = std::atan2(g.env.light.x, g.env.light.z) + 0.5f;
            g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(-4.f); g.camDist = 4.f;
            Frames(30, 0.033f); Shot("/tmp/z_v11_sunrise.png");
            const float yaw2 = std::atan2(-g.env.light.x, -g.env.light.z) + 0.9f;
            g.yaw = yaw2; g.camYaw = yaw2; Frames(20, 0.033f); Shot("/tmp/z_v11_sunrise_away.png");
        }
        if (w11("puddle")) {    // after rain: puddles mirror the trees and the character
            g_covOverride = 0.3f; g.wx.cov = 0.3f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.wx.wet = 1.f; g.wx.puddle = 1.f; g.wx.sinceRain = 0.5f;
            g.tod = 16.5f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            g.camPitch = rad(14.f); g.camDist = 3.5f;
            Frames(30, 0.033f); Shot("/tmp/z_v11_puddles.png");
            g.wx.wet = 0; g.wx.puddle = 0;
        }
        if (w11("snow")) {      // cold spell: snowfall, snow settling on the ground, grass, rocks and trees
            g_covOverride = 0.85f; g.wx.cov = 0.85f; g_fogOverride = 0.2f; g_snowOverride = 0.8f;
            g.tod = 11.f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            g.camPitch = rad(6.f); g.camDist = 4.f;
            Frames(40, 0.033f); Shot("/tmp/z_v11_snow.png");
            g.wx.blizzard = 1.f; Frames(2, 0.033f); g.wx.blizzard = 1.f; Shot("/tmp/z_v11_blizzard.png");
            g_snowOverride = -1.f; g.wx.snow = 0; g.wx.snowFall = 0; g.wx.blizzard = 0;
        }
        auto tele = [&](V3 p, float yaw, float pitch, float dist) {
            g.pos = V3(p.x, terrain::groundAt(p.x, p.z), p.z); g.yaw = yaw; g.camYaw = yaw; g.camPitch = pitch; g.camDist = dist;
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ()); BuildRadar(g.pos.x, g.pos.z);
        };
        if (w11("reef")) {      // 0.11.0: murkier sea: a reef seen from the shore, only the shallows clear
            g_covOverride = 0.1f; g.wx.cov = 0.1f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 12.f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            V3 best; float bs = -1e9f;
            for (int a = 0; a < 90; ++a) for (float r = 200; r < 12000; r += 40) {
                const float x = 4500.f + std::sin(a * 0.0698f) * r, z = std::cos(a * 0.0698f) * r;
                const float hh = terrain::heightAt(x, z);
                if (hh > -3.f || hh < -9.f) continue;
                const float reef = terrain::fbm(x * 0.012f - 13.f, z * 0.012f + 4.f, 3);
                if (reef > bs) { bs = reef; best = V3(x, 0, z); }
                break;
            }
            // walk back toward land until dry
            V3 dir = norm(V3(4500.f - best.x, 0, -best.z)), p = best;
            for (int k = 0; k < 400 && terrain::groundAt(p.x, p.z) < 0.6f; ++k) p = p + dir * 2.f;
            std::fprintf(stderr, "reef at %.0f %.0f (%.2f), shore %.0f %.0f\n", best.x, best.z, bs, p.x, p.z);
            tele(p - dir * 1.f, std::atan2(-dir.x, -dir.z), rad(32.f), 4.5f);
            Frames(30, 0.033f); Shot("/tmp/z_v11_reef.png");
        }
        if (w11("swash")) {     // 0.11.0: waves run up the sand over the pebbles and drain back
            g_covOverride = 0.15f; g.wx.cov = 0.15f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 10.f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            V3 best; bool got = false;
            for (int a = 0; a < 90 && !got; ++a) for (float r = 200; r < 12000; r += 40) {   // open sea, not a river
                const float x = 4500.f + std::sin(a * 0.0698f) * r, z = std::cos(a * 0.0698f) * r;
                if (terrain::heightAt(x, z) < -6.f) { best = V3(x, 0, z); got = true; break; }
            }
            V3 dir = norm(V3(4500.f - best.x, 0, -best.z)), p = best;
            for (int k = 0; k < 3000 && terrain::groundAt(p.x, p.z) < 0.4f; ++k) p = p + dir * 1.f;
            dir = dir * -1.f;
            std::fprintf(stderr, "beach at %.0f %.0f\n", p.x, p.z);
            if (std::getenv("NOCONTACT")) g.set.contactSh = 0;
            tele(p - dir * 3.f, std::atan2(dir.x, dir.z) + 0.6f, rad(30.f), 4.f);
            Frames(20, 0.033f);
            gaud::g_beachT = 1.45f; Frames(1, 0.0f);
            std::fprintf(stderr, "swash %.2f v %.2f\n", gaud::Swash(), gaud::SwashVel()); Shot("/tmp/z_v11_swash_up.png");
            gaud::g_beachT = 4.6f; Frames(1, 0.0f);
            std::fprintf(stderr, "swash %.2f v %.2f\n", gaud::Swash(), gaud::SwashVel()); Shot("/tmp/z_v11_swash_back.png");
        }
        if (w11("river")) {     // 0.11.0: river caustics and the small ripples, from the bank
            g_covOverride = 0.05f; g.wx.cov = 0.05f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 12.5f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            const auto& rs = scatter::rsegs; const auto& r = rs[rs.size() / 3];
            const float dx = r.bx - r.ax, dz = r.bz - r.az, l = std::sqrt(dx * dx + dz * dz);
            V3 c((r.ax + r.bx) * 0.5f, 0, (r.az + r.bz) * 0.5f), pp(dz / l, 0, -dx / l), p = c;
            for (int k = 0; k < 200 && terrain::groundAt(p.x, p.z) < 0.3f; ++k) p = p + pp * 0.5f;
            std::fprintf(stderr, "river bank %.0f %.0f hw %.0f\n", p.x, p.z, r.hw);
            tele(p, std::atan2(-pp.x, -pp.z), rad(40.f), 3.5f);
            Frames(30, 0.033f); Shot("/tmp/z_v11_river.png");
        }
        if (w11("fgen")) {      // 0.11.0 frame generation: a rendered frame, then a generated one after a camera turn
            g_covOverride = 0.2f; g.wx.cov = 0.2f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 15.f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            tele(V3(5730.f, 0, -190.f), 2.6f, rad(22.f), 4.f);
            g.set.frameGen = 0; Frames(30, 0.033f);
            g.set.frameGen = 1; g.fgPhase = 1; Frames(1, 0.033f); Shot("/tmp/z_v11_fg_real.png");
            g.camYaw += 0.05f; g.camPitch += 0.02f; Frames(1, 0.0f); Shot("/tmp/z_v11_fg_gen.png");
            g.fgPhase = 1; g.set.frameGen = 0; Frames(1, 0.0f); Shot("/tmp/z_v11_fg_truth.png");
        }
        if (w11("rocks")) {     // 0.11.0: 16 rock types with mud, by the river
            g_covOverride = 0.2f; g.wx.cov = 0.2f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 15.f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            tele(V3(5730.f, 0, -190.f), 2.6f, rad(22.f), 4.f);
            if (std::getenv("NOSSR")) g.set.ssr = 0;
            Frames(30, 0.033f); Shot("/tmp/z_v11_rocks.png");
        }
        if (w11("grass")) {     // grass shadows (all sizes) by a forest edge in the morning
            g_covOverride = 0.15f; g.wx.cov = 0.15f; g_fogOverride = 0.f; g_heatOverride = 0.f;
            g.tod = 8.5f; g.wx.hours = 72.0 + g.tod; ComputeEnv(g.tod);
            const float yaw = std::atan2(-g.env.light.x, -g.env.light.z) + 1.2f;
            g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(30.f); g.camDist = 3.f;
            Frames(20, 0.033f); Shot("/tmp/z_v11_grass_shadows.png");
        }
        g_covOverride = -1.f; g_fogOverride = g_heatOverride = g_rainOverride = -1.f;
        if (w11("settings")) {
            g.hideHud = false;
            g.screen = Screen::Settings; g.edit = g.set; g.settingsReturn = Screen::Pause; g.settingsTab = 0; g.settingsScroll = 1e5f;
            Frames(1, 0.033f); Shot("/tmp/z_v11_settings.png"); g.screen = Screen::Game;
        }
    }
    if (want("nature") || want("peaks")) { const bool onlyPeaks = want("peaks") && !want("nature");   // taiga forest, flower meadow, river with rocks, coral reef, snowy peaks
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f);
        g.stats = Stats(); g.hideHud = true; g.wx.rain = 0; g.wx.wet = 0; g.wx.puddle = 0; g.tod = 10.5f; g.wx.hours = 34.0;
        g_covOverride = 0.25f; g.wx.cov = 0.25f;
        const V3 sp = g.pos;
        auto Go = [&](V3 p, float yaw, float pitch, float dist, const char* file) {
            g.pos = p; g.pos.y = terrain::groundAt(p.x, p.z);
            StreamTerrain(g.pos, -1.f); StreamGrass(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
            g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(pitch); g.camDist = dist;
            Frames(3, 0.033f); g.yaw = yaw; g.camYaw = yaw; g.camPitch = rad(pitch); Frames(1, 0.033f);
            std::fprintf(stderr, "%s at %.0f %.1f %.0f draws %d inst %d\n", file, g.pos.x, g.pos.y, g.pos.z, scatter::lastDraws, scatter::lastInst);
            Shot(file); };
        auto H = [](float x, float z, float& s) { float h; s = scatter::SlopeAt(x, z, terrain::heightAt(x, z), h); return h; };
        // forest edge: a flat spot looking at a forested slope
        if (!onlyPeaks) { float best = -1; V3 bp; float by = 0;
          for (int z = -2500; z <= 2500; z += 25) for (int x = -2500; x <= 2500; x += 25) {
              float s; const float h = H((float)x, (float)z, s);
              if (s > 0.06f || h < 10.f || h > 200.f) continue;
              for (int k = 0; k < 8; ++k) { const float a = k * 0.785f; const float fx = x + std::sin(a) * 60.f, fz = z + std::cos(a) * 60.f; float s2; const float h2 = H(fx, fz, s2);
                  const float f = scatter::ForestAt(fx, fz, h2, s2) - scatter::ForestAt((float)x, (float)z, h, s) - 0.002f * std::sqrt((float)(x * x + z * z)) * 0.1f;
                  if (f > best) { best = f; bp = V3((float)x, h, (float)z); by = a; } } }
          Go(bp, by, 4.f, 4.5f, "/tmp/z_nat_forest.png");
          Go(bp, by, -8.f, 4.5f, "/tmp/z_nat_forest2.png"); }
        // flower meadow
        if (!onlyPeaks) { float best = -1; V3 bp;
          for (int z = -2000; z <= 2000; z += 9) for (int x = -2000; x <= 2000; x += 9) {
              const float patch = terrain::fbm(x * 0.022f + 5.f, z * 0.022f - 7.f, 3);
              if (patch < 0.35f) continue;
              float s; const float h = H((float)x, (float)z, s);
              if (s > 0.04f || h < 4.f || scatter::ForestAt((float)x, (float)z, h, s) > 0.1f) continue;
              const float sc = patch - std::sqrt((float)(x * x + z * z)) * 0.0001f;
              if (sc > best) { best = sc; bp = V3((float)x, h, (float)z); } }
          Go(bp, 0.6f, 14.f, 3.2f, "/tmp/z_nat_flowers.png");
          Go(bp, 2.2f, 30.f, 2.2f, "/tmp/z_nat_flowers2.png"); }
        // river bank: nearest river point to the spawn, stand on the bank and look across / along it
        if (!onlyPeaks && !scatter::rsegs.empty()) {
            float best = 1e18f; int bi = 0;
            for (int i = 0; i < (int)scatter::rsegs.size(); ++i) { const auto& r = scatter::rsegs[i]; const float d = (r.ax - sp.x) * (r.ax - sp.x) + (r.az - sp.z) * (r.az - sp.z); if (d < best) { best = d; bi = i; } }
            for (int big = 0; big < 2; ++big) {
                int idx = bi;
                if (big) { best = 1e18f; for (int i = 0; i < (int)scatter::rsegs.size(); ++i) { const auto& r = scatter::rsegs[i]; if (r.hw < 30) continue; const float d = (r.ax - sp.x) * (r.ax - sp.x) + (r.az - sp.z) * (r.az - sp.z); if (d < best) { best = d; idx = i; } } }
                const auto& r = scatter::rsegs[idx];
                V3 dir = norm(V3(r.bx - r.ax, 0, r.bz - r.az)), side(-dir.z, 0, dir.x);
                V3 p = V3(r.ax, 0, r.az) + side * (r.hw + 7.f);
                if (terrain::groundAt(p.x, p.z) < 0.3f) p = V3(r.ax, 0, r.az) + side * (r.hw + 14.f);
                const float yaw = std::atan2(-side.x * 0.8f + dir.x * 0.6f, -side.z * 0.8f + dir.z * 0.6f);
                std::fprintf(stderr, "river hw %.0f\n", r.hw);
                Go(p, yaw, 10.f, 4.f, big ? "/tmp/z_nat_river_big.png" : "/tmp/z_nat_river.png");
            }
        }
        // coral reef: shallow sea floor with a dense reef, camera under water
        if (!onlyPeaks) { float best = -1; V3 bp;
          for (int z = -4000; z <= 4000; z += 12) for (int x = -4000; x <= 4000; x += 12) {
              const float reef = terrain::fbm(x * 0.012f - 13.f, z * 0.012f + 4.f, 3);
              if (reef < 0.25f) continue;
              const float h = terrain::heightAt((float)x, (float)z);
              if (h > -4.f || h < -7.f || scatter::RiverDist((float)x, (float)z) < 40.f) continue;
              const float sc = reef - std::sqrt((float)(x * x + z * z)) * 0.0001f;
              if (sc > best) { best = sc; bp = V3((float)x, h, (float)z); } }
          g.pos = bp; StreamTerrain(g.pos, -1.f); scatter::Stream(g.pos, -1.f, ScatterQ());
          g.swim = true; g.pos.y = bp.y + 1.2f;
          g.yaw = 0.8f; g.camYaw = 0.8f; g.camPitch = rad(18.f); g.camDist = 3.5f;
          Frames(3, 0.033f); g.pos = V3(bp.x, bp.y + 1.2f, bp.z); g.camYaw = 0.8f; g.camPitch = rad(18.f); Frames(1, 0.033f);
          std::fprintf(stderr, "reef at %.0f %.1f %.0f eye draws %d inst %d\n", bp.x, bp.y, bp.z, scatter::lastDraws, scatter::lastInst);
          Shot("/tmp/z_nat_coral.png"); g.swim = false; }
        // snow peaks: the highest peak within 6 km, seen from 1.5 km away
        { float best = -1; V3 bp;
          for (int z = -9000; z <= 9000; z += 40) for (int x = -9000; x <= 9000; x += 40) { const float h = terrain::heightAt((float)x, (float)z); if (h > best) { best = h; bp = V3((float)x, h, (float)z); } }
          std::fprintf(stderr, "peak %.0f m at %.0f %.0f\n", best, bp.x, bp.z);
          // a viewpoint 1.5 - 4 km away with a clear line of sight to the summit (most of the mountain visible)
          float bs = -1e9f; V3 vp;
          for (int k = 0; k < 36; ++k) { const float a = k * 0.1745f; for (float r = 1500.f; r <= 7000.f; r += 250.f) {
              V3 q = bp + V3(std::sin(a) * r, 0, std::cos(a) * r);
              if (terrain::heightAt(q.x, q.z) > -4.f) continue;   // out at sea: swimming, looking at the coast range
              q.y = 1.5f;
              float clear = 1e9f;   // lowest margin of the sight line above the ground toward the lower half of the peak
              const V3 tgt = V3(bp.x, bp.y * 0.7f, bp.z);
              for (int t = 1; t < 60; ++t) { const V3 s = q + (tgt - q) * (t / 60.f); clear = std::min(clear, s.y - terrain::heightAt(s.x, s.z)); }
              const float sc = std::min(clear, 30.f) - r * 0.002f;
              if (sc > bs) { bs = sc; vp = q; } } }
          V3 d = bp - vp; const float yaw = std::atan2(d.x, d.z);
          std::fprintf(stderr, "peak view from %.0f %.0f %.0f clear %.0f\n", vp.x, vp.y, vp.z, bs);
          g.pos = vp; Frames(30, 0.033f); Go(vp, yaw, -4.f, 4.f, "/tmp/z_nat_peaks.png"); }
        g_covOverride = -1.f; g.hideHud = false;
    }
    if (want("audio")) {   // record ~70 s of the game mix (walk on the beach, sprint until exhausted, swim, dive)
        int ci = argc > 3 ? std::atoi(argv[3]) : 0;
        SpawnNew(ci); RequestCharacter(ci, Screen::Game); g.hideHud = true; g.tod = 9.f;
        while (gaud::loadState.load() != 2) { Frames(1, 0.033f); }
        std::vector<int16_t> pcm; int16_t buf[1600 * 2];
        auto Rec = [&](int n) { for (int i = 0; i < n; ++i) { g.lastTime = Now() - 0.0333; Frame(); audio::Mix(buf, 1600); pcm.insert(pcm.end(), buf, buf + 3200); } };
        // stand near the water line so the beach surf is loud
        { float best = 1e9f; V3 bp;
          for (int z = -3000; z <= 3000; z += 10) for (int x = -3000; x <= 3000; x += 10) {
              float h = terrain::groundAt((float)x, (float)z);
              if (h > 0.3f && h < 1.2f && terrain::groundAt(x + 12.f, (float)z) < -0.5f) { float d = std::fabs((float)x) + std::fabs((float)z); if (d < best) { best = d; bp = V3((float)x, h, (float)z); } } }
          std::fprintf(stderr, "shore at %.0f %.0f\n", bp.x, bp.z); g.pos = bp; g.yaw = -PI * 0.5f; StreamTerrain(g.pos, -1.f); }
        Rec(240);
        float bx, by; JoyDefault(bx, by);
        PointerDown(7, bx, by); PointerMove(7, bx - JoyRadius() * 0.6f, by); Rec(300);          // walk along / up the beach
        PointerMove(7, bx - JoyRadius(), by); Rec(600);                                       // sprint until out of breath
        std::fprintf(stderr, "stamina %.2f exhausted %d\n", g.animState.stamina, (int)g.animState.exhausted);
        PointerUp(7, false); Rec(240);                                                        // catch breath
        std::FILE* f = std::fopen("/tmp/z_audio.wav", "wb");
        const uint32_t bytes = (uint32_t)pcm.size() * 2, rate = audio::kRate, br = rate * 4; const uint16_t ch = 2, bits = 16, al = 4, fmt = 1; const uint32_t s16 = 16, riff = 36 + bytes;
        std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&s16, 4, 1, f);
        std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&br, 4, 1, f); std::fwrite(&al, 2, 1, f); std::fwrite(&bits, 2, 1, f);
        std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f); std::fwrite(pcm.data(), 2, pcm.size(), f); std::fclose(f);
        std::fprintf(stderr, "wrote %.1f s\n", pcm.size() / 2.f / audio::kRate);
    }
    if (want("slopetest")) {   // 0.12.9: leg reach walking downhill + climbing small steep bumps (no rendering)
        SpawnNew(0); RequestCharacter(0, Screen::Game); Frames(4, 0.016f); Frames(5, 0.033f);
        const Animator& an = g.character->anim;
        float bx, by; JoyDefault(bx, by);
        auto legStats = [&](float& maxR, float& maxFloat) {
            for (int sd = 0; sd < 2; ++sd) {
                const M4& H = g.pose.world[an.thigh[sd]]; const M4& K = g.pose.world[an.calf[sd]]; const M4& A = g.pose.world[an.foot[sd]];
                const V3 h(H(0,3),H(1,3),H(2,3)), k(K(0,3),K(1,3),K(2,3)), a(A(0,3),A(1,3),A(2,3));
                const M4& rH = g.character->model.bones[an.thigh[sd]].rest; const M4& rK = g.character->model.bones[an.calf[sd]].rest; const M4& rA = g.character->model.bones[an.foot[sd]].rest;
                const float L = len(V3(rK(0,3)-rH(0,3),rK(1,3)-rH(1,3),rK(2,3)-rH(2,3))) + len(V3(rA(0,3)-rK(0,3),rA(1,3)-rK(1,3),rA(2,3)-rK(2,3)));
                maxR = std::max(maxR, len(a - h) / L);
                const V3 wa = xform(translate(g.pos) * rotY(g.yaw), a);
                // ankle sunk below / floating above its rest height over the ground (only while the foot is planted low)
                const float fl = wa.y - terrain::groundAt(wa.x, wa.z) - rA(1,3);
                if (fl < 0.06f || true) maxFloat = std::max(maxFloat, -fl);
                (void)k;
            }
        };
        // 1) run downhill on slopes of about 20, 30 and 40 degrees
        for (float want : { 20.f, 30.f, 40.f }) {
            V3 best; float bd = 1e9f;
            for (int z = -700; z <= 700; z += 6) for (int x = -700; x <= 700; x += 6) {
                const float hh = terrain::groundAt((float)x, (float)z); if (hh < 3) continue;
                const V3 N = terrain::normalAt((float)x, (float)z);
                const float sA = std::acos(N.y) * 57.2958f;
                // consistent slope over the next 10 m downhill
                const V3 dn = norm(V3(N.x, 0, N.z)); const V3 q = V3((float)x, 0, (float)z) + dn * 10.f;
                const float avg = std::atan((hh - terrain::groundAt(q.x, q.z)) / 10.f) * 57.2958f;
                const float e = std::fabs(sA - want) + std::fabs(avg - want);
                if (e < bd) { bd = e; best = V3((float)x, hh, (float)z); }
            }
            for (int run = 0; run < 2; ++run) {
                const V3 N = terrain::normalAt(best.x, best.z); const V3 dn = norm(V3(N.x, 0, N.z));
                g.pos = best; g.yaw = g.camYaw = std::atan2(dn.x, dn.z); g.speed = 0; g.fall.on = false; g.animState.stamina = 1; g.animState.exhausted = false;
                StreamTerrain(g.pos, -1.f);
                PointerDown(7, bx, by); PointerMove(7, bx, by - JoyRadius() * (run ? 1.f : 0.6f));
                float maxR = 0, maxFl = 0;
                for (int i = 0; i < 120; ++i) { g.lastTime = Now() - 0.033f; UpdateGame(0.033f); if (i > 20) legStats(maxR, maxFl); }
                if (want == 30.f && std::getenv("ZSHOT")) { g.camYaw += rad(80.f); g.camPitch = rad(8.f); Frames(3, 0.033f); Shot(run ? "/tmp/z_downhill_run.png" : "/tmp/z_downhill_walk.png"); }
                PointerUp(7, false);
                std::fprintf(stderr, "downhill %2.0f deg %s: leg extension max %.3f of full length, foot below ground max %.3f m, fell %d, moved %.1f m\n",
                             want, run ? "run " : "walk", maxR, maxFl, (int)g.fall.on, len(V3(g.pos.x - best.x, 0, g.pos.z - best.z)));
            }
        }
        // 2) small steep bumps: steeper than 38 degrees right here, but less than 2.5 m to the top
        int tried = 0, climbed = 0;
        for (int z = -700; z <= 700 && tried < 12; z += 7) for (int x = -700; x <= 700 && tried < 12; x += 7) {
            const float hh = terrain::groundAt((float)x, (float)z); if (hh < 2) continue;
            const V3 N = terrain::normalAt((float)x, (float)z);
            if (std::acos(N.y) < rad(40.f) || std::acos(N.y) > rad(55.f)) continue;
            const V3 up = norm(V3(-N.x, 0, -N.z)); float top = 0;
            for (int k = 1; k <= 12; ++k) { const V3 q = V3((float)x, 0, (float)z) + up * (0.5f * k); top = std::max(top, terrain::groundAt(q.x, q.z) - hh); }
            if (top > 2.3f || top < 0.6f) continue;
            ++tried;
            g.pos = V3((float)x, hh, (float)z) - up * 0.3f; g.pos.y = terrain::groundAt(g.pos.x, g.pos.z);
            g.yaw = g.camYaw = std::atan2(up.x, up.z); g.speed = 0; g.fall.on = false; g.held = -1; g.animState.stamina = 1;
            StreamTerrain(g.pos, -1.f);
            const float y0 = g.pos.y;
            PointerDown(7, bx, by); PointerMove(7, bx, by - JoyRadius() * 0.6f);
            float maxY = y0;
            for (int i = 0; i < 150; ++i) { g.lastTime = Now() - 0.033f; UpdateGame(0.033f); maxY = std::max(maxY, g.pos.y); }
            PointerUp(7, false);
            const bool ok = maxY - y0 > top * 0.8f;
            climbed += ok;
            std::fprintf(stderr, "bump at %d %d: slope %.0f deg, %.1f m high: gained %.2f m %s%s\n", x, z, std::acos(N.y) * 57.2958f, top, maxY - y0, ok ? "CLIMBED" : "blocked", g.fall.on ? " (fell)" : "");
        }
        std::fprintf(stderr, "small bumps climbed: %d of %d\n", climbed, tried);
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
