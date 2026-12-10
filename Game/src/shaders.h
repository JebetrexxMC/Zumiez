// Zumiez - GLSL ES 3.00 shaders.
#pragma once

// ---------------------------------------------------------------- skinned characters
static const char* kSkinVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec4 aNrm;
layout(location=2) in vec2 aUV;
layout(location=3) in vec4 aBone;
layout(location=4) in vec4 aW;
uniform vec4 uBones[159];          // 53 bones x mat3x4 rows
uniform mat4 uModel;
uniform mat4 uVP;
uniform mat4 uLightVP;
out vec3 vWPos; out vec3 vN; out vec2 vUV; out vec4 vLPos;
vec3 sk(vec3 p, float w, int b, out vec3 n, vec3 nn) {
    vec4 r0 = uBones[b*3], r1 = uBones[b*3+1], r2 = uBones[b*3+2];
    vec4 h = vec4(p, 1.0);
    n = vec3(dot(r0.xyz, nn), dot(r1.xyz, nn), dot(r2.xyz, nn)) * w;
    return vec3(dot(r0, h), dot(r1, h), dot(r2, h)) * w;
}
void main() {
    vec3 p = vec3(0.0), n = vec3(0.0), tn;
    vec3 nn = aNrm.xyz;
    p += sk(aPos, aW.x, int(aBone.x), tn, nn); n += tn;
    p += sk(aPos, aW.y, int(aBone.y), tn, nn); n += tn;
    p += sk(aPos, aW.z, int(aBone.z), tn, nn); n += tn;
    p += sk(aPos, aW.w, int(aBone.w), tn, nn); n += tn;
    vec4 wp = uModel * vec4(p, 1.0);
    vWPos = wp.xyz;
    vN = mat3(uModel) * n;
    vUV = aUV;
    vLPos = uLightVP * wp;
    gl_Position = uVP * wp;
}
)";

static const char* kShadowFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uTex; uniform int uFlags;
in vec2 vUV;
void main() { if ((uFlags & 1) != 0 && texture(uTex, vUV).a < 0.5) discard; }
)";

// Shared lighting for characters and terrain (sun + hemisphere ambient + fog + ACES).
#define ZLIGHT_COMMON R"(
uniform vec3 uSunDir; uniform vec3 uSunCol; uniform vec3 uSkyCol; uniform vec3 uGndCol;
uniform vec3 uCamPos; uniform vec3 uFogCol; uniform float uFogDen;
uniform highp sampler2DShadow uShadow; uniform float uShadowW; uniform float uShadowOn; uniform float uShadowTexel; uniform int uShadowTaps;
float shadowAt(vec4 lp, float nl) {
    if (uShadowOn < 0.5 || uShadowW < 0.01) return 1.0;
    vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
    if (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0 || c.z > 1.0) return 1.0;
    float bias = 0.0008 + 0.0025 * (1.0 - clamp(nl, 0.0, 1.0));
    c.z -= bias;
    float s = 0.0;
    if (uShadowTaps <= 1) return mix(1.0, texture(uShadow, c), uShadowW);
    float t = uShadowTexel;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
        s += texture(uShadow, vec3(c.xy + vec2(float(x), float(y)) * t, c.z));
    return mix(1.0, s / 9.0, uShadowW);
}
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 finish(vec3 col, vec3 wpos) {
    float d = length(wpos - uCamPos);
    float f = 1.0 - exp(-d * uFogDen);
    f = max(f, smoothstep(0.72, 0.98, d * uFogDen / 1.9));     // fully hazed at the streaming edge: no hard cut
    col = mix(col, uFogCol, clamp(f, 0.0, 1.0));
    return pow(aces(col * 0.85), vec3(1.0 / 2.2));
}
)"

static const char* kSkinFS = "#version 300 es\nprecision highp float;\n" ZLIGHT_COMMON R"(
uniform sampler2D uTex; uniform sampler2D uNrm; uniform float uHasNrm; uniform int uFlags;
in vec3 vWPos; in vec3 vN; in vec2 vUV; in vec4 vLPos;
out vec4 oCol;
float hh(vec2 p) { p = fract(p * vec2(443.897, 441.423)); p += dot(p, p.yx + 19.19); return fract((p.x + p.y) * p.x); }
float vnz(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hh(i), hh(i + vec2(1, 0)), f.x), mix(hh(i + vec2(0, 1)), hh(i + vec2(1, 1)), f.x), f.y); }
void main() {
    vec4 tex = texture(uTex, vUV);
    if ((uFlags & 1) != 0 && tex.a < 0.42) discard;
    // eyes: the cornea shell maps onto the dark corner of the eye texture; drop it so the iris and sclera show
    if ((uFlags & 8) != 0 && vUV.x > 0.86 && vUV.y > 0.86) discard;
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = -N;
    if (uHasNrm > 0.5) {
        vec3 dp1 = dFdx(vWPos), dp2 = dFdy(vWPos); vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
        vec3 p2 = cross(dp2, N), p1 = cross(N, dp1);
        vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
        float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-12));
        vec3 tn = texture(uNrm, vUV).xyz * 2.0 - 1.0;
        N = normalize(mat3(T * im, -B * im, N) * tn);
    }
    float pore = 0.0;
    if ((uFlags & 2) != 0) {                // skin pores and fine wrinkles as a micro normal (only up close)
        float near = 1.0 - smoothstep(0.6, 3.5, length(uCamPos - vWPos));
        if (near > 0.0) {
            vec2 q = vUV * 900.0;
            float e = 0.35;
            float c0 = vnz(q), cx = vnz(q + vec2(e, 0.0)), cy = vnz(q + vec2(0.0, e));
            vec3 dp1 = dFdx(vWPos), dp2 = dFdy(vWPos);
            vec3 T = normalize(dp1 - N * dot(N, dp1)), B = normalize(cross(N, T));
            N = normalize(N + (T * (cx - c0) + B * (cy - c0)) * 0.3 * near);
            pore = (1.0 - c0) * near;
        }
    }
    vec3 alb = pow(tex.rgb, vec3(2.2));
    if ((uFlags & 8) != 0) { float l = dot(alb, vec3(0.3, 0.59, 0.11)); alb = mix(vec3(l), alb, 0.55) * vec3(0.85, 0.9, 1.0) + vec3(0.0, 0.004, 0.006); }
    vec3 L = normalize(uSunDir), V = normalize(uCamPos - vWPos), H = normalize(L + V);
    float nl = dot(N, L);
    float sh = shadowAt(vLPos, nl);
    vec3 diff;
    float spec, rough;
    if ((uFlags & 2) != 0) {                 // skin: wrap light + subsurface tint
        float w = (nl + 0.45) / 1.45;
        float sss = max(w, 0.0);
        diff = uSunCol * (sss * sh) * vec3(1.0, 0.92, 0.86);
        diff += uSunCol * vec3(0.30, 0.07, 0.035) * max(1.0 - abs(nl), 0.0) * 0.7 * mix(0.35, 1.0, sh);   // blood under the skin
        float back = pow(max(dot(V, -L), 0.0), 4.0) * 0.18;                                            // light through ears / nose
        diff += uSunCol * vec3(0.5, 0.12, 0.05) * back;
        rough = 0.42 + pore * 0.15; spec = 0.028;
    } else if ((uFlags & 8) != 0) {         // eyes: wet, a little self lit so they never go black
        diff = uSunCol * max(nl, 0.0) * sh + vec3(0.05); rough = 0.05; spec = 0.2;
    } else if ((uFlags & 1) != 0) {         // hair: Kajiya-ish soft
        diff = uSunCol * (max(nl * 0.7 + 0.3, 0.0) * sh); rough = 0.35; spec = 0.04;
    } else {                                  // cloth
        diff = uSunCol * max(nl, 0.0) * sh; rough = 0.8; spec = 0.02;
    }
    float sp = pow(max(dot(N, H), 0.0), 2.0 / (rough * rough * rough + 0.002));
    float fres = spec + (1.0 - spec) * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5);
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * 0.12;
    vec3 col = alb * (diff + amb) + uSunCol * sp * fres * sh * (1.0 - rough) * 0.6 + amb * rim;
    if ((uFlags & 2) != 0) {                // second, wider skin lobe (oily sheen)
        float sp2 = pow(max(dot(N, H), 0.0), 18.0);
        col += uSunCol * sp2 * fres * sh * 0.05 * (1.0 - pore * 0.6);
    }
    if ((uFlags & 8) != 0) col += uSunCol * pow(max(dot(N, H), 0.0), 900.0) * sh * 1.5;   // catch light
    oCol = vec4(finish(col, vWPos), 0.0);
}
)";

// ---------------------------------------------------------------- terrain
static const char* kTerrainVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
uniform mat4 uVP; uniform mat4 uLightVP;
out vec3 vWPos; out vec3 vN; out vec4 vLPos;
void main() { vWPos = aPos; vN = aNrm; vLPos = uLightVP * vec4(aPos, 1.0); gl_Position = uVP * vec4(aPos, 1.0); }
)";

static const char* kTerrainFS = "#version 300 es\nprecision highp float;\n" ZLIGHT_COMMON R"(
in vec3 vWPos; in vec3 vN; in vec4 vLPos;
out vec4 oCol;
float h21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vn(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
float fbm(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 4; ++i) { s += a * vn(p); p *= 2.03; a *= 0.5; } return s; }
void main() {
    vec3 N = normalize(vN);
    vec2 p = vWPos.xz;
    float n1 = fbm(p * 0.08), n2 = fbm(p * 0.9), n3 = vn(p * 7.0);
    float slope = 1.0 - N.y;
    float dist = length(vWPos - uCamPos);
    vec3 grass = mix(vec3(0.060, 0.095, 0.028), vec3(0.135, 0.150, 0.055), n1);
    grass = mix(grass, vec3(0.15, 0.125, 0.065), smoothstep(0.5, 0.8, fbm(p * 0.02)) * 0.75);
    grass *= 0.78 + 0.44 * n2;
    // close-range detail: clumps and blade speckle, faded out with distance
    float near = 1.0 - smoothstep(6.0, 40.0, dist);
    float clump = vn(p * 2.3) * 0.6 + vn(p * 6.1) * 0.4;
    float blade = h21(floor(p * 38.0)) * 0.55 + h21(floor(p * 17.0 + 3.1)) * 0.45;
    grass *= mix(1.0, 0.72 + 0.5 * clump * (0.6 + 0.7 * blade), near);
    grass = mix(grass, vec3(0.17, 0.15, 0.08), near * smoothstep(0.82, 0.98, blade) * 0.5);
    vec3 dirt = mix(vec3(0.20, 0.15, 0.10), vec3(0.30, 0.24, 0.17), n2) * mix(1.0, 0.75 + 0.5 * n3, near);
    vec3 rock = mix(vec3(0.23, 0.22, 0.21), vec3(0.38, 0.36, 0.33), n1) * (0.75 + 0.5 * n3);
    vec3 snow = vec3(0.82, 0.85, 0.9) * (0.92 + 0.08 * n2);
    float tDirt = smoothstep(0.12, 0.22, slope + (n2 - 0.5) * 0.12);
    float tRock = smoothstep(0.26, 0.40, slope + (n1 - 0.5) * 0.15);
    float tSnow = smoothstep(120.0, 150.0, vWPos.y + n1 * 25.0) * (1.0 - smoothstep(0.45, 0.6, slope));
    vec3 alb = mix(grass, dirt, tDirt);
    alb = mix(alb, rock, tRock);
    alb = mix(alb, snow, tSnow);
    // micro normal variation
    vec2 e = vec2(0.15, 0.0);
    float g = (1.0 - tSnow) * 0.6;
    N = normalize(N + vec3(vn(p * 3.0 + e.xy) - vn(p * 3.0 - e.xy), 0.0, vn(p * 3.0 + e.yx) - vn(p * 3.0 - e.yx)) * g);
    vec3 L = normalize(uSunDir);
    float nl = max(dot(N, L), 0.0);
    float sh = shadowAt(vLPos, nl);
    vec3 amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5) * (0.85 + 0.15 * n2);
    vec3 V = normalize(uCamPos - vWPos), H = normalize(L + V);
    float sp = pow(max(dot(N, H), 0.0), 40.0) * (tSnow * 0.5 + tRock * 0.1);
    vec3 col = alb * (uSunCol * nl * sh + amb) + uSunCol * sp * sh;
    oCol = vec4(finish(col, vWPos), 0.0);
}
)";

// ---------------------------------------------------------------- sky
static const char* kSkyVS = R"(#version 300 es
out vec2 vNdc;
void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0; vNdc = p; gl_Position = vec4(p, 0.9999, 1.0); }
)";

// Volumetric clouds, rendered at reduced resolution into an RGBA8 target: rgb = in-scattered light / 4, a = transmittance.
// Cumulus layer 1400..2900 m: a weather map sets coverage, a Perlin-Worley 3D texture the shape, Worley octaves erode
// the edges (wispy bottoms, billowy tops). Each sample marches toward the sun / moon for self-shadowing (Beer + a
// multiple-scattering term), with a two-lobe Henyey-Greenstein phase for the silver lining.
static const char* kCloudFS = R"(#version 300 es
precision highp float;
precision highp sampler3D;
uniform mat4 uInvVP; uniform vec3 uCamPos; uniform vec3 uLightDir; uniform vec3 uLightCol;
uniform vec3 uZenith; uniform vec3 uFogCol; uniform float uNight; uniform float uTime;
uniform int uSteps; uniform int uLightSteps; uniform float uCoverage;
uniform sampler3D uNoise;
in vec2 vNdc; out vec4 oCol;
const float kBot = 1400.0, kTop = 2900.0;
float remap(float v, float l0, float h0, float l1, float h1) { return l1 + (v - l0) * (h1 - l1) / (h0 - l0); }
vec3 wind() { return vec3(uTime * 9.0, 0.0, uTime * 3.5); }
float weather(vec3 p) {
    vec3 q = vec3((p.xz + wind().xz * 0.5) * 0.000045, 0.31).xzy;
    float w = texture(uNoise, q).r;
    float w2 = texture(uNoise, vec3((p.xz - wind().xz * 0.2) * 0.00011, 0.73).xzy).g;
    return clamp(smoothstep(0.5 - uCoverage * 0.45, 0.95 - uCoverage * 0.3, w) * 0.85 + w2 * 0.25 - 0.1, 0.0, 1.0);
}
float density(vec3 p, bool detail) {
    float hf = (p.y - kBot) / (kTop - kBot);
    if (hf < 0.0 || hf > 1.0) return 0.0;
    float cov = weather(p);
    if (cov < 0.01) return 0.0;
    // cumulus profile: flat-ish base, rounded top; denser clouds reach higher
    float prof = smoothstep(0.0, 0.07, hf) * smoothstep(1.0, 0.2 + 0.6 * cov, hf);
    vec3 q = (p + wind()) * 0.00024;
    vec4 n = texture(uNoise, q);
    float wf = n.g * 0.625 + n.b * 0.25 + n.a * 0.125;
    float base = remap(n.r, wf - 1.0, 1.0, 0.0, 1.0) * prof;
    float d = clamp(remap(base, 1.0 - cov, 1.0, 0.0, 1.0), 0.0, 1.0) * cov;
    if (!detail || d <= 0.0) return d;
    vec3 dn = texture(uNoise, (p + wind() * 1.6) * 0.0019).gba;
    float df = dn.x * 0.625 + dn.y * 0.25 + dn.z * 0.125;
    df = mix(df, 1.0 - df, clamp(hf * 3.0, 0.0, 1.0));
    return clamp(remap(d, df * 0.32, 1.0, 0.0, 1.0), 0.0, 1.0);
}
float hg(float mu, float g) { float g2 = g * g; return (1.0 - g2) / pow(1.0 + g2 - 2.0 * g * mu, 1.5); }   // x 4 pi
void main() {
    vec4 a = uInvVP * vec4(vNdc, -1.0, 1.0), b = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
    if (d.y < 0.012) { oCol = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec3 ro = uCamPos;
    float t0 = (kBot - ro.y) / d.y, t1 = (kTop - ro.y) / d.y;
    if (t0 > 60000.0) { oCol = vec4(0.0, 0.0, 0.0, 1.0); return; }
    t1 = min(t1, t0 + 9000.0);
    float steps = float(uSteps);
    float dt = (t1 - t0) / steps;
    float jit = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float t = t0 + dt * jit;
    vec3 L = normalize(uLightDir);
    float mu = dot(d, L);
    float ph = mix(hg(mu, 0.7), hg(mu, -0.2), 0.35);
    float T = 1.0; vec3 acc = vec3(0.0);
    const float sigma = 0.032;
    for (int i = 0; i < 64; ++i) {
        if (i >= uSteps || T < 0.02) break;
        vec3 p = ro + d * t;
        float den = density(p, true);
        if (den > 0.002) {
            // light march toward the sun / moon
            float od = 0.0, ls = 70.0; vec3 lp = p;
            for (int j = 0; j < 6; ++j) {
                if (j >= uLightSteps) break;
                lp += L * ls;
                od += density(lp, false) * ls;
                ls *= 1.9;
            }
            float beer = exp(-od * sigma);
            float ms = exp(-od * sigma * 0.22) * 0.45;              // multiple scattering keeps thick clouds from going black
            float powder = 1.0 - exp(-den * 18.0);                   // dark edges facing the light
            float hf = (p.y - kBot) / (kTop - kBot);
            vec3 amb = mix(uFogCol * 0.45, uZenith * 1.25 + uFogCol * 0.35, hf) * (0.7 + 0.3 * hf);
            vec3 Ls = uLightCol * (beer * ph + ms) * mix(0.55, 1.0, powder) * 0.75 + amb;
            float s = den * sigma;
            float tr = exp(-s * dt);
            acc += T * Ls * (1.0 - tr);
            T *= tr;
        }
        t += dt;
    }
    // aerial perspective: far clouds melt into the horizon haze
    float fade = exp(-max(t0 - 3000.0, 0.0) / 22000.0) * smoothstep(0.012, 0.06, d.y);
    acc *= fade; T = mix(1.0, T, fade);
    oCol = vec4(sqrt(acc * 0.25), T);   // sqrt encode: no banding in dim night clouds
}
)";

static const char* kSkyFS = R"(#version 300 es
precision highp float;
precision highp sampler3D;
uniform mat4 uInvVP; uniform vec3 uSunDir; uniform vec3 uMoonDir; uniform vec3 uFogCol; uniform vec3 uZenith; uniform vec3 uSunCol;
uniform float uNight; uniform float uDay; uniform float uTime; uniform float uClouds; uniform vec3 uCamPos;
uniform float uStarRot; uniform sampler2D uCloudTex; uniform sampler3D uNoise;
in vec2 vNdc; out vec4 oCol;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float h31(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
vec3 h33(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.xxy + p.yxx) * p.zyx); }
// one layer of round stars: a star sits in some cells of a 3D grid around the sky sphere
vec3 starLayer(vec3 dir, float scale, float prob, float bright, float fw) {
    vec3 p = dir * scale;
    vec3 c = floor(p);
    float h = h31(c);
    if (h > prob) return vec3(0.0);
    vec3 sp = normalize(c + 0.25 + 0.5 * h33(c + 17.0)) * scale;   // star point on the sky sphere
    float dist = length(p - sp);
    float px = fw * scale * 0.6;                              // keep stars at least ~1 pixel wide (no flicker)
    float r = max(0.035, px);
    float e = h31(c + 5.0);
    float mag = pow(e, 5.0) * 3.0 + 0.25;                       // a few bright stars, many faint
    float I = mag * bright * exp(-dist * dist / (r * r)) * min(1.0, (0.035 * 0.035) / (r * r) * 4.0);
    float temp = h31(c + 9.0);
    vec3 col = temp < 0.3 ? vec3(0.70, 0.80, 1.00) : temp < 0.8 ? vec3(1.0, 0.97, 0.92) : vec3(1.0, 0.80, 0.58);
    float tw = 0.78 + 0.22 * sin(uTime * (2.0 + e * 6.0) + h * 80.0);
    return col * I * tw;
}
vec3 rotAxis(vec3 v, vec3 k, float a) { float c = cos(a), s = sin(a); return v * c + cross(k, v) * s + k * dot(k, v) * (1.0 - c); }
void main() {
    vec4 a = uInvVP * vec4(vNdc, -1.0, 1.0), b = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
    float fw = length(fwidth(d));                 // pixel footprint (radians), taken in uniform control flow
    float h = max(d.y, 0.0);
    vec3 col = mix(uFogCol, uZenith, pow(h, 0.45));
    vec3 S = normalize(uSunDir);
    float s = max(dot(d, S), 0.0);
    float sunUp = smoothstep(-0.05, 0.02, S.y);
    col += vec3(1.0, 0.7, 0.45) * (pow(s, 8.0) * 0.25 + pow(s, 64.0) * 0.6) * sunUp;
    vec3 sunDisc = vec3(18.0, 16.0, 13.0) * smoothstep(0.9994, 0.9997, s) * sunUp;
    // night sky: stars turning around the celestial pole (north, ~40 deg up), the Milky Way, the moon
    vec3 night = vec3(0.0);
    if (uNight > 0.01 && d.y > -0.02) {
        vec3 pole = normalize(vec3(0.0, 0.64, -0.77));
        vec3 sd = rotAxis(d, pole, uStarRot);
        float vis = uNight * smoothstep(-0.02, 0.18, d.y);
        vec3 mwN = normalize(vec3(0.35, 0.45, 0.82));
        float band = exp(-pow(dot(sd, mwN) / 0.16, 2.0));
        float dust = texture(uNoise, sd * 0.9 + 0.3).r;
        float glow = texture(uNoise, sd * 2.3).g;
        vec3 mw = vec3(0.55, 0.60, 0.80) * band * (0.35 + 0.65 * glow) * smoothstep(0.25, 0.75, dust) * 0.05;
        vec3 st = starLayer(sd, 160.0, 0.05, 1.2, fw) + starLayer(sd, 330.0, 0.07 + band * 0.12, 0.55, fw) + starLayer(sd.zxy, 620.0, 0.05 + band * 0.25, 0.3, fw);
        float ext = mix(0.35, 1.0, smoothstep(0.0, 0.35, d.y));     // fainter through the thick air near the horizon
        night = (st * ext + mw) * vis;
        vec3 M = normalize(uMoonDir);
        float m = dot(d, M);
        float disc = smoothstep(0.99955, 0.9997, m);
        if (disc > 0.0) {   // lunar maria
            vec3 tq = normalize(cross(M, vec3(0.0, 1.0, 0.0)));
            vec3 bq = cross(tq, M);
            vec2 uv = vec2(dot(d - M, tq), dot(d - M, bq)) * 40.0;
            float mar = texture(uNoise, vec3(uv * 0.9, 0.5)).r;
            disc *= 0.75 + 0.35 * smoothstep(0.7, 0.3, mar);
        }
        night += vec3(0.9, 0.92, 1.0) * disc * 2.5 * uNight + vec3(0.12, 0.14, 0.2) * pow(max(m, 0.0), 40.0) * uNight;
    }
    col += night + sunDisc;
    // volumetric clouds (reduced-resolution pass): sky * transmittance + in-scattered light
    if (uClouds > 0.5) {
        vec4 c = texture(uCloudTex, vNdc * 0.5 + 0.5);
        col = col * c.a + c.rgb * c.rgb * 4.0;
    }
    if (d.y < 0.0) col = mix(uFogCol, uFogCol * 0.8, min(-d.y * 4.0, 1.0));
    oCol = vec4(pow(aces(col * 0.85), vec3(1.0 / 2.2)), 1.0);
}
)";

// ---------------------------------------------------------------- post (color grading, FXAA, vignette)
static const char* kPostVS = R"(#version 300 es
out vec2 vUV;
void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUV = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
static const char* kPostFS = R"(#version 300 es
precision highp float;
uniform sampler2D uScene; uniform vec2 uTexel; uniform int uFxaa;
uniform float uBright; uniform float uContrast; uniform float uSat; uniform float uVignette;
uniform vec2 uSunUV; uniform float uRays; uniform int uRaySteps; uniform vec3 uRayCol;
in vec2 vUV; out vec4 oCol;
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 fxaa(vec2 uv) {
    vec3 rgbNW = texture(uScene, uv + vec2(-1, -1) * uTexel).rgb, rgbNE = texture(uScene, uv + vec2(1, -1) * uTexel).rgb;
    vec3 rgbSW = texture(uScene, uv + vec2(-1, 1) * uTexel).rgb, rgbSE = texture(uScene, uv + vec2(1, 1) * uTexel).rgb;
    vec3 rgbM = texture(uScene, uv).rgb;
    float lNW = lum(rgbNW), lNE = lum(rgbNE), lSW = lum(rgbSW), lSE = lum(rgbSE), lM = lum(rgbM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE))), lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float red = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);
    dir = clamp(dir * rcp, -8.0, 8.0) * uTexel;
    vec3 A = 0.5 * (texture(uScene, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uScene, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 B = A * 0.5 + 0.25 * (texture(uScene, uv - dir * 0.5).rgb + texture(uScene, uv + dir * 0.5).rgb);
    float lB = lum(B);
    return (lB < lMin || lB > lMax) ? A : B;
}
void main() {
    vec3 c = uFxaa != 0 ? fxaa(vUV) : texture(uScene, vUV).rgb;
    // sun rays (god rays): radial blur of the bright, open sky toward the sun; terrain, grass and the character
    // block it (alpha 0), so light shafts stream past hills, grass blades and the body at sunrise / sunset
    if (uRays > 0.001) {
        vec2 dlt = (uSunUV - vUV) / float(uRaySteps) * 0.92;
        vec2 uv = vUV;
        float jit = fract(sin(dot(vUV, vec2(12.9898, 78.233))) * 43758.5453);
        uv += dlt * jit;
        float acc = 0.0, w = 1.0;
        for (int i = 0; i < 48; ++i) {
            if (i >= uRaySteps) break;
            vec4 s = texture(uScene, uv);
            acc += s.a * smoothstep(0.45, 0.95, lum(s.rgb)) * w;
            w *= 0.965;
            uv += dlt;
        }
        acc /= float(uRaySteps);
        float r = length((vUV - uSunUV) * vec2(uTexel.y / uTexel.x, 1.0));
        c += uRayCol * acc * uRays * (0.6 + 0.4 / (1.0 + r * 6.0));
    }
    c = c * (0.6 + uBright * 0.8);
    c = (c - 0.5) * (0.6 + uContrast * 0.8) + 0.5;
    c = mix(vec3(lum(c)), c, uSat * 2.0);
    vec2 q = vUV - 0.5;
    c *= mix(1.0, 1.0 - dot(q, q) * 0.9, uVignette);
    oCol = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// ---------------------------------------------------------------- grass (instanced clumps, see grass.h)
static const char* kGrassVS = R"(#version 300 es
layout(location=0) in vec4 aBlade;     // base x, base z, t (0 root .. 1 tip), side (-1 / 1, 0 tip)
layout(location=1) in vec4 aShape;     // facing, lean, height mul, width mul
layout(location=2) in vec4 aInst;      // world x, y, z, variant + rotation fraction (-1 = none)
uniform mat4 uVP; uniform mat4 uLightVP; uniform vec3 uCamPos; uniform vec3 uPlayer;
uniform float uTime; uniform float uFar; uniform float uWidthMul;
out vec3 vWPos; out vec3 vN; out vec4 vLPos; out float vT; out float vVar; out float vRnd;
const float kH[7] = float[7](0.12, 0.20, 0.30, 0.42, 0.58, 0.78, 1.05);
void main() {
    if (aInst.w < 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vWPos = vec3(0.0); vN = vec3(0.0, 1.0, 0.0); vLPos = vec4(0.0); vT = 0.0; vVar = 0.0; vRnd = 0.0; return; }
    int vi = int(floor(aInst.w));
    float rot = fract(aInst.w) * 6.2831853;
    float cr = cos(rot), sr = sin(rot);
    float spread = 1.0 + float(vi) * 0.18;
    vec2 b = vec2(aBlade.x * cr - aBlade.y * sr, aBlade.x * sr + aBlade.y * cr) * spread;
    vec3 root = aInst.xyz + vec3(b.x, 0.0, b.y);
    float dist = length(root - uCamPos);
    float fade = 1.0 - smoothstep(uFar * 0.75, uFar, dist);
    float h = kH[vi] * aShape.z * fade;
    float t = aBlade.z;
    float f = aShape.x + rot;
    vec2 fd = vec2(cos(f), sin(f));
    vec2 out2 = length(b) > 1e-4 ? normalize(b) : fd;
    // bend: outward lean + wind gusts + pushed aside by the player
    float t2 = t * t;
    vec2 bend = out2 * aShape.y * 0.35;
    float gust = sin(uTime * 1.3 + aInst.x * 0.07 + aInst.z * 0.05) * 0.5 + 0.5;
    float wv = sin(uTime * 2.6 + aInst.x * 0.9 + aInst.z * 0.7 + aShape.x) * (0.25 + 0.45 * gust);
    bend += vec2(0.8, 0.45) * wv * 0.35 * (0.6 + 0.08 * float(vi));
    vec2 pd = root.xz - uPlayer.xz;
    float pl = length(pd);
    float push = (1.0 - smoothstep(0.25, 0.9, pl)) * step(abs(root.y - uPlayer.y), 1.5);
    bend += (pl > 1e-3 ? pd / pl : out2) * push * 1.4;
    float bl = length(bend);
    float sag = 1.0 / sqrt(1.0 + bl * bl * t2);         // keep the blade length while bending
    vec3 p = root + vec3(bend.x * h * t2, h * t * sag, bend.y * h * t2);
    float w = (0.010 + 0.0035 * float(vi)) * aShape.w * uWidthMul * pow(1.0 - t, 0.65);
    vec2 sd = vec2(-fd.y, fd.x);
    p.xz += sd * aBlade.w * w;
    vWPos = p;
    vN = normalize(vec3(fd.x, 0.0, fd.y) * 0.45 + vec3(bend.x, 0.0, bend.y) * 0.2 + vec3(0.0, 1.0, 0.0));
    vLPos = uLightVP * vec4(p, 1.0);
    vT = t; vVar = float(vi) / 6.0;
    vRnd = fract(sin(dot(aInst.xz, vec2(12.9898, 78.233))) * 43758.5453);
    gl_Position = uVP * vec4(p, 1.0);
}
)";
static const char* kGrassFS = "#version 300 es\nprecision highp float;\n" ZLIGHT_COMMON R"(
in vec3 vWPos; in vec3 vN; in vec4 vLPos; in float vT; in float vVar; in float vRnd;
out vec4 oCol;
void main() {
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = normalize(N * vec3(-1.0, 1.0, -1.0));
    vec3 base = mix(vec3(0.030, 0.055, 0.016), vec3(0.060, 0.080, 0.022), vRnd);
    vec3 tip = mix(vec3(0.120, 0.150, 0.050), vec3(0.170, 0.170, 0.060), vRnd);
    vec3 dry = vec3(0.42, 0.34, 0.15) * (0.8 + 0.4 * vRnd);           // seeded tips of the tall meadow grass
    vec3 alb = mix(base, tip, smoothstep(0.0, 0.9, vT));
    alb = mix(alb, dry, smoothstep(0.45, 1.0, vT) * smoothstep(0.45, 1.0, vVar) * (0.55 + 0.45 * vRnd));
    float ao = mix(0.35, 1.0, smoothstep(0.0, 0.6, vT));
    vec3 L = normalize(uSunDir), V = normalize(uCamPos - vWPos);
    float nl = dot(N, L);
    float sh = shadowAt(vLPos, nl);
    float wrap = max(nl * 0.6 + 0.4, 0.0);
    float trans = pow(max(dot(V, -L), 0.0), 4.0) * 0.6 * vT;          // sun shining through the blades
    vec3 amb = mix(uGndCol, uSkyCol, 0.75);
    vec3 col = alb * (uSunCol * (wrap + trans * vec3(1.0, 1.1, 0.6)) * sh + amb) * ao;
    oCol = vec4(finish(col, vWPos), 0.0);
}
)";

// ---------------------------------------------------------------- radar (minimap): terrain texture in a circle
static const char* kRadarVS = R"(#version 300 es
uniform vec2 uScreen; uniform vec2 uCenter; uniform float uRadius;
out vec2 vP;
void main() {
    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1)) * 2.0 - 1.0;   // quad (triangle strip)
    vP = p;
    vec2 s = uCenter + p * uRadius;
    gl_Position = vec4(s.x / uScreen.x * 2.0 - 1.0, 1.0 - s.y / uScreen.y * 2.0, 0.0, 1.0);
}
)";
static const char* kRadarFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uMap; uniform vec2 uOfs; uniform vec4 uAxes; uniform float uZoom; uniform float uAlpha;
in vec2 vP; out vec4 oCol;
void main() {
    float r = length(vP);
    if (r > 1.0) discard;
    vec2 q = vec2(uAxes.x * vP.x + uAxes.y * vP.y, uAxes.z * vP.x + uAxes.w * vP.y);   // screen -> world axes (up = camera forward)
    vec2 uv = uOfs + q * uZoom + 0.5;
    vec3 m = texture(uMap, uv).rgb;
    float edge = smoothstep(1.0, 0.97, r);
    float ring = smoothstep(0.93, 0.965, r) * (1.0 - smoothstep(0.975, 1.0, r));
    vec3 col = mix(m, vec3(0.92), ring * 0.8);
    oCol = vec4(col, uAlpha * edge * mix(0.85, 1.0, ring));
}
)";

// ---------------------------------------------------------------- 2D UI
static const char* kUiVS = R"(#version 300 es
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform vec2 uScreen;
out vec2 vUV; out vec4 vCol;
void main() { vUV = aUV; vCol = aCol; gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }
)";
static const char* kUiFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uAtlas;
in vec2 vUV; in vec4 vCol; out vec4 oCol;
void main() { oCol = vec4(vCol.rgb, vCol.a * texture(uAtlas, vUV).r); }
)";
