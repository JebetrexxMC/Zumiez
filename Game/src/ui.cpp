// Zumiez - UI implementation.
#define STB_TRUETYPE_IMPLEMENTATION
#include "ui.h"
#include "gl_util.h"
#include "shaders.h"
#include <cmath>
#include <cstring>
#include <algorithm>

static constexpr int kAtlas = 1024, kAtlasH = 2048;
// atlas regions (pixels): font rows 0..879, disc 128x128 at (0,896), ring at (128,896), white at (300..307, 896..903),
// icons: 10 x 10 cells of 96 px from (0,1024)
static constexpr float kDiscU0 = 0.f / kAtlas, kDiscV0 = 896.f / kAtlasH, kDiscSz = 128.f / kAtlas, kDiscSzV = 128.f / kAtlasH;
static constexpr float kRingU0 = 128.f / kAtlas;
static constexpr float kWhiteU = 304.f / kAtlas, kWhiteV = 900.f / kAtlasH;
static constexpr int kIconCell = 96, kIconCols = 10, kIconY = 1024;

bool UI::Init(const std::vector<uint8_t>& ttf, const uint8_t* icons, int iw, int ih)
{
    std::vector<uint8_t> px((size_t)kAtlas * kAtlasH, 0);
    stbtt_fontinfo fi;
    if (ttf.empty() || !stbtt_InitFont(&fi, ttf.data(), 0)) return false;
    int asc, desc, gap; stbtt_GetFontVMetrics(&fi, &asc, &desc, &gap);
    ascent_ = asc * stbtt_ScaleForPixelHeight(&fi, bakePx_);
    if (stbtt_BakeFontBitmap(ttf.data(), 0, bakePx_, px.data(), kAtlas, 880, 32, 96, chars_) <= 0) ZLOG("font atlas full");
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
            float d = std::sqrt((x - 63.5f) * (x - 63.5f) + (y - 63.5f) * (y - 63.5f));
            px[(size_t)(896 + y) * kAtlas + x] = (uint8_t)(clampf(63.f - d, 0.f, 1.f) * 255);
            float ring = 1.f - clampf(std::fabs(d - 59.f) - 3.f, 0.f, 1.f);
            px[(size_t)(896 + y) * kAtlas + 128 + x] = (uint8_t)(ring * 255);
        }
    for (int y = 896; y < 904; ++y) for (int x = 300; x < 308; ++x) px[(size_t)y * kAtlas + x] = 255;
    if (icons)
        for (int y = 0; y < std::min(ih, kAtlasH - kIconY); ++y)
            std::memcpy(&px[(size_t)(kIconY + y) * kAtlas], icons + (size_t)y * iw, (size_t)std::min(iw, kAtlas));

    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlas, kAtlasH, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    prog_ = LinkProgram(kUiVS, kUiFS);
    uScreen_ = glGetUniformLocation(prog_, "uScreen");
    uAtlas_ = glGetUniformLocation(prog_, "uAtlas");
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(UIVert), (void*)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(UIVert), (void*)16);
    glBindVertexArray(0);
    return true;
}

void UI::Destroy()
{
    if (prog_) glDeleteProgram(prog_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (tex_) glDeleteTextures(1, &tex_);
    prog_ = vbo_ = vao_ = tex_ = 0;
}

void UI::Begin(float w, float h) { W = w; H = h; S = h / 1080.f; verts_.clear(); }

void UI::End() { Flush(); taps.clear(); }

void UI::Flush()
{
    if (!verts_.empty()) {
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(prog_);
        glUniform2f(uScreen_, W, H);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex_); glUniform1i(uAtlas_, 0);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, verts_.size() * sizeof(UIVert), verts_.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)verts_.size());
        glBindVertexArray(0);
        glDisable(GL_BLEND);
        verts_.clear();
    }
}

void UI::Icon(int id, const Rect& r, Col c) { IconFill(id, r, 1.f, c); }
void UI::IconFill(int id, const Rect& r, float frac, Col c)
{
    frac = clampf(frac, 0.f, 1.f);
    if (frac <= 0.f) return;
    const float cx = (float)((id % kIconCols) * kIconCell), cy = (float)(kIconY + (id / kIconCols) * kIconCell);
    const float u0 = cx / kAtlas, u1 = (cx + kIconCell) / kAtlas, v0 = cy / kAtlasH, v1 = (cy + kIconCell) / kAtlasH;
    // glyphs sit 4 px inside the cell; fill level measured over the glyph box
    const float pad = 4.f / kIconCell;
    const float f = pad + (1.f - 2.f * pad) * frac;
    const float y0 = r.y + r.h * (1.f - f);
    Quad(r.x, y0, r.x + r.w, r.y + r.h, u0, v1 - (v1 - v0) * f, u1, v1, c);
}

void UI::Quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Col c)
{
    UIVert a{ x0, y0, u0, v0, c }, b{ x1, y0, u1, v0, c }, cc{ x1, y1, u1, v1, c }, d{ x0, y1, u0, v1, c };
    verts_.insert(verts_.end(), { a, b, cc, a, cc, d });
}
void UI::RectF(const Rect& r, Col c) { Quad(r.x, r.y, r.x + r.w, r.y + r.h, kWhiteU, kWhiteV, kWhiteU, kWhiteV, c); }
void UI::Frame(const Rect& r, float t, Col c)
{
    RectF({ r.x, r.y, r.w, t }, c); RectF({ r.x, r.y + r.h - t, r.w, t }, c);
    RectF({ r.x, r.y + t, t, r.h - 2 * t }, c); RectF({ r.x + r.w - t, r.y + t, t, r.h - 2 * t }, c);
}
void UI::Disc(float cx, float cy, float r, Col c) { Quad(cx - r, cy - r, cx + r, cy + r, kDiscU0, kDiscV0, kDiscU0 + kDiscSz, kDiscV0 + kDiscSzV, c); }
void UI::Ring(float cx, float cy, float r, Col c) { Quad(cx - r, cy - r, cx + r, cy + r, kRingU0, kDiscV0, kRingU0 + kDiscSz, kDiscV0 + kDiscSzV, c); }
void UI::Tri(float x0, float y0, float x1, float y1, float x2, float y2, Col c)
{
    verts_.push_back({ x0, y0, kWhiteU, kWhiteV, c }); verts_.push_back({ x1, y1, kWhiteU, kWhiteV, c }); verts_.push_back({ x2, y2, kWhiteU, kWhiteV, c });
}

float UI::TextW(const std::string& s, float size) const
{
    float w = 0, k = size / bakePx_;
    for (unsigned char ch : s) if (ch >= 32 && ch < 128) w += chars_[ch - 32].xadvance * k;
    return w;
}
void UI::Text(float x, float y, float size, const std::string& s, Col c, int align)
{
    const float k = size / bakePx_;
    if (align == 1) x -= TextW(s, size) * 0.5f; else if (align == 2) x -= TextW(s, size);
    float pen = 0;
    const float base = y + ascent_ * k;
    for (unsigned char ch : s) {
        if (ch < 32 || ch >= 128) continue;
        const stbtt_bakedchar& b = chars_[ch - 32];
        const float x0 = x + pen + b.xoff * k, y0 = base + b.yoff * k;
        const float x1 = x0 + (b.x1 - b.x0) * k, y1 = y0 + (b.y1 - b.y0) * k;
        Quad(x0, y0, x1, y1, b.x0 / (float)kAtlas, b.y0 / (float)kAtlasH, b.x1 / (float)kAtlas, b.y1 / (float)kAtlasH, c);
        pen += b.xadvance * k;
    }
}

bool UI::Tapped(const Rect& r)
{
    for (auto& t : taps) if (!t.used && r.in(t.x, t.y)) { t.used = true; return true; }
    return false;
}
bool UI::Held(const Rect& r) const
{
    for (auto& d : downs) if (r.in(d.x, d.y)) return true;
    return false;
}
