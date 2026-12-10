// Zumiez - immediate mode 2D UI (batched quads, baked TrueType font, tap handling).
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include "zmath.h"
#include "third_party/stb_truetype.h"

struct Col { uint8_t r, g, b, a; };
inline Col rgba(int r, int g, int b, int a = 255) { return { (uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)a }; }
inline Col withA(Col c, float a) { c.a = (uint8_t)clampf(c.a * a, 0, 255); return c; }

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool in(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

struct UIVert { float x, y, u, v; Col c; };

class UI {
public:
    bool Init(const std::vector<uint8_t>& ttf, const uint8_t* icons = nullptr, int iw = 0, int ih = 0);
    void Begin(float w, float h);
    void End();     // draws the batch and drops unused taps
    void Flush();   // draws what is batched so far (3D can be drawn on top, then more UI)
    void Destroy();

    void RectF(const Rect& r, Col c);
    void Frame(const Rect& r, float t, Col c);
    void Disc(float cx, float cy, float r, Col c);
    void Ring(float cx, float cy, float r, Col c);
    void Icon(int id, const Rect& r, Col c);
    void IconFill(int id, const Rect& r, float frac, Col c);   // bottom part of the icon, frac 0..1
    void Tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c);
    float TextW(const std::string& s, float size) const;
    // align: 0 left, 1 centre, 2 right. y is the top of the text box.
    void Text(float x, float y, float size, const std::string& s, Col c, int align = 0);

    // taps (pointer released close to where it went down) delivered for this frame
    struct Tap { float x, y; bool used; };
    std::vector<Tap> taps;
    struct Down { float x, y; int id; };
    std::vector<Down> downs;           // pointers currently held
    bool Tapped(const Rect& r);        // consumes the tap
    bool Held(const Rect& r) const;

    float W = 0, H = 0, S = 1;         // screen size and UI scale (1 at 1080p height)
private:
    void Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Col c);
    std::vector<UIVert> verts_;
    stbtt_bakedchar chars_[96];
    unsigned prog_ = 0, vao_ = 0, vbo_ = 0, tex_ = 0;
    int uScreen_ = -1, uAtlas_ = -1;
    float bakePx_ = 64.f, ascent_ = 0;
};
