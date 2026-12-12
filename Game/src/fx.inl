// 0.12.8: Zumiez FX build - a runtime .fx effect loader (ReShade-style), included from main.cpp.
//
// Every effect is a text file in assets/Shaders/*.fx written in GLSL ES 3.0 with ReShade-style uniforms:
//
//     #technique Vibrance                     the ReShade technique name (as used in ReShadePreset.ini)
//     #pragma mips                            the effect samples blurred mip levels (texLod)
//     uniform float Vibrance = 0.15;          defaults are allowed (stripped and set from C++), names match ReShade
//     uniform vec3 VibranceRGBBalance = vec3(1.0, 1.0, 1.0);
//     vec3 fx(vec3 c, vec2 uv) { ... }        per-pixel (point) effect: gets the colour, returns the new colour
//     vec3 fx(vec2 uv) { ... }                neighbourhood effect: reads the image with tex(uv) / texLod(uv, lod)
//
// A preset is a ReShade preset .ini (assets/Shaders/Presets/*.ini): "Techniques=Name@File.fx,..." gives the
// effects in order, and the "[File.fx]" sections the uniform values. Techniques that have no port are skipped.
//
// Speed: consecutive per-pixel effects are fused into the pass of the effect before them, so a preset of
// 12 effects is only a handful of full-screen passes. Every top-level name in a file is prefixed (E3_Vibrance)
// so the effects can share one shader.

#include <map>
#include <cctype>

namespace zfx {

struct Uni { std::string name, type; int n = 1; float def[4] = { 0, 0, 0, 0 }; bool isInt = false; };
struct Effect {
    std::string file, technique, body;   // body: the source with uniform defaults removed
    bool point = false, mips = false;
    std::vector<Uni> unis;
    std::vector<std::string> names;      // top-level names to prefix
};
struct Pass { GLuint prog = 0; bool mips = false; };

static std::vector<Effect> g_lib;        // every .fx in assets/Shaders
static std::vector<Pass> g_passes;       // the compiled chain of the current preset
static int g_builtFor = -1;
static GLuint g_tex[3] = { 0, 0, 0 }, g_fbo[3] = { 0, 0, 0 };   // 0: the frame before the effects, 1 / 2: ping-pong
static int g_w = 0, g_h = 0;
static std::string g_lastLog;

static const char* kPresetFiles[] = { "", "Shaders/Presets/Zumiez.ini", "Shaders/Presets/OnceHuman.ini", "Shaders/Presets/ImprovedVisual.ini" };

static std::string Str(const std::vector<uint8_t>& d) { return std::string(d.begin(), d.end()); }
static std::string Trim(std::string s)
{
    while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t' || s.back() == '\n')) s.pop_back();
    size_t i = 0; while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}
static bool IdChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

// parse "1.0, 2" or "vec3(1.0, 2.0, 3.0)" into up to 4 floats
static int ParseNums(const std::string& s, float* out)
{
    int n = 0; const char* p = s.c_str();
    while (*p && n < 4) {
        if (std::isdigit((unsigned char)*p) || *p == '-' || *p == '.' || *p == '+') {
            char* e = nullptr; const float v = std::strtof(p, &e);
            if (e == p) { ++p; continue; }
            out[n++] = v; p = e;
        } else if (std::isalpha((unsigned char)*p)) { while (IdChar(*p)) ++p; }   // skip vec3 / true
        else ++p;
    }
    if (n == 0 && s.find("true") != std::string::npos) { out[0] = 1.f; n = 1; }
    return n;
}

static bool ParseEffect(const std::string& file, const std::string& src, Effect& e)
{
    e.file = file; e.technique = file.substr(0, file.size() - 3);
    std::string body; size_t pos = 0;
    while (pos <= src.size()) {
        size_t nl = src.find('\n', pos); if (nl == std::string::npos) nl = src.size();
        std::string line = src.substr(pos, nl - pos); pos = nl + 1;
        const std::string t = Trim(line);
        if (t.rfind("#technique", 0) == 0) { e.technique = Trim(t.substr(10)); body += "\n"; continue; }
        if (t.rfind("#pragma mips", 0) == 0) { e.mips = true; body += "\n"; continue; }
        if (t.rfind("uniform ", 0) == 0) {
            // uniform <type> <name> [= value];   (any // comment after it is kept as documentation only)
            std::string decl = t.substr(8); const size_t sc = decl.find(';'); if (sc != std::string::npos) decl = decl.substr(0, sc);
            const size_t eq = decl.find('=');
            std::string lhs = Trim(eq == std::string::npos ? decl : decl.substr(0, eq));
            const size_t sp = lhs.find_last_of(" \t"); if (sp == std::string::npos) continue;
            Uni u; u.type = Trim(lhs.substr(0, sp)); u.name = Trim(lhs.substr(sp + 1));
            u.n = u.type == "vec2" || u.type == "ivec2" ? 2 : u.type == "vec3" ? 3 : u.type == "vec4" ? 4 : 1;
            u.isInt = u.type == "int" || u.type == "bool";
            if (u.type == "bool") u.type = "int";
            if (eq != std::string::npos) ParseNums(decl.substr(eq + 1), u.def);
            e.unis.push_back(u); e.names.push_back(u.name);
            body += "uniform " + u.type + " " + u.name + ";\n";
            continue;
        }
        // top-level functions / constants (column 0): "vec3 name(" or "const float name ="
        if (!line.empty() && std::isalpha((unsigned char)line[0])) {
            std::string l = line; if (l.rfind("const ", 0) == 0) l = l.substr(6);
            const size_t sp = l.find(' ');
            if (sp != std::string::npos) {
                size_t a = sp + 1; while (a < l.size() && l[a] == ' ') ++a;
                size_t b = a; while (b < l.size() && IdChar(l[b])) ++b;
                if (b > a) {
                    const std::string nm = l.substr(a, b - a);
                    if (std::find(e.names.begin(), e.names.end(), nm) == e.names.end()) e.names.push_back(nm);
                    if (nm == "fx" && l.find("vec3 fx(vec3") != std::string::npos) e.point = true;
                }
            }
        }
        body += line + "\n";
    }
    e.body = body;
    return std::find(e.names.begin(), e.names.end(), "fx") != e.names.end();
}

// whole-word rename of every listed name to P_name
static std::string Prefix(const std::string& src, const std::vector<std::string>& names, const std::string& P)
{
    std::string out; out.reserve(src.size() + 256);
    size_t i = 0;
    while (i < src.size()) {
        if (IdChar(src[i]) && (i == 0 || !IdChar(src[i - 1]))) {
            size_t j = i; while (j < src.size() && IdChar(src[j])) ++j;
            const std::string w = src.substr(i, j - i);
            if (!std::isdigit((unsigned char)w[0]) && std::find(names.begin(), names.end(), w) != names.end()) out += P + w;
            else out += w;
            i = j;
        } else out += src[i++];
    }
    return out;
}

static const char* kPrologue = R"(#version 300 es
precision highp float;
uniform sampler2D uSrc; uniform sampler2D uBase;
uniform vec2 uTexel; uniform float uTime; uniform float uMix; uniform int uLast;
in vec2 vUV; out vec4 oCol;
#define BUFFER_RCP_WIDTH uTexel.x
#define BUFFER_RCP_HEIGHT uTexel.y
#define BUFFER_PIXEL_SIZE uTexel
#define BUFFER_SCREEN_SIZE (1.0 / uTexel)
#define saturate(x) clamp(x, 0.0, 1.0)
#define lerp mix
#define frac fract
vec3 tex(vec2 uv) { return texture(uSrc, uv).rgb; }
vec3 texLod(vec2 uv, float l) { return textureLod(uSrc, uv, l).rgb; }
vec3 texOff(vec2 uv, vec2 px) { return texture(uSrc, uv + px * uTexel).rgb; }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
float hash12(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
vec3 rgb2hsv(vec3 c) { vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0); vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r)); float d = q.x - min(q.w, q.y);
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + 1e-10)), d / (q.x + 1e-10), q.x); }
vec3 hsv2rgb(vec3 c) { vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0); return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y); }
)";

static void SetUni(GLuint prog, const std::string& name, const Uni& u, const float* v)
{
    const GLint loc = glGetUniformLocation(prog, name.c_str());
    if (loc < 0) return;
    if (u.isInt) {
        if (u.n == 1) glUniform1i(loc, (int)std::lround(v[0]));
        else glUniform2i(loc, (int)std::lround(v[0]), (int)std::lround(v[1]));
        return;
    }
    switch (u.n) { case 1: glUniform1f(loc, v[0]); break; case 2: glUniform2f(loc, v[0], v[1]); break;
                   case 3: glUniform3f(loc, v[0], v[1], v[2]); break; default: glUniform4f(loc, v[0], v[1], v[2], v[3]); }
}

static void LoadLibrary()
{
    if (!g_lib.empty()) return;
    const std::string idx = Str(LoadAsset("Shaders/index.txt"));
    size_t pos = 0;
    while (pos < idx.size()) {
        size_t nl = idx.find('\n', pos); if (nl == std::string::npos) nl = idx.size();
        const std::string f = Trim(idx.substr(pos, nl - pos)); pos = nl + 1;
        if (f.size() < 4 || f[0] == '#') continue;
        const std::vector<uint8_t> d = LoadAsset("Shaders/" + f);
        if (d.empty()) continue;
        Effect e;
        if (ParseEffect(f, Str(d), e)) g_lib.push_back(std::move(e));
        else ZLOG("fx: %s has no fx() function", f.c_str());
    }
    ZLOG("fx: %d .fx effects in assets/Shaders", (int)g_lib.size());
}

static const Effect* Find(const std::string& technique, const std::string& file)
{
    for (const Effect& e : g_lib) if (e.technique == technique) return &e;
    for (const Effect& e : g_lib) if (e.file == file) return &e;
    return nullptr;
}

// one ReShade preset .ini -> ordered effects + values
struct Use { const Effect* e; std::map<std::string, std::string> vals; };
static std::vector<Use> ReadPreset(const std::string& path)
{
    std::vector<Use> out;
    const std::string s = Str(LoadAsset(path));
    std::map<std::string, std::map<std::string, std::string>> sec;
    std::string techniques, cur;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t nl = s.find('\n', pos); if (nl == std::string::npos) nl = s.size();
        const std::string l = Trim(s.substr(pos, nl - pos)); pos = nl + 1;
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { cur = l.substr(1, l.find(']') - 1); continue; }
        const size_t eq = l.find('='); if (eq == std::string::npos) continue;
        const std::string k = Trim(l.substr(0, eq)), v = Trim(l.substr(eq + 1));
        if (cur.empty() && k == "Techniques") techniques = v;
        else if (!cur.empty()) sec[cur][k] = v;
    }
    size_t p = 0;
    while (p < techniques.size()) {
        size_t c = techniques.find(',', p); if (c == std::string::npos) c = techniques.size();
        const std::string t = Trim(techniques.substr(p, c - p)); p = c + 1;
        const size_t at = t.find('@');
        const std::string tech = at == std::string::npos ? t : t.substr(0, at), file = at == std::string::npos ? t + ".fx" : t.substr(at + 1);
        const Effect* e = Find(tech, file);
        if (!e) { ZLOG("fx: %s has no port yet, skipped", t.c_str()); continue; }
        out.push_back({ e, sec[file] });
    }
    return out;
}

static void Clear()
{
    for (Pass& p : g_passes) if (p.prog) glDeleteProgram(p.prog);
    g_passes.clear();
}

static void Build(int preset)
{
    Clear(); g_builtFor = preset;
    if (preset <= 0 || preset >= (int)(sizeof kPresetFiles / sizeof *kPresetFiles)) return;
    LoadLibrary();
    const std::vector<Use> uses = ReadPreset(kPresetFiles[preset]);
    // group: a neighbourhood effect starts a pass, per-pixel effects join the current pass
    std::vector<std::vector<int>> groups;
    for (int i = 0; i < (int)uses.size(); ++i) {
        if (groups.empty() || !uses[i].e->point) groups.push_back({});
        groups.back().push_back(i);
    }
    for (const auto& grp : groups) {
        std::string src = kPrologue, main = "void main() {\n    vec2 uv = vUV;\n";
        bool mips = false; bool first = true;
        for (int i : grp) {
            const Effect& e = *uses[i].e; const std::string P = "E" + std::to_string(i) + "_";
            src += "// ---- " + e.file + "\n" + Prefix(e.body, e.names, P) + "\n";
            mips = mips || e.mips;
            if (first && e.point) main += "    vec3 c = tex(uv);\n";
            if (e.point) main += "    c = " + P + "fx(c, uv);\n";
            else main += "    vec3 c = " + P + "fx(uv);\n";
            first = false;
        }
        main += "    c = clamp(c, 0.0, 1.0);\n    if (uLast == 1) c = mix(texture(uBase, uv).rgb, c, uMix);\n    oCol = vec4(c, 1.0);\n}\n";
        src += main;
        Pass pass; pass.mips = mips;
        pass.prog = LinkProgram(kPostVS, src.c_str());
        GLint ok = 0; glGetProgramiv(pass.prog, GL_LINK_STATUS, &ok);
        if (!ok) { ZERR("fx: pass with %s failed to build", uses[grp[0]].e->file.c_str()); glDeleteProgram(pass.prog); continue; }
        glUseProgram(pass.prog);
        for (int i : grp) {
            const Use& u = uses[i]; const std::string P = "E" + std::to_string(i) + "_";
            for (const Uni& un : u.e->unis) {
                float v[4] = { un.def[0], un.def[1], un.def[2], un.def[3] };
                auto it = u.vals.find(un.name);
                if (it != u.vals.end()) { float w[4]; const int n = ParseNums(it->second, w); for (int k = 0; k < n && k < 4; ++k) v[k] = w[k]; }
                SetUni(pass.prog, P + un.name, un, v);
            }
        }
        g_passes.push_back(pass);
    }
    ZLOG("fx: preset %d -> %d effects in %d passes", preset, (int)uses.size(), (int)g_passes.size());
}

static void EnsureTargets(int w, int h)
{
    if (g_tex[0] && g_w == w && g_h == h) return;
    if (g_tex[0]) { glDeleteFramebuffers(3, g_fbo); glDeleteTextures(3, g_tex); }
    g_w = w; g_h = h;
    const int levels = 1 + (int)std::floor(std::log2((float)std::max(w, h)));
    glGenTextures(3, g_tex); glGenFramebuffers(3, g_fbo);
    for (int i = 0; i < 3; ++i) {
        glBindTexture(GL_TEXTURE_2D, g_tex[i]);
        glTexStorage2D(GL_TEXTURE_2D, std::min(levels, 6), GL_RGBA8, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex[i], 0);
    }
}

// is a chain active this frame? (builds it when the preset changed)
static bool Active(int preset)
{
    if (preset != g_builtFor) Build(preset);
    return !g_passes.empty();
}
static GLuint InputFbo(int w, int h) { EnsureTargets(w, h); return g_fbo[0]; }

// run the chain: g_tex[0] holds the post-processed frame; the last pass draws into outFbo (viewport ow x oh)
static void Run(GLuint outFbo, int ow, int oh, float mixAmt, float time)
{
    int src = 0;
    for (size_t i = 0; i < g_passes.size(); ++i) {
        const Pass& p = g_passes[i];
        const bool last = i + 1 == g_passes.size();
        const int dst = src == 1 ? 2 : 1;
        if (last) { glBindFramebuffer(GL_FRAMEBUFFER, outFbo); glViewport(0, 0, ow, oh); }
        else { glBindFramebuffer(GL_FRAMEBUFFER, g_fbo[dst]); glViewport(0, 0, g_w, g_h); }
        glUseProgram(p.prog);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_tex[0]);   // the frame before any effect
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g_tex[src]);
        if (p.mips) { glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); }
        else glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glUniform1i(glGetUniformLocation(p.prog, "uSrc"), 0);
        glUniform1i(glGetUniformLocation(p.prog, "uBase"), 1);
        glUniform2f(glGetUniformLocation(p.prog, "uTexel"), 1.f / g_w, 1.f / g_h);
        glUniform1f(glGetUniformLocation(p.prog, "uTime"), time);
        glUniform1f(glGetUniformLocation(p.prog, "uMix"), mixAmt);
        glUniform1i(glGetUniformLocation(p.prog, "uLast"), last ? 1 : 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        src = dst;   // g_tex[0] stays the untouched base for the final mix
    }
    glActiveTexture(GL_TEXTURE0);
}

} // namespace zfx
