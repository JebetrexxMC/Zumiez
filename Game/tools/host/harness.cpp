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

    Frames(1, 0.016f);
    if (want("menu")) { PointerDown(1, 300, 3500 * 0 + 590 * 720 / 1080.f + 20); Frames(1, 0.016f); Shot("/tmp/z_menu.png"); PointerUp(1, true); }
    if (want("settings")) {
        g.edit = g.set; g.settingsReturn = Screen::Menu; g.screen = Screen::Settings; Frames(1, 0.016f); Shot("/tmp/z_settings.png");
        g.settingsTab = 2; Frames(1, 0.016f); Shot("/tmp/z_settings_controls.png"); g.settingsTab = 0; g.screen = Screen::Menu;
    }
    if (want("select")) { g.selectIndex = 0; RequestCharacter(0, Screen::CharSelect); Frames(4, 0.016f); Frames(30, 0.033f); Shot("/tmp/z_select.png"); }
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
        PointerUp(7, false);
        // free cam
        LayoutHud(); g.ui.taps.push_back({ g.hudCam.x + 10, g.hudCam.y + 10, false }); Frames(1, 0.033f);
        PointerDown(9, bx, by); PointerMove(9, bx, by - JoyRadius()); Frames(40, 0.033f); PointerUp(9, false);
        Frames(2, 0.033f); Shot("/tmp/z_game_free.png");
        g.screen = Screen::Pause; Frames(1, 0.033f); Shot("/tmp/z_pause.png");
    }
    return 0;
}
