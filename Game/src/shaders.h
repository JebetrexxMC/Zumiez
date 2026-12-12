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
uniform vec3 uCamPos; uniform vec3 uFogCol; uniform float uFogDen; uniform float uScatter;
uniform float uMist; uniform float uMistY; uniform float uMistGlow;   // ground fog (density / m, base height, glow toward the moon)
uniform float uUnder; uniform vec3 uUnderCol;   // camera under the sea: water fog instead of air haze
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
// world shadows (0.10.0): a second, wider shadow map (~80 m around the player) that the trees, rocks, flowers,
// corals and the character are drawn into, so the land, the grass and the plants lie in their shadows. Sharp by day;
// softer and fainter under the moon (uWShadowP.z = filter radius in texels, .w = strength)
uniform highp sampler2DShadow uWShadow; uniform mat4 uWLightVP; uniform vec4 uWShadowP;   // on, texel, radius, strength
float wshadowAt(vec3 wp, float nl) {
    if (uWShadowP.x < 0.5 || uShadowW < 0.01) return 1.0;
    vec4 lp = uWLightVP * vec4(wp, 1.0);
    vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
    vec2 e = abs(c.xy - 0.5);
    float m = max(e.x, e.y);
    if (m > 0.5 || c.z > 1.0) return 1.0;
    c.z -= 0.0004 + 0.0016 * (1.0 - clamp(nl, 0.0, 1.0));
    float s;
    if (uShadowTaps <= 1) s = texture(uWShadow, c);
    else {
        float r = uWShadowP.y * uWShadowP.z;
        s = texture(uWShadow, c) * 0.2;
        s += texture(uWShadow, vec3(c.xy + vec2( 0.94,  0.34) * r, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2(-0.34,  0.94) * r, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2(-0.94, -0.34) * r, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2( 0.34, -0.94) * r, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2( 0.45,  0.45) * r * 0.5, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2(-0.45,  0.45) * r * 0.5, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2(-0.45, -0.45) * r * 0.5, c.z)) * 0.1;
        s += texture(uWShadow, vec3(c.xy + vec2( 0.45, -0.45) * r * 0.5, c.z)) * 0.1;
    }
    float fade = smoothstep(0.5, 0.42, m);
    return mix(1.0, s, uShadowW * uWShadowP.w * fade);
}
// far shadows (0.11.0): a third, wide map (~3 km) of the terrain itself, so hills and mountains throw long shadows
// across the valleys toward the horizon at sunrise / sunset (the near maps only reach ~80 m)
uniform highp sampler2DShadow uFShadow; uniform mat4 uFLightVP; uniform vec4 uFShadowP;   // on, texel, fade start (m), strength
float fshadowAt(vec3 wp, float nl) {
    if (uFShadowP.x < 0.5 || uShadowW < 0.01) return 1.0;
    vec4 lp = uFLightVP * vec4(wp, 1.0);
    vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
    float m = max(abs(c.x - 0.5), abs(c.y - 0.5));
    if (m > 0.5 || c.z > 1.0) return 1.0;
    c.z -= 0.0012 + 0.004 * (1.0 - clamp(nl, 0.0, 1.0));
    float r = uFShadowP.y * 1.5;
    float s = (texture(uFShadow, c) * 2.0 + texture(uFShadow, vec3(c.xy + vec2(r, 0.0), c.z)) + texture(uFShadow, vec3(c.xy - vec2(r, 0.0), c.z))
             + texture(uFShadow, vec3(c.xy + vec2(0.0, r), c.z)) + texture(uFShadow, vec3(c.xy - vec2(0.0, r), c.z))) / 6.0;
    float fade = smoothstep(0.5, 0.4, m) * smoothstep(uFShadowP.z * 0.6, uFShadowP.z, length(wp - uCamPos));   // near: the sharp maps
    return mix(1.0, s, uShadowW * uFShadowP.w * fade);
}
// dithered fade (0.11.0): when the camera comes very close (pushed against the body by a wall, or a bush in your
// face) the surface dissolves in an ordered 4x4 Bayer pattern instead of clipping, so you see through it
uniform float uDither;   // distance (m) where the fade starts (0 = off)
void ditherFade(vec3 wp) {
    if (uDither <= 0.0) return;
    float f = smoothstep(uDither * 0.3, uDither, length(wp - uCamPos));
    if (f >= 1.0) return;
    ivec2 q = ivec2(gl_FragCoord.xy) & 3;
    const float bay[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
    if (f < (bay[q.x + q.y * 4] + 0.5) / 16.0) discard;
}
float shadowAll(vec4 lp, vec3 wp, float nl) { return min(min(shadowAt(lp, nl), wshadowAt(wp, nl)), fshadowAt(wp, nl)); }
// snow cover (0.11.0): 0..1 how much fresh snow lies on upward-facing ground, rocks, trees (snowfall builds it)
uniform float uSnow; uniform float uSnowY;   // amount, altitude of the snow line (colder higher up)
// 0.12.6 seasons: x autumn, y winter, z spring (weights 0..1, all 0 in summer)
uniform vec4 uSeason;
float sLum(vec3 c) { return dot(c, vec3(0.30, 0.55, 0.15)); }
// grass and meadows: green in summer, fresh in spring, dry straw and russet in autumn, dull dead brown in winter
vec3 seasonGrass(vec3 c, float n) {
    float l = sLum(c);
    vec3 straw = mix(vec3(1.40, 1.08, 0.52), vec3(1.18, 0.86, 0.52), n) * l;
    c = mix(c, straw, uSeason.x * 0.72);
    c = mix(c, vec3(1.05, 0.92, 0.72) * l * 0.82, uSeason.y * 0.85);
    c = mix(c, c * vec3(0.80, 1.32, 0.62) * 1.08, uSeason.z * 0.85);   // spring: fresh bright green
    return c;
}
float sHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float sNoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(sHash(i), sHash(i + vec2(1, 0)), f.x), mix(sHash(i + vec2(0, 1)), sHash(i + vec2(1, 1)), f.x), f.y); }
// leaves of the broadleaf trees, larches and bushes: layer 0 spruce, 1 pine, 2 oak / broadleaf, 3 larch.
// seed: a random number per tree; bush: oak leaf bushes turn red first. Returns the colour; drop: discard the leaf
vec3 seasonLeaf(vec3 alb, float layer, float seed, float bush, vec2 uv, out bool drop) {
    drop = false;
    float l = sLum(alb);
    if (layer > 1.5) {   // deciduous
        float late = clamp(uSeason.x * (1.25 - 0.5 * seed), 0.0, 1.0);   // some trees turn earlier than others
        vec3 fall;
        if (layer > 2.5) fall = vec3(1.75, 1.25, 0.30);                 // larch: gold
        else {
            float k = fract(seed * 3.7);
            fall = k < 0.35 ? vec3(1.70, 1.20, 0.28) : k < 0.65 ? vec3(1.85, 0.80, 0.20) : k < 0.85 ? vec3(1.70, 0.42, 0.16) : vec3(1.30, 0.80, 0.40);
            fall = mix(fall, vec3(1.90, 0.45, 0.18), bush * 0.8);       // red bushes
        }
        float var = sNoise(uv * 3.0 + seed * 19.0);
        alb = mix(alb, fall * l * (0.8 + 0.4 * var), late * (0.75 + 0.25 * var));
        // falling leaves: thinner crowns late in autumn, bare in winter (a few dead leaves hang on the oaks)
        float bare = clamp(uSeason.y * (layer > 2.5 ? 1.0 : 0.94) + uSeason.x * 0.22 * seed, 0.0, 1.0);
        float n = sNoise(uv * 7.0 + seed * 31.0) * 0.7 + sHash(floor(uv * 5.0) + seed * 13.0) * 0.3;
        if (n < bare * 1.05) drop = true;
        alb = mix(alb, vec3(1.15, 0.80, 0.50) * l * 0.8, uSeason.y);        // the dead leaves left are brown
        // spring: fresh, light green
        alb = mix(alb, alb * vec3(0.95, 1.22, 0.70) + vec3(0.0, 0.006, 0.0), uSeason.z * 0.8);
    } else {             // evergreen: a little darker and bluer in winter, fresh tips in spring
        alb = mix(alb, alb * vec3(0.82, 0.88, 0.90), uSeason.y * 0.8);
        alb = mix(alb, alb * vec3(1.0, 1.10, 0.85), uSeason.z * 0.4);
    }
    return alb;
}
float snowCover(vec3 n, vec3 wp) {
    if (uSnow <= 0.001) return 0.0;
    float up = smoothstep(0.35, 0.85, n.y) * smoothstep(uSnowY - 6.4, uSnowY + 6.4, wp.y);
    float br = fract(sin(dot(floor(wp.xz * 3.0), vec2(12.9898, 78.233))) * 43758.5453);
    return clamp(up * uSnow * 1.25 - br * 0.15 * (1.0 - uSnow), 0.0, 1.0);
}
// screen-space reflections (0.11.0): march the reflected ray through last frame's picture + depth (reprojected with
// its view-projection), so water, puddles and wet ground mirror the hills, trees and the character that are on screen
uniform sampler2D uSSRCol; uniform highp sampler2D uSSRDepth; uniform mat4 uSSRVP; uniform vec4 uSSRP;   // on, near, far, steps
float ssrLin(float z) { z = z * 2.0 - 1.0; return 2.0 * uSSRP.y * uSSRP.z / (uSSRP.z + uSSRP.y - z * (uSSRP.z - uSSRP.y)); }
vec4 ssr(vec3 wp, vec3 R, float jit) {
    if (uSSRP.x < 0.5) return vec4(0.0);
    float t = 0.4 + jit * 0.6, dt = 0.6;
    vec3 hitC = vec3(0.0); float hit = 0.0;
    for (int i = 0; i < 28; ++i) {
        if (float(i) >= uSSRP.w) break;
        vec3 p = wp + R * t;
        vec4 cp = uSSRVP * vec4(p, 1.0);
        if (cp.w <= 0.05) break;
        vec2 uv = cp.xy / cp.w * 0.5 + 0.5;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) break;
        float sd = ssrLin(texture(uSSRDepth, uv).r);
        float dz = cp.w - sd;
        if (dz > 0.05 && dz < max(dt * 2.5, 0.6) && sd < uSSRP.z * 0.95) {
            vec2 e = smoothstep(0.0, 0.08, uv) * smoothstep(1.0, 0.92, uv);
            hitC = texture(uSSRCol, uv).rgb; hit = e.x * e.y * (1.0 - float(i) / uSSRP.w * 0.5);
            break;
        }
        t += dt; dt *= 1.28;
    }
    return vec4(hitC, hit);
}
// cloud shadows: project the point along the sun to the 1000 m plane of the cloud shadow map (see DrawCloudShadow)
uniform sampler2D uCloudSh; uniform vec4 uCloudShXf;   // x, z of the map centre, 1 / size, on
float cloudSh(vec3 wp) {
    if (uCloudShXf.w < 0.5) return 1.0;
    vec3 L = normalize(uSunDir);
    vec2 q = wp.xz + L.xz * (1000.0 - wp.y) / max(L.y, 0.08);
    vec2 uv = (q - uCloudShXf.xy) * uCloudShXf.z + 0.5;
    float edge = smoothstep(0.5, 0.42, max(abs(uv.x - 0.5), abs(uv.y - 0.5)));   // fades out toward the map edge
    return mix(1.0, texture(uCloudSh, uv).r, edge);
}
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
// tone mapping (0.11.0, GRAPHICS > TONE MAPPING): 0 ACES (Narkowicz fit), 1 filmic (Hable / Uncharted 2), 2 Reinhard (extended, luminance)
uniform int uTonemap;
vec3 hable(vec3 x) { const float A = 0.15, B = 0.50, C = 0.10, D = 0.20, E = 0.02, F = 0.30; return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F; }
vec3 tonemap(vec3 x) {
    if (uTonemap == 1) return clamp(hable(x * 2.0) / hable(vec3(11.2)), 0.0, 1.0);
    if (uTonemap == 2) { float l = dot(x, vec3(0.2126, 0.7152, 0.0722)); float lw = 6.0; float ln = l * (1.0 + l / (lw * lw)) / (1.0 + l); return clamp(x * (ln / max(l, 1e-4)), 0.0, 1.0); }
    return aces(x);
}
vec3 finish(vec3 col, vec3 wpos) {
    float d = length(wpos - uCamPos);
    if (uUnder > 0.5) {   // sea water: red is absorbed first, then everything fades into blue-green murk
        // 0.12.1: things above the surface (the shore, trees, seen through the surface) are only dimmed by the water part of the path
        if (wpos.y > 0.0 && uCamPos.y < 0.0) d *= clamp(-uCamPos.y / max(wpos.y - uCamPos.y, 0.001), 0.0, 1.0);
        col *= exp(-d * vec3(0.32, 0.075, 0.055));
        col = mix(col, uUnderCol, 1.0 - exp(-d * 0.075));
        return pow(tonemap(col * 0.85), vec3(1.0 / 2.2));
    }
    if (wpos.y < -0.02 && uCamPos.y > 0.0) {   // 0.11.0: seen from above the sea floor, reefs and rocks fade into the
        // murk along the light path (down from the surface + back up to the eye), red first: only shallows stay clear
        float dep = -wpos.y, t = dep / max(uCamPos.y - wpos.y, 0.01);
        float path = d * t + dep;
        col *= exp(-path * vec3(0.30, 0.085, 0.065));
        vec3 murk = vec3(0.012, 0.055, 0.07) * (uSunCol * max(uSunDir.y, 0.0) * 0.7 + uSkyCol);   // the sea's body colour
        col = mix(col, murk, 1.0 - exp(-path * 0.10));
    }
    // aerial haze builds up gradually (clear middle distance, so hills and drifting cloud shadows read far away)
    float fd = d * uFogDen;
    float f = 1.0 - exp(-pow(fd, 1.6) * 0.6);
    f = max(f, smoothstep(0.72, 0.98, fd / 1.9));                // fully hazed at the streaming edge: no hard cut
    // air under a cloud shadow scatters less sunlight: the haze is a little darker there too
    float cs = mix(1.0, cloudSh(mix(uCamPos, wpos, 0.5)), 0.5);
    // atmospheric scattering (0.11.0): blue Rayleigh in-scatter in the far haze, and a warm Mie forward glow in the
    // air toward the sun (strongest at sunrise / sunset, when the light runs low through the haze)
    vec3 Vh = (wpos - uCamPos) / max(d, 0.001);
    float mu = max(dot(Vh, normalize(uSunDir)), 0.0);
    vec3 fogC = uFogCol * mix(0.8, 1.0, cs);
    if (uScatter > 0.0) {
        float mie = (pow(mu, 8.0) * 0.6 + pow(mu, 40.0) * 0.8) * smoothstep(-0.05, 0.1, uSunDir.y);
        fogC = mix(fogC, fogC * vec3(0.86, 0.96, 1.12), uScatter * (1.0 - mu) * 0.6) + uSunCol * mie * 0.10 * uScatter * cs;
    }
    col = mix(col, fogC, clamp(f, 0.0, 1.0));
    if (uMist > 0.0) {   // ground fog: thick in the valleys, thinner up high, lit toward the moon (the glow in the mist)
        float hm = 0.5 * (uCamPos.y + wpos.y) - uMistY;
        float md = uMist * exp(-max(hm, 0.0) / 75.0);
        float mf = 1.0 - exp(-d * md);
        vec3 V = (wpos - uCamPos) / max(d, 0.001);
        float gl = pow(max(dot(V, normalize(uSunDir)), 0.0), 6.0);
        vec3 mc = uFogCol + uSunCol * uMistGlow * (0.05 + 0.45 * gl);
        col = mix(col, mc, mf);
    }
    return pow(tonemap(col * 0.85), vec3(1.0 / 2.2));
}
)"

static const char* kSkinFS = "#version 300 es\nprecision highp float;\nprecision highp int;\n" ZLIGHT_COMMON R"(
uniform float uMark;
uniform sampler2D uTex; uniform sampler2D uNrm; uniform float uHasNrm; uniform int uFlags;
in vec3 vWPos; in vec3 vN; in vec2 vUV; in vec4 vLPos;
out vec4 oCol;
float hh(vec2 p) { p = fract(p * vec2(443.897, 441.423)); p += dot(p, p.yx + 19.19); return fract((p.x + p.y) * p.x); }
float vnz(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hh(i), hh(i + vec2(1, 0)), f.x), mix(hh(i + vec2(0, 1)), hh(i + vec2(1, 1)), f.x), f.y); }
void main() {
    ditherFade(vWPos);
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
    float sh = shadowAll(vLPos, vWPos, nl) * cloudSh(vWPos);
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
    oCol = vec4(finish(col, vWPos), uMark);   // 0.11.0: uMark 0.2 in the world pass = character (no contact shadow)
}
)";

// ---------------------------------------------------------------- items (vertex coloured, held in the hands / on the ground)
static const char* kPropVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec4 aCol;
uniform mat4 uModel; uniform mat4 uVP; uniform mat4 uLightVP;
out vec3 vWPos; out vec3 vN; out vec4 vCol; out vec4 vLPos; out vec3 vOPos;
void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWPos = wp.xyz; vN = mat3(uModel) * aNrm; vCol = aCol; vLPos = uLightVP * wp; vOPos = aPos;
    gl_Position = uVP * wp;
}
)";
// 0.12.5: depth only (the backpack casts shadows); kShadowFS reads vUV
static const char* kPropShadowVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
uniform mat4 uModel; uniform mat4 uVP;
out vec2 vUV;
void main() { vUV = vec2(0.0); gl_Position = uVP * (uModel * vec4(aPos, 1.0)); }
)";
static const char* kPropFS = "#version 300 es\nprecision highp float;\nprecision highp int;\n" ZLIGHT_COMMON R"(
in vec3 vWPos; in vec3 vN; in vec4 vCol; in vec4 vLPos; in vec3 vOPos;
out vec4 oCol;
float pHash(vec3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float pNoise(vec3 x) {
    vec3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(pHash(i), pHash(i + vec3(1, 0, 0)), f.x), mix(pHash(i + vec3(0, 1, 0)), pHash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(pHash(i + vec3(0, 0, 1)), pHash(i + vec3(1, 0, 1)), f.x), mix(pHash(i + vec3(0, 1, 1)), pHash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}
void main() {
    ditherFade(vWPos);
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = -N;
    vec3 L = normalize(uSunDir), V = normalize(uCamPos - vWPos), H = normalize(L + V);
    vec3 alb = pow(vCol.rgb, vec3(2.2));
    float gloss = vCol.a, fab = 0.0;
    if (gloss > 1.5) {
        fab = 1.0;
        // 0.12.5: fabric (backpack canvas / webbing / plush): canvas weave + ripstop grid + fine wear, faded with the
        // pixel footprint so it never shimmers in the distance; the weave also bumps the normal a little
        gloss -= 2.0;
        vec3 q = vOPos * 900.0;
        float fw = clamp(length(fwidth(q)) * 0.6, 0.0, 1.0);
        float wv = (sin(q.x + q.z) * sin(q.y * 1.02)) * (1.0 - fw);
        vec3 r = vOPos * 140.0;
        float fr = clamp(length(fwidth(r)) * 0.5, 0.0, 1.0);
        float grid = (smoothstep(0.90, 0.97, abs(sin(r.x + r.z * 0.7))) + smoothstep(0.90, 0.97, abs(sin(r.y)))) * (1.0 - fr);
        float wear = pNoise(vOPos * 60.0) * 0.6 + pNoise(vOPos * 220.0) * 0.4;
        alb *= 1.0 + wv * 0.10 - grid * 0.10 + (wear - 0.5) * 0.22;
        N = normalize(N + cross(N, vec3(0.0, 1.0, 0.0)) * wv * 0.06);
    }
    float nl = dot(N, L);
    float sh = shadowAll(vLPos, vWPos, nl) * cloudSh(vWPos);
    alb = mix(alb, vec3(0.80, 0.83, 0.88), snowCover(N, vWPos) * (0.9 - 0.75 * fab));   // snow settles on rocks / logs / stumps (a little on the pack)
    float sp = pow(max(dot(N, H), 0.0), mix(8.0, 120.0, gloss)) * gloss;
    float fres = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5);
    // 0.12.5: cloth: light wraps around the soft folds, the bounce light fills the shade side and a faint sheen at
    // grazing angles (canvas / webbing / plush)
    float dif = mix(max(nl, 0.0), max((nl + 0.45) / 1.45, 0.0), fab);
    amb *= 1.0 + fab * 0.9;
    vec3 col = alb * (uSunCol * dif * sh + amb) + uSunCol * sp * (0.25 + fres) * sh * 0.5
             + fab * alb * pow(1.0 - max(dot(N, V), 0.0), 3.0) * (amb + uSunCol * sh * 0.3) * 0.6;
    oCol = vec4(finish(col, vWPos), 0.0);
}
)";

// ---------------------------------------------------------------- world scatter (instanced trees, flowers, rocks, corals)
// per instance: iA = position + scale, iB = (yaw, sway, squash y, -), iC = tint rgb + gloss for the tinted parts
static const char* kScatterVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec4 aCol;
layout(location=3) in vec4 iA;
layout(location=4) in vec4 iB;
layout(location=5) in vec4 iC;
uniform mat4 uVP; uniform mat4 uLightVP; uniform float uTime; uniform vec3 uEye; uniform float uFar;
out vec3 vWPos; out vec3 vN; out vec4 vCol; out vec4 vLPos; out vec3 vOPos;
void main() {
    vec3 p = aPos; p.y *= iB.z;
    float ph = iA.x * 0.37 + iA.z * 0.21;
    // 0.12.0: no wind in the foliage (plants, bushes and flowers stand still); only corals still sway in the sea current
    if (iA.y < 0.0) p.xz += vec2(sin(uTime * 1.3 + ph) + 0.4 * sin(uTime * 3.1 + ph * 2.0), cos(uTime * 1.05 + ph * 1.7)) * (iB.y * p.y * p.y);
    float c = cos(iB.x), s = sin(iB.x);
    p = vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z);
    vec3 n = vec3(c * aNrm.x + s * aNrm.z, aNrm.y / max(iB.z, 0.2), -s * aNrm.x + c * aNrm.z);
    float d = length(iA.xz - uEye.xz);
    float f = 1.0 - smoothstep(uFar * 0.82, uFar, d);   // grow in / out at the edge of the range
    vec3 wp = iA.xyz + p * (iA.w * f);
    vWPos = wp; vN = n; vOPos = aPos;
    vCol = aCol;
    if (aCol.a > 0.9) { vCol.rgb = aCol.rgb * iC.rgb; vCol.a = iC.a; }
    vLPos = uLightVP * vec4(wp, 1.0);
    gl_Position = uVP * vec4(wp, 1.0);
}
)";

// ---------------------------------------------------------------- trees (photo textured: bark, needle / leaf branch cards)
// vertex: pos, normal, uv, m = (texture: 0-4 bark layers, 10-13 foliage layers; ambient occlusion; sway weight; -)
// instance: iA = position + scale, iB = (yaw, sway, squash y, -), iC = tint rgb + -
static const char* kTreeVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
layout(location=2) in vec2 aUV;
layout(location=3) in vec4 aM;
layout(location=4) in vec4 iA;
layout(location=5) in vec4 iB;
layout(location=6) in vec4 iC;
uniform mat4 uVP; uniform mat4 uLightVP; uniform float uTime; uniform vec3 uEye; uniform float uFar; uniform float uWind;
out vec3 vWPos; out vec3 vN; out vec2 vUV; out vec4 vM; out vec3 vTint; out vec4 vLPos; out float vSeed;
void main() {
    vSeed = iC.w;
    vec3 p = aPos; p.y *= iB.z;
    float ph = iA.x * 0.37 + iA.z * 0.21;
    // 0.12.0: no wind in the foliage: trees, branches and needle / leaf cards stand still
    float c = cos(iB.x), s = sin(iB.x);
    p = vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z);
    vec3 n = vec3(c * aNrm.x + s * aNrm.z, aNrm.y, -s * aNrm.x + c * aNrm.z);
    if (iB.y > 500.0) {   // 0.12.1 rocks: leaned along the slope (a shear by the packed ground gradient), so they lie on the mountain side
        float v = iB.y - 1000.0, qx = floor(v / 256.0), qz = v - qx * 256.0;
        vec2 gr = (vec2(qx, qz) / 255.0 - 0.5) * 2.0;
        p.y += dot(gr, p.xz);
        n = normalize(vec3(n.x - gr.x * n.y, n.y, n.z - gr.y * n.y));
    }
    float d = length(iA.xz - uEye.xz);
    float f = 1.0 - smoothstep(uFar * 0.82, uFar, d);
    vec3 wp = iA.xyz + p * (iA.w * f);
    vWPos = wp; vN = n; vUV = aUV; vM = aM; vTint = iC.rgb;
    vLPos = uLightVP * vec4(wp, 1.0);
    gl_Position = uVP * vec4(wp, 1.0);
}
)";
// depth-only passes of the instanced scatter / tree shaders for the world shadow map (foliage cards alpha tested)
static const char* kScatterShFS = R"(#version 300 es
precision mediump float;
void main() {}
)";
static const char* kTreeShFS = R"(#version 300 es
precision mediump float;
precision mediump sampler2DArray;
uniform sampler2DArray uLeaf;
uniform vec4 uSeason; in float vSeed;
in vec2 vUV; in vec4 vM;
float sHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float sNoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(sHash(i), sHash(i + vec2(1, 0)), f.x), mix(sHash(i + vec2(0, 1)), sHash(i + vec2(1, 1)), f.x), f.y); }
void main() {
    if (vM.x > 9.5) {
        if (texture(uLeaf, vec3(vUV, vM.x - 10.0)).a < 0.42) discard;
        float layer = vM.x - 10.0;
        if (layer > 1.5) {   // same leaf fall as the colour pass (bare trees cast thin shadows)
            float bare = clamp(uSeason.y * (layer > 2.5 ? 1.0 : 0.94) + uSeason.x * 0.22 * vSeed, 0.0, 1.0);
            float n = sNoise(vUV * 7.0 + vSeed * 31.0) * 0.7 + sHash(floor(vUV * 5.0) + vSeed * 13.0) * 0.3;
            if (n < bare * 1.05) discard;
        }
    }
}
)";
static const char* kTreeFS = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision mediump sampler2DArray;\n" ZLIGHT_COMMON R"(
uniform sampler2DArray uLeaf; uniform sampler2DArray uBark; uniform sampler2DArray uBarkN;
in vec3 vWPos; in vec3 vN; in vec2 vUV; in vec4 vM; in vec3 vTint; in vec4 vLPos; in float vSeed;
out vec4 oCol;
void main() {
    ditherFade(vWPos);
    vec3 L = normalize(uSunDir), V = normalize(uCamPos - vWPos);
    float sh = cloudSh(vWPos) * wshadowAt(vWPos, 0.6) * fshadowAt(vWPos, 0.6);
    vec3 amb;
    vec3 col;
    float ao = vM.y;
    if (vM.x > 9.5) {   // foliage card: alpha tested photo of a needle / leaf spray
        vec4 t = texture(uLeaf, vec3(vUV, vM.x - 10.0));
        if (t.a < 0.42) discard;
        vec3 N = normalize(vN);
        vec3 alb = pow(t.rgb, vec3(2.2)) * vTint;
        bool drop = false;
        if (vM.w > 1.5) alb *= 0.9;   // 0.12.7 photo flower cards: their own photo colours all season
        else alb = seasonLeaf(alb, vM.x - 10.0, vSeed, step(0.1, vM.w) * step(vM.w, 0.5), vUV, drop);
        if (drop) discard;
        alb = mix(alb, vec3(0.78, 0.81, 0.87), clamp(uSnow * smoothstep(uSnowY - 6.4, uSnowY + 6.4, vWPos.y) * (0.5 + 0.8 * N.y) * (0.4 + 0.6 * ao), 0.0, 0.85));   // snow on the boughs
        float nl = dot(N, L);
        float diff = max(nl * 0.6 + 0.4, 0.0) * mix(0.35, 1.0, ao);             // wrapped: soft light through the crown
        float trans = pow(max(dot(-V, L), 0.0), 4.0) * (0.55 + 0.45 * (1.0 - ao)) * 0.6;   // sun shining through the needles / leaves
        amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5) * (0.35 + 0.65 * ao);
        vec3 H = normalize(L + V);
        float sp = pow(max(dot(N, H), 0.0), 24.0) * 0.06 * ao;
        col = alb * (uSunCol * (diff + trans) * sh + amb) + uSunCol * sp * sh;
    } else {            // bark: photo texture with its normal map (cotangent frame from the screen derivatives)
        vec3 uvw = vec3(vUV, vM.x);
        vec3 alb = pow(texture(uBark, uvw).rgb, vec3(2.2)) * vTint;
        vec3 N = normalize(vN);
        if (!gl_FrontFacing) N = -N;
        vec3 tn = texture(uBarkN, uvw).xyz * 2.0 - 1.0;
        vec3 dp1 = dFdx(vWPos), dp2 = dFdy(vWPos); vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
        vec3 dp2p = cross(dp2, N), dp1p = cross(N, dp1);
        vec3 T = dp2p * du1.x + dp1p * du2.x, B = dp2p * du1.y + dp1p * du2.y;
        float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-12));
        float nearB = 1.0 - smoothstep(25.0, 60.0, length(uCamPos - vWPos));
        N = normalize(mix(N, normalize(T * im * tn.x + B * im * tn.y + N * tn.z), nearB * 0.9));
        float spec = 0.0;
        if (vM.w > 0.5) {   // 0.11.0 rocks: caked mud on the lower part and in the hollows, damp and a little glossy
            float tl = dot(texture(uBark, uvw).rgb, vec3(0.3, 0.5, 0.2));
            float mud = clamp((vM.w - 1.0) * 1.6 + (0.45 - tl) * 1.2 - 0.35, 0.0, 1.0);
            mud = smoothstep(0.1, 0.7, mud);
            vec3 mudCol = mix(vec3(0.115, 0.085, 0.058), vec3(0.19, 0.15, 0.10), tl) * (0.9 + 0.2 * vTint.r);
            alb = mix(alb, mudCol, mud * 0.85);
            N = normalize(mix(N, normalize(vN), mud * 0.6));   // mud smooths the rock grain
            vec3 H = normalize(L + V);
            spec = pow(max(dot(N, H), 0.0), 40.0) * 0.12 * mud;
        }
        float nl = dot(N, L);
        amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5) * ao;
        col = alb * (uSunCol * max(nl, 0.0) * sh * mix(0.45, 1.0, ao) + amb) + uSunCol * spec * sh;
    }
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

static const char* kTerrainFS = "#version 300 es\nprecision highp float;\nprecision highp int;\n" ZLIGHT_COMMON R"(
// Photo textures up close (grass / meadow / DayZ mud / rock, triplanar on cliffs), procedural colour far away,
// wet ground and mud puddles after rain (same puddle noise as the CPU, so the steam rises from the puddles).
uniform sampler2D uTexGrass; uniform sampler2D uTexMeadow; uniform sampler2D uTexDirt; uniform sampler2D uTexRock;
uniform float uWet; uniform float uPuddle; uniform float uRain; uniform float uTime; uniform float uSwash; uniform float uSwashV; uniform float uLite;
uniform sampler2D uRiverTex; uniform vec4 uRiverXf;   // 0.11.0: river mask (1 in the river channels)
in vec3 vWPos; in vec3 vN; in vec4 vLPos;
out vec4 oCol;
// integer lattice hash (same as terrain::hash2 on the CPU): no diagonal row patterns, unlike fract-sin style hashes
float h21(vec2 p) {
    ivec2 i = ivec2(floor(p));
    uint h = uint(i.x) * 374761393u + uint(i.y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return float(h & 0xffffffu) / 16777215.0;
}
float vn(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
float fbm(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 4; ++i) { s += a * vn(p); p *= 2.03; a *= 0.5; } return s; }
vec3 lin(vec3 c) { return c * c; }
// two scales, the second rotated, so the photo tiles do not repeat visibly
vec3 tex2(sampler2D t, vec2 p, float s) {
    vec2 q = p / s, r = mat2(0.8, -0.6, 0.6, 0.8) * p / (s * 3.7);
    return lin(mix(texture(t, q).rgb, texture(t, r).rgb, 0.35));
}
vec3 triRockS(vec3 wp, vec3 n, float sc) {
    vec3 w = pow(abs(n), vec3(4.0)); w /= dot(w, vec3(1.0));
    return lin(texture(uTexRock, wp.zy / sc).rgb) * w.x + lin(texture(uTexRock, wp.xz / sc).rgb) * w.y + lin(texture(uTexRock, wp.xy / sc).rgb) * w.z;
}
vec3 triRock(vec3 wp, vec3 n) { return triRockS(wp, n, 5.0); }
void main() {
    vec3 N = normalize(vN);
    vec2 p = vWPos.xz;
    float n1 = fbm(p * 0.08), n2 = fbm(p * 0.9), n3 = vn(p * 7.0);
    float slope = 1.0 - N.y;
    float dist = length(vWPos - uCamPos);
    // ---- far: procedural colour
    vec3 grassF = mix(vec3(0.060, 0.095, 0.028), vec3(0.135, 0.150, 0.055), n1);
    float dryPatch = smoothstep(0.5, 0.8, fbm(p * 0.02));
    grassF = mix(grassF, vec3(0.15, 0.125, 0.065), dryPatch * 0.75);
    grassF *= 0.78 + 0.44 * n2;
    vec3 dirtF = mix(vec3(0.20, 0.15, 0.10), vec3(0.30, 0.24, 0.17), n2);
    vec3 rockF = mix(vec3(0.23, 0.22, 0.21), vec3(0.38, 0.36, 0.33), n1) * (0.75 + 0.5 * n3);
    // ---- near: photo textures, tinted toward the far colour so the two meet without a seam
    float nearT = 1.0 - smoothstep(25.0, 140.0, dist);
    vec3 grass = grassF, dirt = dirtF, rock = rockF;
    if (nearT > 0.0) {
        vec3 g1 = tex2(uTexGrass, p, 2.6) * vec3(0.95, 0.92, 0.95);
        vec3 g2 = tex2(uTexMeadow, p, 3.4) * 0.55;
        vec3 gN = mix(g1, g2, smoothstep(0.35, 0.75, n1 * 0.7 + dryPatch * 0.6));
        gN *= grassF / max(vec3(0.02), mix(vec3(0.085, 0.12, 0.035), vec3(0.13, 0.13, 0.06), dryPatch)) * 0.6 + 0.4;
        vec3 dN = tex2(uTexDirt, p, 2.2) * 1.6 * (0.8 + 0.4 * n2);
        vec3 rN = triRock(vWPos, N) * 1.35;
        grass = mix(grassF, gN, nearT); dirt = mix(dirtF, dN, nearT); rock = mix(rockF, rN, nearT);
    }
    // ---- middle / far distance: the same photos at large scales (meadow patches, rock faces and strata on the
    // mountains), so distant slopes keep detail instead of flat colour; plus fine shading of gullies and ribs
    if (nearT < 1.0 && uLite < 0.5) {   // performance mode: no extra far detail layers
        float farW = (1.0 - nearT) * (1.0 - smoothstep(2500.0, 4200.0, dist));
        float gl = dot(tex2(uTexMeadow, p, 28.0), vec3(0.333)) / 0.06;
        float gl2 = dot(tex2(uTexGrass, p, 95.0), vec3(0.333)) / 0.05;
        grass *= mix(1.0, clamp(0.55 + 0.25 * gl + 0.2 * gl2, 0.55, 1.5), farW);
        vec3 rM = triRockS(vWPos, N, 38.0) * 0.6 + triRockS(vWPos, N, 150.0) * 0.4;
        rock = mix(rock, mix(rockF, rM * 1.35, 0.75), farW);
        float dl = dot(tex2(uTexDirt, p, 30.0), vec3(0.333)) / 0.04;
        dirt *= mix(1.0, clamp(0.6 + 0.4 * dl, 0.6, 1.4), farW);
        // procedural relief shading where the far mesh is coarse (gullies / ribs of ~20 - 80 m)
        vec2 q = p * 0.045; vec2 e2 = vec2(0.5, 0.0);
        vec2 gq = vec2(fbm(q + e2.xy) - fbm(q - e2.xy), fbm(q + e2.yx) - fbm(q - e2.yx));
        N = normalize(N + vec3(gq.x, 0.0, gq.y) * 0.5 * farW * smoothstep(0.08, 0.3, slope));
    }
    grass = seasonGrass(grass, n2);   // 0.12.6: the fields follow the season
    vec3 snow = vec3(0.74, 0.77, 0.83) * (0.9 + 0.1 * n2);
    float tDirt = smoothstep(0.12, 0.22, slope + (n2 - 0.5) * 0.12);
    float tRock = smoothstep(0.26, 0.40, slope + (n1 - 0.5) * 0.15);
    // alpine zone: above the tree line the slopes turn to bare scree and rock, snow caps the jagged peaks
    float tAlp = smoothstep(33.0, 41.0, vWPos.y + n1 * 5.6);   // 0.12.0: small-world altitudes (x0.16)
    float tSnow = smoothstep(48.0, 57.0, vWPos.y + n1 * 7.2 + (n2 - 0.5) * 3.5) * (1.0 - smoothstep(0.30, 0.48, slope + (n2 - 0.5) * 0.16));
    tSnow *= smoothstep(0.15, 0.45, fbm(p * 0.03) + smoothstep(52.0, 65.0, vWPos.y) * 0.5);   // rock ribs and gullies break up the snow fields
    vec3 alb = mix(grass, dirt, max(tDirt, tAlp * 0.6));
    alb = mix(alb, rock, max(tRock, tAlp * smoothstep(0.08, 0.2, slope + (n2 - 0.5) * 0.1)));
    alb = mix(alb, snow, tSnow);
    {   // fresh snow from snowfall (uSnow): settles on the flatter ground first, the steep rock stays dark
        float sc = snowCover(N, vWPos) * smoothstep(0.55, 0.3, slope) * step(1.2, vWPos.y);
        alb = mix(alb, vec3(0.80, 0.83, 0.88) * (0.92 + 0.08 * n3), sc);
        tSnow = max(tSnow, sc);
    }
    // ---- beach: sand along the sea, darker wet sand where the waves run up, sea floor below
    float yS = vWPos.y + (n1 - 0.5) * 1.2 + (fbm(p * 0.045) - 0.5) * 1.8;   // ragged, uneven shore line
    float tSand = (1.0 - smoothstep(1.4, 2.6, yS)) * (1.0 - smoothstep(0.30, 0.50, slope));
    vec3 sandF = mix(vec3(0.30, 0.26, 0.19), vec3(0.42, 0.37, 0.28), n2) * (0.85 + 0.3 * n3);
    vec3 sand = nearT > 0.0 ? mix(sandF, tex2(uTexDirt, p, 3.0) * vec3(2.3, 2.15, 1.75), nearT * 0.55) : sandF;
    // wave run-up line: the same 8 s wave cycle as the beach sound (uprush with the hiss, slow backwash)
    vec2 rlT = texture(uRiverTex, (p - uRiverXf.xy) * uRiverXf.zw).rg;
    float rvM = max(rlT.r, smoothstep(0.0, 0.35, rlT.g)), seaM = 1.0 - rvM;   // rivers and (0.12.3) inland lakes: no surf / swash
    float swash = mix(0.03, uSwash, seaM) + (n1 - 0.5) * 0.10;   // rivers: a still wet line at the water's edge
    float wetSand = 1.0 - smoothstep(swash - 0.05, swash + 0.25, vWPos.y);
    sand *= mix(1.0, 0.55, wetSand);
    alb = mix(alb, sand, tSand);
    // 0.11.0: pebbles and shells in a ragged band where the waves break and drain (rounded, varied, wet-dark)
    float pebB = seaM * tSand * smoothstep(-0.7, -0.25, vWPos.y) * (1.0 - smoothstep(0.45, 0.9, vWPos.y)) * smoothstep(0.3, 0.55, vn(p * 0.21 + vec2(3.7, 1.1)));
    float peb = 0.0;
    if (pebB > 0.001 && dist < 50.0) {
        vec2 q = p * 5.0; vec2 ci = floor(q), f = fract(q); float md = 9.0; vec2 mc = ci;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            vec2 o = vec2(float(i), float(j)), c = ci + o;
            float rr = h21(c + 9.0);
            vec2 r = o + vec2(h21(c), h21(c + 5.0)) * 0.7 + 0.15 - f;
            float d = length(r * vec2(1.0, 0.7 + 0.6 * rr)) / (0.22 + 0.24 * rr);
            if (d < md) { md = d; mc = c; }
        }
        peb = (1.0 - smoothstep(0.75, 0.95, md)) * step(0.55, h21(mc + 2.0)) * pebB * (1.0 - smoothstep(30.0, 50.0, dist));
        float tone = h21(mc + 4.0), hue = h21(mc + 6.0);
        vec3 pebC = mix(mix(vec3(0.07, 0.07, 0.07), vec3(0.20, 0.17, 0.13), hue), vec3(0.30, 0.27, 0.22), tone * tone)
                  * (0.7 + 0.35 * (1.0 - md * md));   // dark basalt, brown and grey stones, rounded shading
        alb = mix(alb, pebC * mix(1.0, 0.62, wetSand), peb);
    }
    float foam = seaM * smoothstep(0.10, 0.0, abs(vWPos.y - swash)) * smoothstep(0.35, 0.65, vn(p * 1.3 + vec2(uTime * 0.2, 0.0))) * tSand;
    alb = mix(alb, vec3(0.75, 0.78, 0.78), foam * 0.8);
    // ---- rain: darker wet ground, mud puddles in the flat spots (they fill up to their hollows, never flood)
    float wet = uWet * (1.0 - tSnow);
    float pn = vn(p * 0.16) * 0.65 + vn(p * 0.55 + vec2(7.1, -3.3)) * 0.35;
    float th = 1.0 - 0.30 * uPuddle;                         // puddle level: only the top of the noise floods
    float flat1 = 1.0 - smoothstep(0.02, 0.06, slope);
    float farF = 1.0 - smoothstep(70.0, 150.0, length(uCamPos - vWPos));   // far puddles would only shimmer as specks
    float pud = smoothstep(th, th + 0.025, pn) * flat1 * (1.0 - tSnow) * step(0.01, uPuddle) * farF;
    float mud = smoothstep(th - 0.10, th, pn) * flat1 * (1.0 - tSnow) * smoothstep(0.0, 0.25, uPuddle + uWet * 0.3);
    vec3 mudCol = lin(texture(uTexDirt, p / 1.8).rgb) * 0.9;
    alb = mix(alb, mudCol, mud * 0.85);
    alb *= mix(1.0, 0.55, max(wet, mud * 0.6));
    // micro normal variation
    vec2 e = vec2(0.15, 0.0);
    float gN2 = (1.0 - tSnow) * 0.6 * (1.0 - pud);
    vec2 pr = mat2(0.8, -0.6, 0.6, 0.8) * p * 3.0;
    N = normalize(N + vec3(vn(pr + e.xy) - vn(pr - e.xy), 0.0, vn(pr + e.yx) - vn(pr - e.yx)) * gN2 * 0.6);
    if (pud > 0.0) {   // still water: flat, with rain ripples
        vec2 rp = p * 6.0; vec2 ci = floor(rp); vec2 cf = fract(rp) - 0.5;
        float ph = fract(uTime * 0.9 + h21(ci));
        float rr = length(cf - (vec2(h21(ci + 3.1), h21(ci + 7.7)) - 0.5) * 0.4);
        float ring = sin((rr - ph * 0.5) * 60.0) * exp(-rr * 9.0) * (1.0 - ph) * uRain;
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), pud) + vec3(cf.x, 0.0, cf.y) * ring * 0.4 * pud);
    }
    vec3 L = normalize(uSunDir);
    float nl = max(dot(N, L), 0.0);
    float sh = shadowAll(vLPos, vWPos, nl) * cloudSh(vWPos);
    vec3 amb = mix(uGndCol, uSkyCol, N.y * 0.5 + 0.5) * (0.85 + 0.15 * n2);
    vec3 V = normalize(uCamPos - vWPos), H = normalize(L + V);
    float gloss = max(max(wet * 0.35, pud), wetSand * tSand * 0.5);
    float sp = pow(max(dot(N, H), 0.0), mix(40.0, 900.0, gloss)) * (tSnow * 0.5 + tRock * 0.1 + wet * 0.15 + pud * 1.2);
    vec3 col = alb * (uSunCol * nl * sh + amb) + uSunCol * sp * sh;
    if (pud > 0.0) {   // reflect the sky (Fresnel), brown water underneath
        float fr = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
        fr = min(fr, 0.6) * pud;                               // thin puddle edges stay dark wet mud                                     // muddy, ruffled water never turns into a full mirror
        vec3 refl = mix(uFogCol, uSkyCol, 0.5) * 0.75;
        vec4 rs = ssr(vWPos + vec3(0.0, 0.02, 0.0), reflect(-V, N), h21(gl_FragCoord.xy));
        refl = mix(refl, pow(rs.rgb, vec3(2.2)) * 1.1, rs.a);       // the hills / trees / you mirrored in the puddle
        col = mix(col, mix(mudCol * 0.35 * (uSunCol * nl + amb), refl, fr), pud * 0.92);
    } else if (wet > 0.35 && uSSRP.x > 0.5 && dist < 60.0) {   // wet ground: a faint, smeared mirror at grazing angles
        float fr = pow(1.0 - max(dot(N, V), 0.0), 5.0) * wet * 0.35;
        vec4 rs = ssr(vWPos + vec3(0.0, 0.02, 0.0), reflect(-V, N), h21(gl_FragCoord.xy));
        col = mix(col, pow(rs.rgb, vec3(2.2)) * 1.1, fr * rs.a);
    }
    {   // 0.11.0: the swash: a thin sheet of sea water runs up the sand with a foamy front, then drains back,
        // leaving a lace of foam on the wet sand (same 8 s cycle as the beach sound, uSwashV > 0 = uprush)
        float sheetH = swash - vWPos.y;
        float sheet = seaM * tSand * smoothstep(0.0, 0.04, sheetH) * smoothstep(-0.6, -0.1, vWPos.y) * (1.0 - smoothstep(60.0, 160.0, dist));
        float rec = smoothstep(0.0, -0.04, uSwashV), rush = smoothstep(0.0, 0.06, uSwashV);
        if (sheet > 0.001) {
            vec2 fl = p * 1.7 + vec2(uTime * 0.9, uTime * 0.4) * (rush - rec);
            vec3 Ns = normalize(vec3(vn(fl) - vn(fl + vec2(0.3, 0.0)), 1.0, vn(fl) - vn(fl + vec2(0.0, 0.3))) * vec3(0.5, 1.0, 0.5));
            float fr = 0.02 + 0.98 * pow(1.0 - max(dot(Ns, V), 0.0), 5.0);
            vec3 refl = mix(uFogCol, uSkyCol, 0.55) * 0.8;
            float gl = pow(max(dot(Ns, normalize(L + V)), 0.0), 600.0) * sh * 3.0;
            float thick = smoothstep(0.0, 0.35, sheetH);
            col *= mix(vec3(1.0), vec3(0.55, 0.78, 0.80), sheet * (0.5 + 0.5 * thick));   // sea-green tint, deeper = more
            col = mix(col, vec3(0.05, 0.16, 0.17) * (uSunCol * 0.5 + amb), sheet * thick * 0.35);
            col = mix(col, refl, max(min(fr, 0.7), 0.10) * sheet) + uSunCol * gl * sheet;
            // the bubbly front of the uprush, thicker while the wave runs
            float fn = vn(p * 2.3 + vec2(uTime * 0.7, -uTime * 0.5));
            float front = smoothstep(0.09, 0.0, sheetH) * smoothstep(0.30, 0.6, fn) * (0.45 + 0.55 * rush);
            col = mix(col, vec3(0.80, 0.83, 0.84) * (uSunCol * nl * sh + amb), front * sheet * 0.85);
        }
        // foam lace stranded on the sand as the water drains (fades over a couple of seconds)
        float left = sheetH < 0.0 ? smoothstep(0.45, 0.0, -sheetH) : 0.0;
        float ln = vn(p * 1.4 + vec2(0.0, uTime * 0.05));
        float lace = seaM * (1.0 - smoothstep(0.0, 0.045, abs(ln - 0.5))) * left * rec * tSand * (1.0 - smoothstep(40.0, 120.0, dist));
        col = mix(col, vec3(0.78, 0.80, 0.80) * (uSunCol * nl * sh + amb), lace * 0.6);
        // wet pebbles shine as the water runs off them
        col += uSunCol * pow(max(dot(N, H), 0.0), 220.0) * peb * wetSand * sh * 0.8;
    }
    if (vWPos.y < 0.0) {   // under the sea: light fades with depth (red first), dancing caustics in the shallows
        float dep = -vWPos.y;
        float c1 = vn(p * 0.9 + vec2(uTime * 0.35, uTime * 0.2)), c2 = vn(p * 0.9 * 1.37 - vec2(uTime * 0.25, -uTime * 0.31));
        float caus = pow(1.0 - abs(c1 - c2), 8.0) * exp(-dep * 0.12) * sh * max(L.y, 0.0);
        float rv = texture(uRiverTex, (p - uRiverXf.xy) * uRiverXf.zw).r;
        col += uSunCol * caus * 0.6 * alb * (1.0 - rv);
        if (rv > 0.01) {
            // 0.11.0 river caustics: the small, quick ripples act as lenses and focus the sunlight into a bright,
            // sharp-edged net on the river bed that drifts downstream (two cellular layers -> the web of bright lines)
            // two layers of domain-warped ridged noise: bright thin ridges = the focused light, drifting with the
            // current and wobbling with the ripples (finer and sharper than the sea's broad shallow-water caustics)
            vec2 q = p * 1.3 + vec2(uTime * 0.45, uTime * 0.15);
            vec2 w = vec2(vn(q * 0.8 + vec2(uTime * 0.6, 0.0)), vn(q * 0.8 + vec2(3.3, -uTime * 0.5))) * 1.4;
            float r1 = 1.0 - abs(2.0 * vn(q + w) - 1.0);
            vec2 q2 = p * 2.1 - vec2(uTime * 0.3, -uTime * 0.55);
            vec2 w2 = vec2(vn(q2 * 0.7 - vec2(uTime * 0.7, 1.7)), vn(q2 * 0.7 + vec2(-5.1, uTime * 0.4))) * 1.2;
            float r2 = 1.0 - abs(2.0 * vn(q2 + w2) - 1.0);
            float net = pow(r1, 9.0) * 0.9 + pow(r2, 11.0) * 0.6 + pow(r1 * r2, 6.0) * 1.2;
            float rc = net * exp(-dep * 0.30) * smoothstep(0.0, 0.2, dep) * sh * max(L.y, 0.0);
            col += uSunCol * rc * 1.6 * alb * rv * (1.0 - smoothstep(30.0, 90.0, dist));
        }
        // (the fade into the murk with depth / distance is in finish(), shared with corals and rocks)
    }
    oCol = vec4(finish(col, vWPos), 0.0);
}
)";

// ---------------------------------------------------------------- sea: a flat surface at sea level around the camera,
// waves in the normals (several moving wave trains + noise), sky reflection with Fresnel, sun glint; partly
// transparent so the sandy shallows show through (the terrain shader darkens / tints the sea floor by depth).
static const char* kWaterVS = R"(#version 300 es
layout(location=0) in vec2 aPos;
uniform mat4 uVP; uniform vec3 uCamPos; uniform float uRadius;
out vec3 vWPos;
void main() {
    vec2 c = floor(uCamPos.xz / 8.0) * 8.0;          // snapped so the grid does not swim
    vWPos = vec3(aPos.x * uRadius + c.x, 0.0, aPos.y * uRadius + c.y);
    gl_Position = uVP * vec4(vWPos, 1.0);
}
)";
static const char* kWaterFS = "#version 300 es\nprecision highp float;\nprecision highp int;\n" ZLIGHT_COMMON R"(
uniform float uTime; uniform vec3 uZenith; uniform float uRain;
uniform sampler2D uRiverTex; uniform vec4 uRiverXf;   // 0.11.0: rivers (r = 1) vs. the open sea (0); 0.12.3: inland lakes (g)
uniform sampler2D uCloudTex; uniform float uClouds; uniform mat4 uVP;   // 0.12.3: this frame's clouds, for their reflection
in vec3 vWPos; out vec4 oCol;
float h21(vec2 p) { ivec2 i = ivec2(floor(p)); uint h = uint(i.x) * 374761393u + uint(i.y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return float(h & 0xffffffu) / 16777215.0; }
float vn(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
vec2 wave(vec2 p, vec2 d, float k, float a, float s) {   // slope (dh/dx, dh/dz) of one wave train
    float ph = dot(p, d) * k + uTime * s;
    return d * (cos(ph) * a * k);
}
void main() {
    vec2 p = vWPos.xz;
    float dist = length(vWPos - uCamPos);
    float near = 1.0 - smoothstep(40.0, 600.0, dist);
    vec2 sl = wave(p, normalize(vec2(1.0, 0.35)), 0.22, 0.20, 1.10) + wave(p, normalize(vec2(0.7, -0.7)), 0.37, 0.10, 1.45)
            + wave(p, normalize(vec2(-0.2, 1.0)), 0.61, 0.05, 1.90) + wave(p, normalize(vec2(0.9, 0.2)), 1.3, 0.018, 2.9);
    vec2 e = vec2(0.25, 0.0); vec2 q = p * 0.9 + vec2(uTime * 0.4, uTime * 0.15);
    sl += vec2(vn(q + e.xy) - vn(q - e.xy), vn(q + e.yx) - vn(q - e.yx)) * (0.35 + 0.25 * uRain) * near;
    sl *= mix(0.35, 1.0, near);
    vec2 rlm = texture(uRiverTex, (p - uRiverXf.xy) * uRiverXf.zw).rg;
    float rv = rlm.r, lake = rlm.g * (1.0 - rv);
    if (lake > 0.01) {
        // 0.12.3: inland lakes and ponds: no sea swell at all, only faint wind ripples (more in the rain), so the
        // surface is a calm mirror of the sky, clouds, sun and shore
        vec2 qc = p * 1.7 + vec2(uTime * 0.22, uTime * 0.10), qd = p * 4.1 - vec2(uTime * 0.35, -uTime * 0.18);
        vec2 c = vec2(vn(qc + e.xy) - vn(qc - e.xy), vn(qc + e.yx) - vn(qc - e.yx)) * 0.05
               + vec2(vn(qd + e.xy) - vn(qd - e.xy), vn(qd + e.yx) - vn(qd - e.yx)) * (0.02 + 0.22 * uRain);
        sl = mix(sl, c * mix(0.4, 1.0, near), lake);
    }
    if (rv > 0.01) {
        // 0.11.0 rivers: no sea swell, just small ripples that never stop (short wave trains running downstream,
        // fine wind wavelets and the shimmer of the current), so the river surface always moves
        vec2 pw = p + vec2(vn(p * 0.35), vn(p * 0.35 + 9.0)) * 3.0;   // warped so the trains don't line up in stripes
        vec2 r = wave(pw, normalize(vec2(0.8, 0.6)), 3.1, 0.010, 4.2) + wave(pw, normalize(vec2(-0.5, 0.85)), 4.7, 0.007, 5.3)
               + wave(pw, normalize(vec2(0.95, -0.3)), 7.3, 0.004, 6.8) + wave(pw, normalize(vec2(0.1, 1.0)), 11.0, 0.002, 8.9);
        vec2 qr = p * 3.2 + vec2(uTime * 0.9, uTime * 0.5), qr2 = p * 7.0 - vec2(uTime * 0.6, -uTime * 1.1);
        r += vec2(vn(qr + e.xy) - vn(qr - e.xy), vn(qr + e.yx) - vn(qr - e.yx)) * 0.20 * near;
        r += vec2(vn(qr2 + e.xy) - vn(qr2 - e.xy), vn(qr2 + e.yx) - vn(qr2 - e.yx)) * 0.10 * near;
        sl = mix(sl, r * mix(0.5, 1.0, near), rv);
    }
    vec3 N = normalize(vec3(-sl.x, 1.0, -sl.y));
    vec3 V = normalize(uCamPos - vWPos), L = normalize(uSunDir);
    if (uCamPos.y < 0.0) {
        // seen from below: Snell's window - straight up you see the bright sky and the sun through the rippled
        // surface, beyond the critical angle (48.6 deg) the surface is a mirror of the dark water below
        vec3 I = -V;                                   // camera -> surface, pointing up
        vec3 Nd = -normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.7));   // normal facing the camera (ripples softened: no holes in the window)
        vec3 T = refract(I, Nd, 1.333);               // water -> air (0.12.1: normal facing the ray, n1/n2 = 1.333)
        float win = smoothstep(0.62, 0.72, I.y) * (dot(T, T) > 0.0 ? smoothstep(0.0, 0.12, T.y) : 0.0);
        // 0.12.1: inside Snell's window the surface is see-through: the real sky, clouds, sun, the shore and trees
        // (drawn behind it) show through, lightly tinted; beyond the critical angle it mirrors the dark water
        win = max(win * 0.6, smoothstep(0.30, 0.62, I.y));   // a generous window (the scene behind is not bent), up from ~18-38 deg
        // 0.12.3: low over the horizon the surface no longer turns into a solid dark wall: the shore, hills and sky
        // behind it stay faintly visible (they were near black / a flat blue-green from some angles)
        float low = smoothstep(0.04, 0.30, I.y) * 0.55;
        vec3 col = mix(uUnderCol * 0.8, uUnderCol * 1.4 + vec3(0.02, 0.05, 0.06) * win, win);
        float sd = max(dot(I, L), 0.0);                       // the glow sits on the sky's own sun (no second sun)
        float up = smoothstep(-0.02, 0.06, L.y);
        vec3 sunW = mix(uSunCol, vec3(dot(uSunCol, vec3(0.3, 0.5, 0.2))), 0.7);   // a near-white glow (no red ring at a low sun)
        vec3 sunC = sunW * (pow(sd, 300.0) * 2.0 + pow(sd, 40.0) * 0.25) * up * win;
        float dw = length(vWPos - uCamPos);
        float murk = (1.0 - exp(-dw * 0.012)) * 0.80;                              // far parts of the surface fade into the water (0.12.3: lighter)
        vec3 o = finish(col, vWPos);
        o = 1.0 - (1.0 - o) * exp(-sunC * exp(-dw * 0.03));
        float a = mix(1.0 - 0.68 * max(win, low), 1.0, murk);   // a third of the water colour stays on top
        oCol = vec4(o, a);
        return;
    }
    vec3 R = reflect(-V, N); R.y = abs(R.y);
    float fr = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 sky = mix(uFogCol, uZenith, smoothstep(0.0, 0.45, R.y));
    vec3 body = vec3(0.012, 0.055, 0.07) * (uSunCol * max(L.y, 0.0) * 0.7 + uSkyCol);
    float rl = max(dot(R, L), 0.0);
    float sun = pow(rl, 900.0) * 30.0 + pow(rl, 90.0) * 0.6 + pow(rl, 12.0) * 0.08;
    // sun glitter: tiny wave facets flashing in the path of the sun (strongest near, along the sun's reflection)
    vec2 gq = p * 3.0 + vec2(uTime * 0.7, uTime * 0.3), gc = floor(gq), gf = fract(gq) - 0.5;
    vec2 go = vec2(h21(gc + 3.0), h21(gc + 11.0)) * 0.6 - 0.3;   // a tiny round flash somewhere in the cell
    float gl = step(0.985, h21(gc + floor(uTime * 6.0))) * smoothstep(0.10, 0.0, length(gf - go)) * pow(rl, 6.0) * near * 10.0;
    sun += gl;
    // 0.12.3: the sky in the reflection is the real one: the horizon glow toward the sun, the clouds (this frame's cloud
    // pass, looked up where the mirrored ray points on screen) and a sharper sun on calm water
    vec3 Rs = reflect(-V, normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.45))); Rs.y = abs(Rs.y);
    float sunUp = smoothstep(-0.04, 0.03, L.y);
    sky += uSunCol * (pow(max(dot(Rs, L), 0.0), 48.0) * 0.18) * sunUp;
    if (uCloudShXf.w > 0.5 && Rs.y > 0.02) {
        // clouds anywhere in the mirror: the reflected ray meets the cloud layer (the 1000 m plane of the cloud shadow
        // map); where the map says "cloud", the sky in the reflection turns into lit cloud
        vec2 q = vWPos.xz + Rs.xz * (1000.0 - vWPos.y) / Rs.y;
        vec2 uv = (q - uCloudShXf.xy) * uCloudShXf.z + 0.5;
        float edge = smoothstep(0.5, 0.42, max(abs(uv.x - 0.5), abs(uv.y - 0.5)));
        float cov = (1.0 - texture(uCloudSh, uv).r) * edge * smoothstep(0.02, 0.12, Rs.y);
        vec3 cloudC = uSunCol * max(L.y, 0.0) * 0.55 + uSkyCol * 0.9 + uFogCol * 0.25;
        sky = mix(sky, cloudC, clamp(cov * 1.3, 0.0, 0.85));
    }
    if (uClouds > 0.5) {
        vec4 cc = uVP * vec4(Rs, 0.0);
        if (cc.w > 0.001) {
            vec2 cuv = cc.xy / cc.w * 0.5 + 0.5;
            vec2 eg = smoothstep(0.0, 0.06, cuv) * smoothstep(1.0, 0.94, cuv);
            vec4 c = texture(uCloudTex, clamp(cuv, 0.0, 1.0));
            sky = mix(sky, sky * c.a + c.rgb * c.rgb * 4.0, eg.x * eg.y);
        }
    }
    float calm = max(lake, rv * 0.5);
    fr = mix(fr, min(1.0, fr * 1.25 + 0.04), lake);   // still water mirrors a bit more
    sun += pow(rl, 2400.0) * 60.0 * calm;   // the sun disc mirrored in still water
    vec3 col = mix(body, sky, fr) + uSunCol * sun * sunUp * cloudSh(vWPos);
    float a = mix(0.66, 1.0, fr);   // 0.11.0: less see-through (was 0.55)
    a = mix(a, 1.0, smoothstep(8.0, 120.0, dist));
    a = mix(a, min(a, mix(0.42, 1.0, fr)), rv * (1.0 - smoothstep(25.0, 90.0, dist)));   // clear river water near you
    vec3 outc = finish(col, vWPos);
    // screen-space reflections: shores, rocks, trees and the character mirrored in the sea / rivers (rippled)
    vec3 Rr = reflect(-V, normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.55)));
    if (Rr.y > 0.0) {
        vec4 rs = ssr(vWPos, Rr, h21(gl_FragCoord.xy + uTime * 61.0));
        float k = clamp(fr * 1.6, 0.0, 0.85) * rs.a;
        outc = mix(outc, rs.rgb, k); a = mix(a, 1.0, k);
    }
    oCol = vec4(outc, a);
}
)";

static const char* kUnderBgFS = R"(#version 300 es
precision highp float;
uniform vec3 uCol; uniform mat4 uInvRot; in vec2 vNdc; out vec4 oCol;
void main() {
    // 0.12.1: only below the sea surface's horizon: upward the sky (with clouds) is drawn and seen through the surface
    // 0.12.3: highp + a camera-relative ray (inverse of projection * view rotation, no translation). The old mediump
    // inverse view-projection broke down on phone GPUs (16-bit floats) and painted big dark blocks over the sky.
    vec4 b = uInvRot * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(b.xyz / b.w);
    if (dir.y > 0.012) discard;   // a hair above eye level: no bright sliver of sky past the far edge of the sea surface
    oCol = vec4(uCol * (0.75 + 0.35 * clamp(vNdc.y * 0.5 + 0.5, 0.0, 1.0)), 0.0);
}
)";

// ---------------------------------------------------------------- sky
static const char* kSkyVS = R"(#version 300 es
out vec2 vNdc;
void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0; vNdc = p; gl_Position = vec4(p, 0.9999, 1.0); }
)";

// cloud shadow pass: main() for the cloud functions of kCloudFS. One sun ray per texel through (x, 1000 m, z):
// optical depth through the low and the main cumulus layer (a few samples each) -> sunlight let through.
static const char* kCloudShadowMain = R"(
uniform vec4 uXf;   // map centre x, z, size
void main() {
    vec2 xz = uXf.xy + vNdc * 0.5 * uXf.z;
    vec3 Ld = normalize(uLightDir);
    float ly = max(Ld.y, 0.08);
    C = vec3(uCamPos.x, -R, uCamPos.z);
    float od = 0.0;
    vec4 Ls[2] = vec4[2](vec4(240.0, 560.0, 2.2, 5.0), vec4(1400.0, 2900.0, 1.0, 5.5));   // 0.12.4: slower (was 14 / 9)
    float cv[2] = float[2](max(uCoverage * 0.9 - 0.18, 0.0), uCoverage);
    for (int l = 0; l < 2; ++l) {
        vec4 L = Ls[l];
        const int n = 5;
        float seg = (L.y - L.x) / float(n) / ly;
        for (int k = 0; k < n; ++k) {
            float h = L.x + (float(k) + 0.5) / float(n) * (L.y - L.x);
            vec2 o = Ld.xz * (h - 1000.0) / ly;
            vec3 p = vec3(xz.x + o.x, 0.0, xz.y + o.y);
            p.y = h - dot(p.xz - C.xz, p.xz - C.xz) / (2.0 * R);   // follow the curve of the planet
            od += density(p, L, cv[l], false) * seg;
        }
    }
    // thick cloud lets ~15 % through as skylight-like diffuse light; thin edges let most of the sun through
    float T = exp(-od * 0.032 * 0.12);
    T = mix(0.15, 1.0, T) * (1.0 - 0.35 * uDark);
    oCol = vec4(T, T, T, 1.0);
}
)";

// Clouds on a round planet, rendered at reduced resolution into an RGBA8 target: rgb = in-scattered light / 4,
// a = transmittance. Every layer is a spherical shell around the Earth (R = 6371 km, centre below the camera), so the
// layers bend down toward the horizon and meet it far away (~100+ km) instead of stretching flat to infinity:
//   1. low stratocumulus 240..560 m    - small, fast-drifting puffs that sit on the mountain tops (volumetric)
//   2. cumulus          1400..2900 m   - the main billowy layer (volumetric, self-shadowed)
//   3. altocumulus       ~4.6 km       - thin dappled sheet (2D shell)
//   4. cirrus            ~9 km         - wispy ice streaks; fast jet-stream wind but they look slow from so far away
// Each volumetric sample marches toward the sun / moon for self-shadowing (Beer + a multiple-scattering term), with a
// two-lobe Henyey-Greenstein phase for the silver lining.
static const char* kCloudFS = R"(#version 300 es
precision highp float;
precision highp int;
precision highp sampler3D;
uniform mat4 uInvVP; uniform vec3 uCamPos; uniform vec3 uLightDir; uniform vec3 uLightCol;
uniform vec3 uZenith; uniform vec3 uFogCol; uniform float uNight; uniform float uTime;
uniform int uSteps; uniform int uLightSteps; uniform float uCoverage; uniform float uDark;
uniform sampler3D uNoise; uniform vec3 uMoonDir; uniform float uMoonClear;
// regional weather (0.10.0): cloud cover / rain of the world weather field around the camera (48 km map), so it can
// be raining under dark clouds over there and clear here. uWxHere = the map value right above the player.
uniform sampler2D uWxMap; uniform vec4 uWxXf; uniform float uWxHere; uniform float uFrame; uniform float uUltra;
in vec2 vNdc; out vec4 oCol;
vec2 wxAt(vec3 p) { return texture(uWxMap, (p.xz - uWxXf.xy) / uWxXf.z + 0.5).rg; }
const float R = 6371000.0;
float remap(float v, float l0, float h0, float l1, float h1) { return l1 + (v - l0) * (h1 - l1) / (h0 - l0); }
vec3 C;   // planet centre
float alt(vec3 p) { return length(p - C) - R; }
// distance along the ray to the shell of radius R + h (camera inside it)
float shell(vec3 ro, vec3 d, float h) {
    vec3 oc = ro - C; float b = dot(oc, d), c = dot(oc, oc) - (R + h) * (R + h);
    float disc = b * b - c;
    return disc < 0.0 ? -1.0 : -b + sqrt(disc);
}
// layer parameters: x bottom, y top, z noise scale, w wind speed
vec3 windOf(float speed) { return vec3(uTime * speed, 0.0, uTime * speed * 0.39); }
float weather(vec3 p, vec3 w, float scale, float cov) {
    vec3 q = vec3((p.xz + w.xz * 0.5) * 0.000045 * scale, 0.31).xzy;
    float a = texture(uNoise, q).r;
    float b = texture(uNoise, vec3((p.xz - w.xz * 0.2) * 0.00011 * scale, 0.73).xzy).g;
    return clamp(smoothstep(0.5 - cov * 0.45, 0.95 - cov * 0.3, a) * 0.85 + b * 0.25 - 0.1, 0.0, 1.0);
}
float density(vec3 p, vec4 L, float cov0, bool detail) {
    float h = alt(p);
    float hf = (h - L.x) / (L.y - L.x);
    if (hf < 0.0 || hf > 1.0) return 0.0;
    vec3 w = windOf(L.w);
    if (uWxXf.w > 0.5) cov0 = clamp(cov0 + (wxAt(p).x - uWxHere) * (L.z > 2.0 ? 0.9 : 1.0), 0.0, 1.0);
    float cov = weather(p, w, L.z, cov0);
    if (cov < 0.01) return 0.0;
    float prof = smoothstep(0.0, 0.07, hf) * smoothstep(1.0, 0.2 + 0.6 * cov, hf);
    vec3 q = (p + w) * 0.00024 * L.z;
    vec4 n = texture(uNoise, q);
    float wf = n.g * 0.625 + n.b * 0.25 + n.a * 0.125;
    float base = remap(n.r, wf - 1.0, 1.0, 0.0, 1.0) * prof;
    float d = clamp(remap(base, 1.0 - cov, 1.0, 0.0, 1.0), 0.0, 1.0) * cov;
    if (!detail || d <= 0.0) return d;
    vec3 dn = texture(uNoise, (p + w * 1.6) * 0.0019 * L.z).gba;
    float df = dn.x * 0.625 + dn.y * 0.25 + dn.z * 0.125;
    df = mix(df, 1.0 - df, clamp(hf * 3.0, 0.0, 1.0));
    float e = df * 0.32;
    if (uUltra > 0.5) {   // ultra: a second, finer erosion octave, swirled by the first (wispy, torn edges like photos)
        vec3 dn2 = texture(uNoise, (p + w * 2.1) * 0.0071 * L.z + dn * 0.35).gba;
        float df2 = dn2.x * 0.5 + dn2.y * 0.3 + dn2.z * 0.2;
        e += mix(df2, 1.0 - df2, clamp(hf * 2.0, 0.0, 1.0)) * 0.14 * (1.0 - d);
    }
    return clamp(remap(d, e, 1.0, 0.0, 1.0), 0.0, 1.0);
}
float hg(float mu, float g) { float g2 = g * g; return (1.0 - g2) / pow(1.0 + g2 - 2.0 * g * mu, 1.5); }   // x 4 pi
// march one volumetric layer, front to back, adding into acc / T
void march(vec3 ro, vec3 d, vec4 L, float cov, int steps, float jit, float ph, inout vec3 acc, inout float T, out float tHit) {
    float t0 = max(shell(ro, d, L.x), 0.0), t1 = shell(ro, d, L.y);
    tHit = t0;
    if (t1 <= 0.0 || t0 > 160000.0) return;
    t1 = min(t1, t0 + (L.y - L.x) * 6.0 + 2000.0);
    float span = t1 - t0, dt = span / float(steps);
    float t = t0 + dt * jit;
    // camera inside the layer (on a mountain in the low clouds): samples packed near the eye (quadratic spacing), so
    // the cloud right around you is not cut into big blocks by 300 m steps
    float ra = alt(ro);
    bool inside = ra > L.x - 50.0 && ra < L.y + 50.0;
    vec3 Ld = normalize(uLightDir);
    const float sigma = 0.032;
    float fade = exp(-max(t0 - 3000.0, 0.0) / 30000.0);       // aerial perspective
    for (int i = 0; i < 96; ++i) {
        if (i >= steps || T < 0.02) break;
        if (inside) { float u = (float(i) + jit) / float(steps); t = t0 + span * u * u; dt = max(span * 2.0 * u / float(steps), 4.0); }
        vec3 p = ro + d * t;
        float den = density(p, L, cov, true);
        if (den > 0.002) {
            float od = 0.0, ls = 40.0 + (L.y - L.x) * 0.02; vec3 lp = p;
            for (int j = 0; j < 6; ++j) {
                if (j >= uLightSteps) break;
                lp += Ld * ls;
                od += density(lp, L, cov, false) * ls;
                ls *= 1.9;
            }
            float beer = exp(-od * sigma);
            float ms = exp(-od * sigma * 0.22) * 0.45;
            float powder = 1.0 - exp(-den * 18.0);
            float hf = clamp((alt(p) - L.x) / (L.y - L.x), 0.0, 1.0);
            vec3 amb = mix(uFogCol * 0.45, uZenith * 1.25 + uFogCol * 0.35, hf) * (0.7 + 0.3 * hf);
            float dk = uWxXf.w > 0.5 ? max(uDark, smoothstep(0.1, 0.8, wxAt(p).y) * 0.9) : uDark;   // rain clouds are dark
            float ms2 = uUltra > 0.5 ? exp(-od * sigma * 0.06) * 0.18 : 0.0;   // ultra: a third scattering octave (soft bright cores)
            vec3 Ls = (uLightCol * (beer * ph + ms + ms2) * mix(0.55, 1.0, powder) * 0.75 + amb) * (1.0 - 0.55 * dk);
            float tr = exp(-den * sigma * dt);
            acc += T * Ls * (1.0 - tr) * fade;
            T *= mix(1.0, tr, fade);
        }
        if (!inside) t += dt;
    }
}
// thin 2D layer on a shell: returns (light, alpha)
vec4 sheet(vec3 ro, vec3 d, float h, float scale, float speed, float cov, float stretch, float ph) {
    float t = shell(ro, d, h);
    if (t <= 0.0) return vec4(0.0);
    vec3 p = ro + d * t;
    vec3 w = windOf(speed);
    vec2 q = (p.xz + w.xz) * scale;
    q.x *= stretch;                                            // cirrus: long streaks along the jet stream
    // the fine octaves fade out with distance (they shimmer into pixels near the horizon); ultra adds a 4th octave
    float far = clamp(t / 60000.0, 0.0, 1.0);
    float n = texture(uNoise, vec3(q * 0.21, 0.13)).r * 0.6 + texture(uNoise, vec3(q * 0.63, 0.57)).g * 0.3
            + mix(texture(uNoise, vec3(q * 1.9, 0.91)).b, 0.5, far) * 0.1;
    if (uUltra > 0.5) n += (texture(uNoise, vec3(q * 5.3, 0.37)).a - 0.5) * 0.07 * (1.0 - far);
    float soft = 0.24 - cov * 0.10 + far * 0.12;   // softer edges far away
    float a = smoothstep(0.62 - cov * 0.25, 0.62 - cov * 0.25 + soft, n);
    a *= exp(-t / 140000.0);                                   // thinner toward the horizon haze
    vec3 Ls = uLightCol * (0.35 + 0.65 * ph * 0.25) * 0.9 + uZenith * 1.1 + uFogCol * 0.3;
    return vec4(Ls * (1.0 - 0.5 * uDark), a);
}
void main() {
    vec4 a = uInvVP * vec4(vNdc, -1.0, 1.0), b = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
    vec3 ro = uCamPos;
    C = vec3(ro.x, -R, ro.z);
    // below the horizon dip (a little under eye level on a round planet) the ground is in the way
    float dip = -sqrt(2.0 * max(ro.y, 1.0) / R);
    if (d.y < dip - 0.004) { oCol = vec4(0.0, 0.0, 0.0, 1.0); return; }
    // per-pixel jitter that changes every frame (golden ratio): the temporal pass averages it away, so there is no
    // fixed dither pattern for the moving clouds to crawl through (the old 'pixels')
    float jit = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))) + uFrame * 0.61803399);
    vec3 Ld = normalize(uLightDir);
    float mu = dot(d, Ld);
    float ph = mix(hg(mu, 0.7), hg(mu, -0.2), 0.35);
    vec3 acc = vec3(0.0); float T = 1.0, tl, tc;
    int lowSteps = max(8, uSteps / 2);
    march(ro, d, vec4(240.0, 560.0, 2.2, 5.0), max(uCoverage * 0.9 - 0.18, 0.0), lowSteps, jit, ph, acc, T, tl);
    march(ro, d, vec4(1400.0, 2900.0, 1.0, 5.5), uCoverage, uSteps, jit, ph, acc, T, tc);
    // high thin sheets behind the volumetric layers
    vec4 ac = sheet(ro, d, 4600.0, 0.00009, 11.0, uCoverage * 0.8, 1.0, ph);
    vec4 ci = sheet(ro, d, 9000.0, 0.00004, 28.0, 0.45 + uCoverage * 0.4, 3.0, ph);
    ac.a *= 0.45; ci.a *= 0.4;
    acc += T * ac.rgb * ac.a; T *= 1.0 - ac.a;
    acc += T * ci.rgb * ci.a; T *= 1.0 - ci.a;
    // melt into the horizon haze
    float hz = smoothstep(dip - 0.004, dip + 0.05, d.y);
    acc *= hz; T = mix(1.0, T, hz);
    // the clouds part around the moon (it is never covered): only thin wisps cross it
    float clr = uMoonClear * smoothstep(0.985, 0.9965, dot(d, normalize(uMoonDir)));
    acc *= 1.0 - clr * 0.8; T = mix(T, 1.0, clr * 0.8);
    oCol = vec4(sqrt(acc * 0.25), T);   // sqrt encode: no banding in dim night clouds
}
)";

// temporal resolve for the clouds: this frame's (jittered, low resolution) clouds blended with last frame's result,
// reprojected by view direction (clouds are far away). The history is clamped to the colour range around the pixel
// in this frame, so fast-moving clouds don't smear.
static const char* kCloudTAAFS = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D uCur; uniform sampler2D uHist; uniform mat4 uInvVP; uniform mat4 uPrevVP; uniform vec2 uTexel; uniform float uBlend;
in vec2 vNdc; out vec4 oCol;
void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec4 c = texture(uCur, uv);
    vec4 mn = c, mx = c;
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
        if (i == 0 && j == 0) continue;
        vec4 s = texture(uCur, uv + vec2(float(i), float(j)) * uTexel);
        mn = min(mn, s); mx = max(mx, s);
    }
    vec4 a = uInvVP * vec4(vNdc, -1.0, 1.0), b = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
    vec4 pc = uPrevVP * vec4(d, 0.0);
    vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
    float ok = (pc.w > 0.0 && all(greaterThan(puv, vec2(0.0))) && all(lessThan(puv, vec2(1.0)))) ? uBlend : 0.0;
    vec4 h = clamp(texture(uHist, puv), mn - 0.02, mx + 0.02);
    oCol = mix(c, h, ok);
}
)";

static const char* kSkyFS = R"(#version 300 es
precision highp float;
precision highp int;
precision highp sampler3D;
uniform mat4 uInvVP; uniform vec3 uSunDir; uniform vec3 uMoonDir; uniform vec3 uFogCol; uniform vec3 uZenith; uniform vec3 uSunCol;
uniform float uNight; uniform float uDay; uniform float uTime; uniform float uClouds; uniform vec3 uCamPos;
uniform float uStarRot; uniform sampler2D uCloudTex; uniform sampler3D uNoise;
uniform sampler2D uMoonTex; uniform float uMoonR; uniform float uMoonOn; uniform float uMist; uniform float uMistGlow; uniform vec3 uLightCol;
in vec2 vNdc; out vec4 oCol;
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
uniform int uTonemap;
vec3 hable(vec3 x) { const float A = 0.15, B = 0.50, C = 0.10, D = 0.20, E = 0.02, F = 0.30; return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F; }
vec3 tonemap(vec3 x) {
    if (uTonemap == 1) return clamp(hable(x * 2.0) / hable(vec3(11.2)), 0.0, 1.0);
    if (uTonemap == 2) { float l = dot(x, vec3(0.2126, 0.7152, 0.0722)); float lw = 6.0; float ln = l * (1.0 + l / (lw * lw)) / (1.0 + l); return clamp(x * (ln / max(l, 1e-4)), 0.0, 1.0); }
    return aces(x);
}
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
// ---- the atmosphere as layered spherical shells around a round Earth (single scattering):
//   troposphere: air molecules (Rayleigh, scale height 8 km) + haze / dust (Mie, 1.2 km), where all the weather is
//   stratosphere: the ozone layer (~10-40 km, peak ~25 km) absorbs orange light, which keeps twilight skies blue
//   mesosphere and above: almost nothing left; the shell ends at 100 km (Karman line), then space and the stars
const float Rg = 6371000.0, Ra = 6471000.0;
const vec3 kBetaR = vec3(5.8e-6, 13.5e-6, 33.1e-6);
const float kBetaM = 21e-6;
const vec3 kBetaO = vec3(0.650e-6, 1.881e-6, 0.085e-6);
vec2 sph(vec3 ro, vec3 d, float r) { float b = dot(ro, d), c = dot(ro, ro) - r * r, k = b * b - c; if (k < 0.0) return vec2(1e9, -1e9); k = sqrt(k); return vec2(-b - k, -b + k); }
vec3 dens(float h) { return vec3(exp(-h / 8000.0), exp(-h / 1200.0), max(0.0, 1.0 - abs(h - 25000.0) / 15000.0)); }
vec3 tauOf(vec3 od) { return kBetaR * od.x + kBetaM * 1.1 * od.y + kBetaO * od.z; }
// returns in-scattered light; trans = transmittance along the view ray (for the sun disc)
vec3 atmosphere(vec3 d, vec3 S, float camH, out vec3 trans) {
    vec3 ro = vec3(0.0, Rg + camH, 0.0);
    vec2 ta = sph(ro, d, Ra), tg = sph(ro, d, Rg);
    float tmax = ta.y; if (tg.x > 0.0) tmax = min(tmax, tg.x);
    const int N = 12; float ds = tmax / float(N);
    vec3 od = vec3(0.0), sR = vec3(0.0), sM = vec3(0.0);
    for (int i = 0; i < N; ++i) {
        vec3 p = ro + d * (ds * (float(i) + 0.5));
        float h = length(p) - Rg;
        vec3 dd = dens(h) * ds; od += dd;
        // toward the sun: blocked by the planet (Earth's shadow at dusk) or through the shells
        if (sph(p, S, Rg).x > 0.0) continue;
        float tl = sph(p, S, Ra).y, dl = tl / 4.0; vec3 lod = vec3(0.0);
        for (int j = 0; j < 4; ++j) lod += dens(length(p + S * (dl * (float(j) + 0.5))) - Rg) * dl;
        vec3 at = exp(-tauOf(od + lod));
        sR += dd.x * at; sM += dd.y * at;
    }
    trans = exp(-tauOf(od));
    float mu = dot(d, S);
    float pR = 3.0 / (16.0 * 3.14159) * (1.0 + mu * mu);
    float g = 0.76, g2 = g * g;
    float pM = 3.0 / (8.0 * 3.14159) * ((1.0 - g2) * (1.0 + mu * mu)) / ((2.0 + g2) * pow(1.0 + g2 - 2.0 * g * mu, 1.5));
    return 11.0 * (sR * kBetaR * pR + sM * kBetaM * pM);
}
uniform float uDark;
void main() {
    vec4 a = uInvVP * vec4(vNdc, -1.0, 1.0), b = uInvVP * vec4(vNdc, 1.0, 1.0);
    vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
    float fw = length(fwidth(d));                 // pixel footprint (radians), taken in uniform control flow
    vec3 S = normalize(uSunDir);
    float camH = max(uCamPos.y, 0.0) + 2.0;
    float dip = -sqrt(2.0 * camH / Rg);           // the horizon of a round planet lies a little below eye level
    vec3 dv = d; if (dv.y < dip + 0.002) dv = normalize(vec3(d.x, dip + 0.002, d.z));
    vec3 trans;
    vec3 col = atmosphere(dv, S, camH, trans) * 0.9;
    // twilight / night: the moon-lit and airglow sky (the physical sky is black once the sun is down)
    float h = max(d.y - dip, 0.0);
    col += mix(uFogCol, uZenith, pow(h, 0.45)) * uNight * 0.9;
    // meet the terrain haze at the horizon so distant hills melt into the sky
    col = mix(col, uFogCol, (1.0 - smoothstep(dip, dip + 0.10, d.y)) * 0.55 * uDay);
    col = mix(col, uFogCol * 0.9, uDark * 0.85);                  // overcast rain sky
    float s = max(dot(d, S), 0.0);
    float sunUp = smoothstep(-0.05, 0.02, S.y);
    col += vec3(1.0, 0.7, 0.45) * pow(s, 64.0) * 0.25 * sunUp * (1.0 - uDark);
    vec3 sunDisc = vec3(30.0, 27.0, 23.0) * trans * smoothstep(0.9994, 0.9997, s) * sunUp * (1.0 - uDark);
    // night sky: stars turning around the celestial pole (north, ~40 deg up), the Milky Way, the moon
    vec3 night = vec3(0.0);
    if (uNight > 0.01 && d.y > dip - 0.02) {
        vec3 pole = normalize(vec3(0.0, 0.64, -0.77));
        vec3 sd = rotAxis(d, pole, uStarRot);
        float vis = uNight * smoothstep(dip - 0.01, dip + 0.12, d.y);
        vec3 mwN = normalize(vec3(0.35, 0.45, 0.82));
        float band = exp(-pow(dot(sd, mwN) / 0.16, 2.0));
        float dust = texture(uNoise, sd * 0.9 + 0.3).r;
        float glow = texture(uNoise, sd * 2.3).g;
        vec3 mw = vec3(0.55, 0.60, 0.80) * band * (0.35 + 0.65 * glow) * smoothstep(0.25, 0.75, dust) * 0.05;
        vec3 st = starLayer(sd, 160.0, 0.05, 1.2, fw) + starLayer(sd, 330.0, 0.07 + band * 0.12, 0.55, fw) + starLayer(sd.zxy, 620.0, 0.05 + band * 0.25, 0.3, fw);
        float airmass = 1.0 / max(d.y - dip + 0.025, 0.025);            // thicker air toward the horizon of the round sky
        float ext = exp(-0.28 * (airmass - 1.0)) * (1.0 - uDark);
        night = (st * ext + mw) * vis;
        vec3 M = normalize(uMoonDir);
        float m = dot(d, M);
        if (uMoonOn < 0.5) {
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
    }
    col += night + sunDisc;
    // volumetric clouds (reduced-resolution pass): sky * transmittance + in-scattered light
    if (uClouds > 0.5) {
        // smooth upsample (5 taps): no blocky texels from the reduced-resolution cloud pass
        vec2 cuv = vNdc * 0.5 + 0.5, ct = 0.5 / vec2(textureSize(uCloudTex, 0));
        vec4 c = texture(uCloudTex, cuv) * 0.4 + (texture(uCloudTex, cuv + vec2(ct.x, ct.y)) + texture(uCloudTex, cuv + vec2(-ct.x, ct.y))
               + texture(uCloudTex, cuv + vec2(ct.x, -ct.y)) + texture(uCloudTex, cuv - ct)) * 0.15;
        col = col * c.a + c.rgb * c.rgb * 4.0;
    }
    if (uMoonOn > 0.5) {   // the Moon (NASA LRO colour map), never hidden by the clouds; full, a little limb-darkened
        vec3 M = normalize(uMoonDir);
        vec3 tq = normalize(cross(vec3(0.0, 1.0, 0.0), M)), bq = cross(M, tq);
        vec2 o = vec2(dot(d, tq), dot(d, bq)) / uMoonR;
        float r2 = dot(o, o), m = dot(d, M);
        if (r2 < 1.15 && m > 0.0) {
            float z = sqrt(max(0.0, 1.0 - r2));
            vec3 n = vec3(o.x, o.y, z);
            vec2 uv = vec2(atan(n.x, n.z) / 6.28318 + 0.5, 0.5 - asin(clamp(n.y, -1.0, 1.0)) / 3.14159);
            vec3 mt = pow(textureLod(uMoonTex, uv, 0.0).rgb, vec3(2.2));
            float edge = 1.0 - smoothstep(1.0 - 2.5 * fw / uMoonR, 1.0, sqrt(r2));
            col = mix(col, mt * (0.6 + 0.4 * z) * 1.7, edge);
        }
        col += vec3(0.85, 0.9, 0.95) * (pow(max(m, 0.0), 1200.0) * 0.12 + pow(max(m, 0.0), 160.0) * 0.12 + pow(max(m, 0.0), 12.0) * 0.05);   // halo
    }
    if (uMist > 0.0) {   // looking up through the ground fog: thick toward the horizon, glowing around the moon
        float mf = 1.0 - exp(-uMist * 75.0 / max(d.y - dip + 0.035, 0.035));
        float gl = pow(max(dot(d, normalize(uMoonDir)), 0.0), 6.0);
        col = mix(col, uFogCol + uLightCol * uMistGlow * (0.05 + 0.45 * gl), mf * 0.92);
    }
    if (d.y < dip) col = mix(uFogCol, uFogCol * 0.8, min((dip - d.y) * 4.0, 1.0));
    oCol = vec4(pow(tonemap(col * 0.85), vec3(1.0 / 2.2)), 1.0);
}
)";

// ---------------------------------------------------------------- rain streaks (no vertex buffers: gl_VertexID -> drop)
// Drops live in a box around the camera that wraps, so the shower follows the player; each is a short line along its
// fall velocity (with a little wind), fading with distance and toward the box edges.
static const char* kRainVS = R"(#version 300 es
uniform mat4 uVP; uniform vec3 uCamPos; uniform float uTime; uniform vec2 uWind; uniform float uSnowMode;   // 0 rain, 1 snow
out float vA; out float vEnd;
float h(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
void main() {
    int id = gl_VertexID / 2; float e = float(gl_VertexID & 1);
    float f = float(id);
    const float B = 26.0, Hh = 18.0;
    vec3 base = vec3(h(f) * B, h(f + 0.37) * Hh, h(f + 0.71) * B);
    float spd = mix(8.0 + h(f + 0.13) * 2.5, 0.9 + h(f + 0.13) * 0.7, uSnowMode);   // snowflakes drift down slowly
    vec3 vel = vec3(uWind.x, -spd, uWind.y);
    vec3 p = base + vel * uTime;
    // snowflakes tumble: a little sideways flutter on each flake
    p.xz += uSnowMode * vec2(sin(uTime * 1.7 + f * 3.1), cos(uTime * 1.3 + f * 1.9)) * 0.35;
    // wrap into the box centred on the camera
    vec3 lo = uCamPos - vec3(B * 0.5, Hh * 0.45, B * 0.5);
    p = lo + mod(p - lo, vec3(B, Hh, B));
    p += vel * (e * mix(-0.055, -0.03, uSnowMode)) + uSnowMode * e * vec3(0.0, -0.025, 0.0);   // rain streak / short flake
    float d = length(p - uCamPos);
    vA = (1.0 - smoothstep(4.0, 13.0, d)) * smoothstep(0.3, 1.2, d);
    vEnd = e;
    gl_Position = uVP * vec4(p, 1.0);
}
)";
static const char* kRainFS = R"(#version 300 es
precision mediump float;
uniform vec3 uCol; uniform float uAmt;
in float vA; in float vEnd; out vec4 oCol;
void main() { oCol = vec4(uCol, vA * uAmt * (0.35 + 0.65 * vEnd)); }
)";

// ---------------------------------------------------------------- snowflakes (0.11.0): soft round flakes that
// drift and flutter down in a box around the camera; a blizzard drives them almost sideways
static const char* kSnowVS = R"(#version 300 es
uniform mat4 uVP; uniform vec3 uCamPos; uniform float uTime; uniform vec2 uWind; uniform float uPxPerM;
out float vA;
float h(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
void main() {
    float f = float(gl_VertexID);
    const float B = 24.0, Hh = 16.0;
    vec3 base = vec3(h(f) * B, h(f + 0.37) * Hh, h(f + 0.71) * B);
    float spd = 0.8 + h(f + 0.13) * 0.8;
    vec3 vel = vec3(uWind.x, -spd, uWind.y) * (0.8 + 0.4 * h(f + 0.53));
    vec3 p = base + vel * uTime;
    p.xz += vec2(sin(uTime * 1.7 + f * 3.1), cos(uTime * 1.3 + f * 1.9)) * 0.35;
    vec3 lo = uCamPos - vec3(B * 0.5, Hh * 0.45, B * 0.5);
    p = lo + mod(p - lo, vec3(B, Hh, B));
    float d = max(length(p - uCamPos), 0.3);
    vA = (1.0 - smoothstep(6.0, 12.0, d)) * smoothstep(0.3, 0.9, d);
    gl_PointSize = clamp((0.022 + 0.026 * h(f + 0.91)) * uPxPerM / d, 2.0, 22.0);
    gl_Position = uVP * vec4(p, 1.0);
}
)";
static const char* kSnowFS = R"(#version 300 es
precision mediump float;
uniform vec3 uCol; uniform float uAmt; in float vA; out vec4 oCol;
void main() {
    vec2 q = gl_PointCoord * 2.0 - 1.0; float r = dot(q, q);
    if (r > 1.0) discard;
    oCol = vec4(uCol, vA * uAmt * (1.0 - r) * (1.0 - r));
}
)";

// ---------------------------------------------------------------- steam wisps from drying mud puddles (soft points)
static const char* kSteamVS = R"(#version 300 es
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aAge;   // age 0..1, size (m)
uniform mat4 uVP; uniform vec3 uCamPos; uniform float uPxPerM;
out float vA;
void main() {
    gl_Position = uVP * vec4(aPos, 1.0);
    float d = max(length(aPos - uCamPos), 0.5);
    gl_PointSize = clamp(aAge.y * uPxPerM / d, 1.0, 160.0);
    vA = smoothstep(0.0, 0.25, aAge.x) * (1.0 - smoothstep(0.55, 1.0, aAge.x)) * (1.0 - smoothstep(25.0, 40.0, d));
}
)";
static const char* kSteamFS = R"(#version 300 es
precision mediump float;
uniform vec3 uCol; in float vA; out vec4 oCol;
void main() {
    vec2 q = gl_PointCoord * 2.0 - 1.0;
    float r = dot(q, q);
    if (r > 1.0) discard;
    oCol = vec4(uCol, vA * (1.0 - r) * (1.0 - r) * 0.16);
}
)";

// ---------------------------------------------------------------- post (color grading, FXAA, vignette)
static const char* kPostVS = R"(#version 300 es
out vec2 vUV;
void main() { vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUV = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
// loading screen background: cover-fit, a slow push-in, darkened toward the edges
static const char* kBlitFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uTex; uniform vec2 uScale; uniform float uZoom; uniform float uAlpha;
in vec2 vUV; out vec4 oCol;
void main() {
    vec2 uv = (vUV - 0.5) * uScale / uZoom + 0.5;
    vec3 c = texture(uTex, vec2(uv.x, 1.0 - uv.y)).rgb;
    vec2 q = vUV - 0.5;
    c *= 1.0 - dot(q, q) * 1.1;
    oCol = vec4(c * uAlpha, 1.0);
}
)";

static const char* kPostFS = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D uScene; uniform vec2 uTexel; uniform int uFxaa;
uniform float uBright; uniform float uContrast; uniform float uSat; uniform float uVignette;
uniform vec2 uSunUV; uniform float uRays; uniform int uRaySteps; uniform vec3 uRayCol; uniform float uFlare; uniform float uBlur;
uniform float uUnder; uniform mat4 uInvVP; uniform vec3 uCamPos; uniform vec3 uLr; uniform float uTime; uniform vec3 uShaftCol;
uniform highp sampler2D uDepth; uniform float uDof; uniform float uFocus; uniform vec2 uNF; uniform float uGrade;
// effects ported from X-PostProcessing-Library (MIT, (c) 2020 QianMo: SharpenV3, GlitchRGBSplit, BleachBypass,
// LensFilter, WhiteBalance) and CorgiFX (CC0: CanvasFog noise break-up)
uniform float uSharpen; uniform float uSplit; uniform float uBleach; uniform vec4 uLens; uniform vec2 uWB; uniform float uGrain;
uniform sampler2D uFogNoise; uniform float uCanvasFog; uniform vec3 uCanvasCol;
// 0.11.0: contact shadows, screen-space GI, volumetric fog with shadow-map light shafts, heat haze
uniform mat4 uVPc; uniform vec3 uSunL; uniform float uContact; uniform int uRtgi; uniform float uRtgiAmt;
uniform highp sampler2DShadow uPWShadow; uniform mat4 uPWVP; uniform highp sampler2DShadow uPFShadow; uniform mat4 uPFVP;
uniform vec4 uVolFog; uniform vec3 uVolCol; uniform float uMistYp; uniform vec2 uPShOn;   // on, density, steps, max distance; colour; ground-fog base height
uniform float uHeat; uniform float uAspect;
in vec2 vUV; out vec4 oCol;
float linZ(vec2 uv) { float z = texture(uDepth, uv).r * 2.0 - 1.0; return 2.0 * uNF.x * uNF.y / (uNF.y + uNF.x - z * (uNF.y - uNF.x)); }
// depth of field: blur radius (pixels) from the distance; sharp around the focus, soft far away and very close
float cocAt(float z, float f) { if (z > uNF.y * 0.97) return 0.0;   // the sky (and the moon) stays sharp
    return uDof * (smoothstep(f + 20.0, f + 280.0, z) + smoothstep(f * 0.45, f * 0.15, z)); }
vec3 dof(vec2 uv, vec3 sharp) {
    float f = uFocus;
    if (f < 0.0) f = clamp(min(min(linZ(vec2(0.5)), linZ(vec2(0.47, 0.5))), linZ(vec2(0.53, 0.5))), 1.5, 80.0);   // autofocus (first person)
    float z = linZ(uv), c = cocAt(z, f);
    if (c < 0.5) return sharp;
    vec3 acc = sharp; float wsum = 1.0;
    for (int i = 0; i < 8; ++i) {   // 0.11.0: 8 taps (was 16)
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 8.0) * c;
        vec2 o = vec2(cos(a), sin(a)) * r * uTexel;
        float zs = linZ(uv + o), cs = cocAt(zs, f);
        float w = clamp(min(cs, c) - r + 1.0, 0.0, 1.0);   // a sharp foreground does not smear into the background
        acc += texture(uScene, uv + o).rgb * w; wsum += w;
    }
    return acc / wsum;
}
float ph21(vec2 p) { ivec2 i = ivec2(floor(p)); uint h = uint(i.x) * 374761393u + uint(i.y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return float(h & 0xffffffu) / 16777215.0; }
float pvn(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(ph21(i), ph21(i + vec2(1, 0)), f.x), mix(ph21(i + vec2(0, 1)), ph21(i + vec2(1, 1)), f.x), f.y); }
// Underwater light shafts. Unlike the sun rays in air (a radial blur toward the sun on screen), under the sea the
// light comes through a moving, wavy surface: the waves focus it into bright sheets that hang down from the surface
// along the refracted sun direction, flicker with the waves, and fade with depth and distance. Ray-marched in world
// space: each sample is traced back up along the refracted sun ray to the surface, where a caustic-like focus
// pattern decides how much light reaches it.
vec3 underShafts(vec2 uv) {
    vec4 f = uInvVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(f.xyz / f.w - uCamPos);
    float jit = ph21(uv * vec2(1733.0, 977.0) + uTime * 37.0);
    const int N = 20; const float maxD = 26.0;
    float acc = 0.0;
    for (int i = 0; i < N; ++i) {
        float t = (float(i) + jit) / float(N) * maxD;
        vec3 p = uCamPos + dir * t;
        if (p.y > 0.0) break;
        float dep = -p.y;
        vec2 s = p.xz + uLr.xz / max(uLr.y, 0.2) * dep;        // where this point's light entered the water
        float a = pvn(s * 0.55 + vec2(uTime * 0.30, uTime * 0.11));
        float b = pvn(s * 0.55 * 1.43 + vec2(-uTime * 0.21, uTime * 0.27) + 5.3);
        float focus = pow(1.0 - abs(a - b), 9.0);                // thin bright sheets where two wave patterns meet
        acc += focus * exp(-dep * 0.07) * exp(-t * 0.085);
    }
    return uShaftCol * acc * (maxD / float(N)) * 0.07;
}
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
// ---- 0.11.0 effects
float rawZ(vec2 uv) { return texture(uDepth, uv).r; }
vec3 worldAt(vec2 uv, float d) { vec4 w = uInvVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return w.xyz / w.w; }
vec3 projUV(vec3 p) { vec4 c = uVPc * vec4(p, 1.0); return vec3(c.xy / c.w * 0.5 + 0.5, c.w); }
// SMAA-style morphological AA (single pass): find the edge orientation from luma, search along the edge up to 10
// pixels each way for its ends, and blend across it by the coverage of the line between the ends (sharp, no subpixel blur)
vec3 smaaLite(vec2 uv) {
    vec3 cC = texture(uScene, uv).rgb;
    float lC = lum(cC);
    float lL = lum(texture(uScene, uv - vec2(uTexel.x, 0.0)).rgb), lR = lum(texture(uScene, uv + vec2(uTexel.x, 0.0)).rgb);
    float lB = lum(texture(uScene, uv - vec2(0.0, uTexel.y)).rgb), lT = lum(texture(uScene, uv + vec2(0.0, uTexel.y)).rgb);
    float eL = abs(lC - lL), eR = abs(lC - lR), eT = abs(lC - lT), eB = abs(lC - lB);
    float mx = max(max(eL, eR), max(eT, eB));
    if (mx < max(0.05, lC * 0.1)) return cC;
    bool hz = max(eT, eB) >= max(eL, eR);                     // the edge runs horizontally: blend vertically
    vec2 along = hz ? vec2(uTexel.x, 0.0) : vec2(0.0, uTexel.y);
    vec2 across = hz ? vec2(0.0, uTexel.y) : vec2(uTexel.x, 0.0);
    float side = hz ? (eT > eB ? 1.0 : -1.0) : (eR > eL ? 1.0 : -1.0);
    float lO = hz ? (side > 0.0 ? lT : lB) : (side > 0.0 ? lR : lL);
    vec2 o = uv + across * side * 0.5;
    float lE = (lC + lO) * 0.5, gr = abs(lC - lO) * 0.25;
    float dn = 0.0, dp = 0.0, lN = lE, lP = lE; bool fN = false, fP = false;
    for (int i = 1; i <= 10; ++i) {
        if (!fN) { lN = lum(texture(uScene, o - along * float(i)).rgb); if (abs(lN - lE) >= gr) fN = true; else dn = float(i); }
        if (!fP) { lP = lum(texture(uScene, o + along * float(i)).rgb); if (abs(lP - lE) >= gr) fP = true; else dp = float(i); }
        if (fN && fP) break;
    }
    float span = dn + dp + 1.0;
    bool nearN = dn < dp;
    float lEnd = nearN ? lN : lP;
    bool ok = ((lEnd - lE) < 0.0) != ((lC - lE) < 0.0);       // only the end that bends toward this pixel's side
    float off = ok ? (0.5 - (min(dn, dp) + 0.5) / span) : 0.0;
    if (off <= 0.0) return cC;
    return texture(uScene, uv + across * side * off).rgb;
}
// interleaved gradient noise (Jimenez 2014, the jitter Unity HDRP / UE use for screen-space marches): a smooth,
// low-discrepancy per-pixel offset that looks like fine film grain instead of white-noise speckles
float ign(vec2 px) { px += 5.588238 * float(int(uTime * 60.0) & 63); return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715)))); }
// screen-space contact shadows: march a short ray from the visible surface toward the sun through the depth buffer
float contactSh(vec2 uv, float d, float z) {
    vec3 P = worldAt(uv, d);
    float len = clamp(z * 0.025, 0.25, 1.6);
    float jit = ign(uv / uTexel);
    float occ = 0.0;
    for (int i = 0; i < 12; ++i) {
        float t = (float(i) + jit) / 12.0 * len + 0.04;
        vec3 q = projUV(P + uSunL * t + vec3(0.0, 0.02, 0.0));
        if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
        float sz = linZ(q.xy), dz = q.z - sz;
        if (dz > 0.03 + z * 0.004 && dz < len * 0.6) { occ = 1.0 - float(i) / 12.0 * 0.6; break; }
    }
    // sun behind the camera: the march heads straight at the eye, where the depth test can't tell the surface from
    // itself (false self-shadow speckles); those contact shadows are hidden behind the objects anyway
    float back = smoothstep(0.75, 0.35, dot(uSunL, normalize(uCamPos - P)));
    return occ * smoothstep(120.0, 40.0, z) * back;
}
// screen-space ray-traced GI (RTGI): a few short rays over the hemisphere of each pixel through the depth buffer.
// A ray that hits something on screen brings back its colour (bounce light: sunlit grass tints the trunk green, the
// warm ground lights the underside of the rocks) and counts as occlusion (ambient occlusion in the creases)
vec3 rtgi(vec2 uv, float d, float z, vec3 c) {
    vec3 P = worldAt(uv, d);
    vec3 Px = worldAt(uv + vec2(uTexel.x, 0.0), rawZ(uv + vec2(uTexel.x, 0.0)));
    vec3 Py = worldAt(uv + vec2(0.0, uTexel.y), rawZ(uv + vec2(0.0, uTexel.y)));
    vec3 N = normalize(cross(Px - P, Py - P));
    if (dot(N, uCamPos - P) < 0.0) N = -N;
    vec3 T = normalize(abs(N.y) < 0.9 ? cross(N, vec3(0.0, 1.0, 0.0)) : cross(N, vec3(1.0, 0.0, 0.0))), B = cross(N, T);
    ivec2 ip = ivec2(uv / uTexel) & 3;
    float rot = (float(ip.x * 4 + ip.y) + 0.5) / 16.0 * 6.2831853 + fract(uTime * 0.37) * 0.0;
    int rays = uRtgi >= 2 ? 6 : 3;
    float maxL = clamp(z * 0.05, 0.5, 3.5);
    vec3 bounce = vec3(0.0); float ao = 0.0;
    for (int r = 0; r < 6; ++r) {
        if (r >= rays) break;
        float a = rot + float(r) * 6.2831853 / float(rays);
        float el = 0.35 + 0.5 * fract(float(r) * 0.618 + float(ip.x) * 0.25);
        vec3 dir = normalize((T * cos(a) + B * sin(a)) * sqrt(1.0 - el * el) + N * el);
        for (int i = 1; i <= 6; ++i) {
            float t = maxL * float(i * i) / 36.0;
            vec3 q = projUV(P + N * 0.03 + dir * t);
            if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
            float sz = linZ(q.xy), dz = q.z - sz;
            if (dz > 0.04 && dz < t + 0.3) {
                vec4 h = texture(uScene, q.xy);
                float w = 1.0 - t / (maxL * 1.1);
                bounce += h.rgb * (1.0 - h.a) * w; ao += w;
                break;
            }
        }
    }
    bounce /= float(rays); ao /= float(rays);
    float fade = smoothstep(160.0, 60.0, z) * uRtgiAmt;
    vec3 tint = c / max(lum(c), 0.05);
    return mix(c, c * (1.0 - 0.38 * ao) + bounce * tint * 0.12, fade);
}
float pwsh(vec3 p) {
    if (uPShOn.x < 0.5) return 1.0;
    vec4 l = uPWVP * vec4(p, 1.0); vec3 q = l.xyz / l.w * 0.5 + 0.5;
    if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0 || q.z > 1.0) return 1.0;
    return texture(uPWShadow, vec3(q.xy, q.z - 0.002));
}
float pfsh(vec3 p) {
    if (uPShOn.y < 0.5) return 1.0;
    vec4 l = uPFVP * vec4(p, 1.0); vec3 q = l.xyz / l.w * 0.5 + 0.5;
    if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0 || q.z > 1.0) return 1.0;
    return texture(uPFShadow, vec3(q.xy, q.z - 0.001));
}
// volumetric fog: march the view ray through height fog; each step looks up the world / horizon shadow maps, so
// the shadows of trees and mountains cut visible light shafts through the haze (strongest toward the sun)
vec4 volFog(vec2 uv, float z, bool sky) {
    vec4 f = uInvVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = normalize(f.xyz / f.w - uCamPos);
    float maxD = min(sky ? uVolFog.w : z, uVolFog.w);
    int N = int(uVolFog.z);
    float jit = ph21(uv / uTexel + uTime * 29.0);
    float dt = maxD / float(N);
    float mu = dot(dir, uSunL);
    float g = 0.55, ph = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * mu, 1.5) * 0.08 + 0.05;
    float trans = 1.0, acc = 0.0;
    for (int i = 0; i < 32; ++i) {
        if (i >= N) break;
        vec3 p = uCamPos + dir * (dt * (float(i) + jit));
        float dens = uVolFog.y * exp(-max(p.y - uMistYp, 0.0) / 55.0);
        float vis = min(pwsh(p), pfsh(p));
        acc += dens * vis * trans * dt;
        trans *= exp(-dens * dt * 0.6);
    }
    return vec4(uVolCol * acc * ph * 6.0, trans);
}
// camera lens flare from a texture atlas (ui/flare.png: sun glow, round ghost, large faint disc, veil), placed like
// a real lens: glow and veil on the sun, round ghosts and faint discs along the sun -> screen centre axis. Visibility = how much of the sun is open bright sky (hills, character, clouds hide it).
uniform sampler2D uFlareTex;
vec3 flareCell(int cell, vec2 q) {                      // q in -1..1 inside the sprite
    if (abs(q.x) >= 1.0 || abs(q.y) >= 1.0) return vec3(0.0);
    vec3 t = textureLod(uFlareTex, vec2((q.x * 0.5 + 0.5 + float(cell)) * 0.25, q.y * 0.5 + 0.5), 0.0).rgb;
    return t * t;
}
vec2 rot2(vec2 v, float a) { float c = cos(a), s = sin(a); return vec2(c * v.x - s * v.y, s * v.x + c * v.y); }
vec3 lensFlare(vec2 uv, vec2 sp, float asp) {
    float vis = 0.0;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2.39996, r = 0.004 + 0.012 * fract(float(i) * 0.618);
        vec4 s = texture(uScene, sp + vec2(cos(a) / asp, sin(a)) * r);
        vis += s.a * smoothstep(0.75, 0.98, lum(s.rgb));
    }
    vis /= 12.0;
    if (vis < 0.003) return vec3(0.0);
    vec2 pa = vec2(asp, 1.0);
    vec2 c = vec2(0.5);
    vec2 axis = c - sp;
    float far = clamp(length(axis * pa) / 0.9, 0.0, 1.0);   // ghosts grow brighter as the sun nears the edge
    vec3 f = vec3(0.0);
    // like the reference photo (Docs/flare-76254.jpg): a soft white sun glow with a wide veil, small round
    // coloured ghosts along the sun -> centre line and a few large, very faint discs. No hexagons, no streak.
    vec2 d = (uv - sp) * pa;
    f += flareCell(0, d / 0.26) * vec3(1.0, 0.97, 0.92) * 0.70;
    f += flareCell(3, d / 0.95) * vec3(0.80, 0.88, 1.0) * 0.10;        // veiling glare that pales the sky
    // small ghosts: position on the axis (0 = sun, 1 = centre, 2 = mirrored), size, tint, intensity
    float gp[8] = float[8](0.12, 0.20, 0.55, 0.78, 1.05, 1.30, 1.55, 1.92);
    float gs[8] = float[8](0.010, 0.016, 0.012, 0.020, 0.016, 0.024, 0.018, 0.034);
    vec3 gc[8] = vec3[8](vec3(0.70, 1.00, 0.45), vec3(1.00, 0.80, 0.50), vec3(0.55, 0.95, 0.85), vec3(1.00, 0.62, 0.35),
                         vec3(0.95, 0.95, 0.80), vec3(1.00, 0.70, 0.40), vec3(0.50, 0.85, 1.00), vec3(0.40, 1.00, 0.70));
    float gi[8] = float[8](0.50, 0.30, 0.28, 0.40, 0.45, 0.42, 0.32, 0.35);
    for (int i = 0; i < 8; ++i) {
        vec2 gpos = sp + axis * gp[i];
        f += flareCell(1, (uv - gpos) * pa / gs[i]) * gc[i] * gi[i] * (0.6 + 0.4 * far);
    }
    // large faint discs (pale haze circles in the photo)
    float dp[3] = float[3](0.42, 1.18, 1.70);
    float ds[3] = float[3](0.060, 0.110, 0.085);
    vec3 dc[3] = vec3[3](vec3(0.85, 0.95, 1.0), vec3(1.0, 0.90, 0.85), vec3(0.75, 1.0, 0.90));
    for (int i = 0; i < 3; ++i) {
        vec2 gpos = sp + axis * dp[i];
        f += flareCell(2, (uv - gpos) * pa / ds[i]) * dc[i] * 0.055 * (0.5 + 0.5 * far);
    }
    return f * vis;
}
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
    vec3 c;
    if (uUnder > 0.5) {   // under water: the picture wobbles a little (refraction in moving water)
        vec2 w = vec2(sin(vUV.y * 38.0 + uTime * 2.1), cos(vUV.x * 31.0 + uTime * 1.7)) * 0.0018;
        c = texture(uScene, vUV + w).rgb;
        c += underShafts(vUV);
    } else {
        vec2 uvH = vUV;
        if (uHeat > 0.001) {   // heat haze: the air over hot ground shimmers (stronger far away, low over the land)
            float zH = linZ(vUV);
            float k = uHeat * smoothstep(20.0, 260.0, zH) * (zH < uNF.y * 0.97 ? 1.0 : 0.0);
            vec2 n = vec2(pvn(vUV * vec2(90.0, 140.0) + vec2(0.0, -uTime * 3.1)), pvn(vUV * vec2(110.0, 70.0) + vec2(uTime * 1.3, -uTime * 2.2))) - 0.5;
            uvH += n * k * vec2(0.0025, 0.004);
        }
        c = uFxaa == 1 ? fxaa(uvH) : uFxaa == 2 ? smaaLite(uvH) : texture(uScene, uvH).rgb;
        float sa = texture(uScene, vUV).a;
        if (uContact > 0.001 || uRtgi > 0 || uVolFog.x > 0.5) {
            float d = rawZ(vUV), z = linZ(vUV);
            bool sky = z > uNF.y * 0.97;
            // the sea floor seen through the (depth-less) water surface gets no contact shadow / GI: they would
            // speckle the shallows with jittered dark dots
            bool subSea = !sky && uCamPos.y > 0.0 && worldAt(vUV, d).y < 0.08;
            if (!sky && sa < 0.5 && !subSea) {
                if (uRtgi > 0) c = rtgi(vUV, d, z, c);
                if (uContact > 0.001 && sa < 0.1) c *= 1.0 - uContact * contactSh(vUV, d, z);
            }
            if (uVolFog.x > 0.5) { vec4 vf = volFog(vUV, z, sky); c = c * mix(1.0, vf.a, sky ? 0.3 : 1.0) + vf.rgb; }
        }
        if (uDof > 0.01) c = dof(vUV, c);
        if (uSharpen > 0.0) {   // SharpenV3: centre minus the four diagonal neighbours
            vec3 sd = texture(uScene, vUV + vec2(-1, -1) * uTexel).rgb + texture(uScene, vUV + vec2(-1, 1) * uTexel).rgb
                    + texture(uScene, vUV + vec2(1, -1) * uTexel).rgb + texture(uScene, vUV + vec2(1, 1) * uTexel).rgb;
            c = max(c * (1.0 + 4.0 * uSharpen) - sd * uSharpen, 0.0);
        }
        if (uSplit > 0.0) {     // GlitchRGBSplit, slow and subtle: red / blue fringes toward the screen edges
            float t = uTime * 6.0 * 0.15, a = (1.0 + sin(t)) * 0.5 * (1.0 + sin(t * 2.0) * 0.5);
            float sa = (0.25 + 0.75 * a * a * a) * 0.05 * uSplit * length(vUV - 0.5);
            c = vec3(texture(uScene, vUV + vec2(sa, 0.0)).r, c.g, texture(uScene, vUV - vec2(sa, 0.0)).b);
        }
        if (uCanvasFog > 0.0) { // CorgiFX CanvasFog: depth fog broken up by a tiling noise texture (drifting mist)
            float z = linZ(vUV);
            if (z < uNF.y * 0.97) {
                float ff = smoothstep(4.0, 260.0, z) * uCanvasFog;
                vec2 nuv = vUV * vec2(uTexel.y / uTexel.x, 1.0) * 1.6 + vec2(uTime * 0.004, uTime * 0.0015);
                float nz = texture(uFogNoise, nuv).x * 0.6 + texture(uFogNoise, nuv * 2.7 - uTime * 0.003).x * 0.4;
                ff = clamp(ff - (1.0 - ff) * nz, 0.0, 1.0);
                c = mix(c, uCanvasCol, ff);
            }
        }
    }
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
    if (uFlare > 0.001) c += lensFlare(vUV, uSunUV, uTexel.y / uTexel.x) * uRayCol * uFlare;
    if (uBlur > 0.001) {   // pause menu background: 0.12.1 just a light blur (was a wide mip-4 smear), a little darker
        vec3 bl = vec3(0.0); float wsum = 0.0;
        for (int i = 0; i < 12; ++i) {
            float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 12.0) * 0.0045;
            vec2 o = vec2(cos(a) * uTexel.x / uTexel.y, sin(a)) * r;
            float wt = 1.0 - r / 0.006;
            bl += textureLod(uScene, vUV + o, 1.0).rgb * wt; wsum += wt;
        }
        bl /= wsum;
        c = mix(c, bl * 0.62, uBlur);
    }
    if (uGrade > 0.0) {   // moody misty dusk (Docs reference photo): almost colourless, cold grey-green, lifted blacks
        float l = lum(c);
        c = mix(c, vec3(l) * vec3(0.92, 1.0, 0.985), uGrade * 0.82);
        c = c * (1.0 - 0.07 * uGrade) + vec3(0.035, 0.042, 0.042) * uGrade;
    }
    if (uBleach > 0.0) {   // BleachBypass (silver retention): harsh, desaturated, high contrast
        float l = dot(c, vec3(0.222, 0.707, 0.071)), L = clamp(10.0 * (l - 0.45), 0.0, 1.0);
        vec3 r1 = 2.0 * c * l, r2 = 1.0 - 2.0 * (1.0 - l) * (1.0 - c);
        c = mix(c, mix(r1, r2, L), uBleach);
    }
    if (uLens.a > 0.0) {   // LensFilter: a coloured filter on the lens, strongest in the mid tones
        float l = dot(c, vec3(0.222, 0.707, 0.071));
        vec3 fc = mix(vec3(0.0), uLens.rgb, clamp(l * 2.0, 0.0, 1.0));
        fc = mix(fc, vec3(1.0), clamp(l - 0.5, 0.0, 1.0) * 2.0);
        c = mix(c, fc, clamp(l * uLens.a, 0.0, 1.0));
    }
    if (uWB.x != 0.0 || uWB.y != 0.0) {   // WhiteBalance (temperature, tint) in LMS space
        float t1 = uWB.x * 10.0 / 6.0, t2 = uWB.y * 10.0 / 6.0;
        float x = 0.31271 - t1 * (t1 < 0.0 ? 0.1 : 0.05), y = 2.87 * x - 3.0 * x * x - 0.27509507 + t2 * 0.05;
        float X = x / y, Z = (1.0 - x - y) / y;
        vec3 w2 = vec3(0.7328 * X + 0.4296 - 0.1624 * Z, -0.7036 * X + 1.6975 + 0.0061 * Z, 0.0030 * X + 0.0136 + 0.9834 * Z);
        vec3 bal = vec3(0.949237, 1.03542, 1.08728) / w2;
        mat3 toL = mat3(3.90405e-1, 7.08416e-2, 2.31082e-2, 5.49941e-1, 9.63172e-1, 1.28021e-1, 8.92632e-3, 1.35775e-3, 9.36245e-1);
        mat3 fromL = mat3(2.85847, -2.10182e-1, -4.18120e-2, -1.62879, 1.15820, -1.18169e-1, -2.48910e-2, 3.24281e-4, 1.06867);
        c = max(fromL * ((toL * c) * bal), 0.0);
    }
    c = c * (0.6 + uBright * 0.8);
    c = (c - 0.5) * (0.6 + uContrast * 0.8) + 0.5;
    c = mix(vec3(lum(c)), c, uSat * 2.0);
    // vignette (0.11.0): a natural lens fall-off (cos^4 law) on the aspect-corrected radius, gentle in the middle
    vec2 q = (vUV - 0.5) * vec2(uAspect, 1.0) * 0.9;
    float vv = 1.0 / (1.0 + dot(q, q) * 1.6); vv *= vv;
    c *= mix(1.0, vv, uVignette);
    if (uGrain > 0.0) {   // film grain, strongest in the shadows
        float n = fract(sin(dot(floor(vUV / uTexel) + fract(uTime * 7.31) * 113.0, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
        c += n * uGrain * (0.35 + 0.65 * (1.0 - lum(c)));
    }
    oCol = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

// ---------------------------------------------------------------- frame generation (0.11.0)
// Every other frame is not rendered: the last finished image is re-projected to the new camera with the depth
// buffer (backward fixed-point search: for each new pixel, find the old pixel whose world point lands on it).
// The world moves with the camera at the full frame rate while the GPU renders only half the frames. Our own
// take on what frame generators such as Lossless Scaling / FSR 3 frame generation do, done inside the engine so
// it has the real depth and camera instead of guessing motion from two images.
static const char* kFrameGenFS = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D uSrc; uniform sampler2D uDepth; uniform mat4 uInvOld; uniform mat4 uNewVP; uniform vec2 uSrcSize;
in vec2 vUV; out vec4 oCol;
vec2 proj(vec2 s) {
    float d = texture(uDepth, s).r;
    vec4 w = uInvOld * vec4(s * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    vec4 c = uNewVP * vec4(w.xyz / w.w, 1.0);
    return c.w > 0.0 ? c.xy / c.w * 0.5 + 0.5 : s;
}
void main() {
    vec2 s = vUV;
    for (int i = 0; i < 4; ++i) s = clamp(s + (vUV - proj(s)), vec2(0.0), vec2(1.0));
    // disocclusion: where the search did not converge, take the far side (background) of the 4 neighbours
    float err = length((proj(s) - vUV) * uSrcSize);
    vec3 c = texture(uSrc, s).rgb;
    if (err > 1.5) {
        vec2 t = 1.0 / uSrcSize * 2.0; float best = -1.0; vec2 bs = s;
        for (int k = 0; k < 4; ++k) {
            vec2 o = vec2(k == 0 ? t.x : k == 1 ? -t.x : 0.0, k == 2 ? t.y : k == 3 ? -t.y : 0.0) * 3.0;
            float d = texture(uDepth, s + o).r;
            if (d > best) { best = d; bs = s + o; }
        }
        c = texture(uSrc, bs).rgb;
    }
    oCol = vec4(c, 1.0);
}
)";

// ---------------------------------------------------------------- FSR 1.0 style upscale (0.11.0)
// Edge-adaptive spatial upscaling after AMD FidelityFX Super Resolution 1 (MIT): EASU-like - a 12-tap Lanczos-2
// approximation whose kernel is stretched along the local edge direction (from the luma gradient) and de-rung by
// clamping to the 2x2 neighbourhood - followed by RCAS-like contrast-adaptive sharpening limited by local contrast.
// A simplified one-pass port for GLES 3, not AMD's reference code.
static const char* kFsrFS = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D uSrc; uniform vec2 uSrcSize; uniform float uSharp;
in vec2 vUV; out vec4 oCol;
float L(vec3 c) { return dot(c, vec3(0.5, 1.0, 0.5)); }
vec3 T(vec2 p) { return texture(uSrc, (p + 0.5) / uSrcSize).rgb; }
void main() {
    vec2 pp = vUV * uSrcSize - 0.5;
    vec2 fp = floor(pp), f = pp - fp;
    //    b c
    //  e f g h
    //  i j k l
    //    n o
    vec3 b = T(fp + vec2(0, -1)), c = T(fp + vec2(1, -1));
    vec3 e = T(fp + vec2(-1, 0)), ff = T(fp), g = T(fp + vec2(1, 0)), h = T(fp + vec2(2, 0));
    vec3 i = T(fp + vec2(-1, 1)), j = T(fp + vec2(0, 1)), k = T(fp + vec2(1, 1)), l = T(fp + vec2(2, 1));
    vec3 n = T(fp + vec2(0, 2)), o = T(fp + vec2(1, 2));
    float lb = L(b), lc = L(c), le = L(e), lf = L(ff), lg = L(g), lh = L(h), li = L(i), lj = L(j), lk = L(k), ll = L(l), ln = L(n), lo = L(o);
    // edge direction (bilinear blend of the 4 central gradients)
    vec2 dF = vec2(lg - le, lj - lb), dG = vec2(lh - lf, lk - lc), dJ = vec2(lk - li, ln - lf), dK = vec2(ll - lj, lo - lg);
    vec2 dir = mix(mix(dF, dG, f.x), mix(dJ, dK, f.x), f.y);
    float dl = length(dir);
    dir = dl > 1e-4 ? dir / dl : vec2(1.0, 0.0);
    float edge = clamp(dl * 2.0, 0.0, 1.0); edge *= edge;
    float stretch = 1.0 + edge * 1.2;                  // longer kernel along the edge
    float lob = 0.5 - 0.29 * edge;                      // negative lobe: stronger on edges
    vec3 acc = vec3(0.0); float wsum = 0.0;
    vec2 offs[12] = vec2[12](vec2(0, -1), vec2(1, -1), vec2(-1, 0), vec2(0, 0), vec2(1, 0), vec2(2, 0), vec2(-1, 1), vec2(0, 1), vec2(1, 1), vec2(2, 1), vec2(0, 2), vec2(1, 2));
    vec3 cols[12] = vec3[12](b, c, e, ff, g, h, i, j, k, l, n, o);
    for (int t = 0; t < 12; ++t) {
        vec2 d = offs[t] - f;
        vec2 r = vec2(dot(d, dir), dot(d, vec2(-dir.y, dir.x)) / stretch);
        float x = min(dot(r, r), 4.0 - 1e-3);
        float wb = (2.0 / 5.0) * x - 1.0, ww = lob * x - 1.0;
        float w = (25.0 / 16.0 * wb * wb - (25.0 / 16.0 - 1.0)) * (ww * ww);
        acc += cols[t] * w; wsum += w;
    }
    vec3 mn = min(min(ff, g), min(j, k)), mx = max(max(ff, g), max(j, k));
    vec3 col = clamp(acc / max(wsum, 1e-4), mn, mx);
    // RCAS-like sharpening: push away from the local average, limited so it never overshoots the neighbourhood
    vec3 avg = (ff + g + j + k) * 0.25;
    vec3 hi3 = max(mx, max(b, max(c, max(e, max(h, max(i, max(l, max(n, o)))))))), lo3 = min(mn, min(b, min(c, min(e, min(h, min(i, min(l, min(n, o))))))));
    vec3 amp = clamp(min(lo3, 1.0 - hi3) / max(hi3, 1e-3), 0.0, 1.0);
    col = clamp(col + (col - avg) * uSharp * sqrt(amp), mn * 0.9, mx * 1.1 + 0.02);
    oCol = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";

// ---------------------------------------------------------------- grass (instanced clumps, see grass.h)
static const char* kGrassVS = R"(#version 300 es
layout(location=0) in vec4 aCard;      // 0.12.7 photo grass cards: card x (-0.5 .. 0.5), t (0 root .. 1 top), card index, 0
layout(location=1) in vec4 aCardP;     // card angle, offset x, offset z (fraction of the width), u flip
layout(location=2) in vec4 aInst;      // world x, y, z, variant + rotation fraction (-1 = none)
layout(location=3) in vec2 aGrad;      // ground slope dy/dx, dy/dz under the clump
uniform mat4 uVP; uniform mat4 uLightVP; uniform vec3 uCamPos; uniform vec3 uPlayer;
uniform float uTime; uniform float uFar; uniform float uWidthMul;
out vec3 vWPos; out vec3 vN; out vec4 vLPos; out float vT; out float vVar; out float vRnd; out vec2 vUV;
uniform float uSnowFlat;   // fresh snow presses the grass down
const float kH[7] = float[7](0.12, 0.20, 0.30, 0.42, 0.58, 0.78, 1.05);
// atlas slots (u0, v0, u1, v1) and width / height: 0-5 photo grass clumps (5 = dry), 6-11 single tufts
const vec4 kUV[12] = vec4[12](vec4(0.0020, 0.1855, 0.2480, 0.3333), vec4(0.2520, 0.1797, 0.4976, 0.3333), vec4(0.5020, 0.1283, 0.7480, 0.3333),
    vec4(0.7520, 0.2116, 0.9980, 0.3333), vec4(0.0020, 0.4551, 0.2480, 0.6667), vec4(0.2520, 0.5189, 0.4980, 0.6667),
    vec4(0.5718, 0.3359, 0.6777, 0.6667), vec4(0.8125, 0.3359, 0.9370, 0.6667), vec4(0.0762, 0.6693, 0.1738, 1.0000),
    vec4(0.2983, 0.6693, 0.4512, 1.0000), vec4(0.5405, 0.6693, 0.7095, 1.0000), vec4(0.7607, 0.6693, 0.9888, 1.0000));
const float kAsp[12] = float[12](2.220, 2.131, 1.600, 2.695, 1.551, 2.220, 0.427, 0.502, 0.394, 0.616, 0.681, 0.919);
float h1(float x) { return fract(sin(x * 91.3458) * 47453.5453); }
void main() {
    vUV = vec2(0.0);
    if (aInst.w < 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vWPos = vec3(0.0); vN = vec3(0.0, 1.0, 0.0); vLPos = vec4(0.0); vT = 0.0; vVar = 0.0; vRnd = 0.0; return; }
    int vi = int(floor(aInst.w));
    float rot = fract(aInst.w) * 6.2831853;
    float rnd = fract(sin(dot(aInst.xz, vec2(12.9898, 78.233))) * 43758.5453);
    float k = aCard.z;
    // which photo: dense clumps everywhere (the dry one rarely), in the taller meadow grass also single tall tufts
    float r1 = h1(rnd * 13.1 + k * 3.7), r2 = h1(rnd * 7.3 + 1.7);
    int slot = int(mod(floor(rnd * 5.0) + k * 2.0, 5.0));
    if (r1 < 0.07) slot = 5;
    float camD = length(aInst.xz - uCamPos.xz);
    bool tuft = vi >= 3 && r2 < 0.12 + 0.06 * float(vi - 3) && k > 1.5 && camD < uFar * 0.45;
    if (tuft) slot = 6 + int(floor(r1 * 5.999));
    float hv = kH[vi] * (tuft ? 0.9 : 0.66 + 0.1 * float(vi < 3 ? 3 - vi : 0)) * (0.8 + 0.4 * h1(rnd * 5.1 + k));
    float h = hv * (1.0 - 0.55 * uSnowFlat);
    float w = hv * kAsp[slot] * (tuft ? 0.9 : 1.0) * clamp(uWidthMul, 1.0, 1.7);
    float a = aCardP.x + rot;
    vec2 d = vec2(cos(a), sin(a));
    vec2 off = vec2(aCardP.y * cos(rot) - aCardP.z * sin(rot), aCardP.y * sin(rot) + aCardP.z * cos(rot)) * w * 0.5;
    vec2 b = d * aCard.x * w + off;
    vec3 root = aInst.xyz + vec3(b.x, dot(b, aGrad) - 0.02, b.y);
    float dist = length(aInst.xyz - uCamPos);
    float fade = 1.0 - smoothstep(uFar * 0.75, uFar, dist);
    h *= fade;
    float t = aCard.y;
    float t2 = t * t;
    // bend: a light breeze flutter + pushed aside by the player
    float wv = sin(uTime * 2.6 + aInst.x * 0.9 + aInst.z * 0.7 + k) * 0.25;
    vec2 bend = vec2(0.8, 0.6) * wv * 0.12;
    vec2 pd = aInst.xz - uPlayer.xz;
    float pl = length(pd);
    float push = (1.0 - smoothstep(0.3, 1.0, pl)) * step(abs(aInst.y - uPlayer.y), 1.5);
    bend += (pl > 1e-3 ? pd / pl : d) * push * 1.3;
    float bl = length(bend);
    float sag = 1.0 / sqrt(1.0 + bl * bl * t2);
    vec3 p = root + vec3(bend.x * h * t2, h * t * sag, bend.y * h * t2);
    vWPos = p;
    vN = normalize(vec3(-d.y, 0.0, d.x) * 0.35 + vec3(bend.x, 0.0, bend.y) * 0.2 + vec3(0.0, 1.0, 0.0));
    vLPos = uLightVP * vec4(p, 1.0);
    vT = t; vVar = float(vi) / 6.0; vRnd = rnd;
    vec4 uv = kUV[slot];
    float uu = aCard.x + 0.5; if (aCardP.w > 0.5) uu = 1.0 - uu;
    vUV = vec2(mix(uv.x, uv.z, uu), mix(uv.w, uv.y, t));
    gl_Position = uVP * vec4(p, 1.0);
}
)";
// alpha test of the photo cards; further away (smaller mip levels) the cut-off is lowered so thin blades do not vanish
#define ZGRASS_ALPHA R"(
uniform sampler2D uGrassTex;
float grassAlpha(vec2 uv, out vec3 rgb) {
    vec4 c = texture(uGrassTex, uv);
    rgb = c.rgb;
    vec2 px = uv * vec2(2048.0, 1536.0);
    float lod = 0.5 * log2(max(max(dot(dFdx(px), dFdx(px)), dot(dFdy(px), dFdy(px))), 1.0));
    return c.a * (1.0 + 0.32 * lod);
}
)"
static const char* kGrassShFS = "#version 300 es\nprecision mediump float;\n" ZGRASS_ALPHA R"(
in vec2 vUV;
void main() { vec3 c; if (grassAlpha(vUV, c) < 0.5) discard; }
)";
static const char* kGrassFS = "#version 300 es\nprecision highp float;\nprecision highp int;\n" ZLIGHT_COMMON ZGRASS_ALPHA R"(
in vec3 vWPos; in vec3 vN; in vec4 vLPos; in float vT; in float vVar; in float vRnd; in vec2 vUV;
out vec4 oCol;
void main() {
    vec3 tex;
    if (grassAlpha(vUV, tex) < 0.5) discard;
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = normalize(N * vec3(-1.0, 1.0, -1.0));
    vec3 alb = pow(tex, vec3(2.2)) * mix(0.62, 0.78, vRnd);           // photo albedo, a little darker like the terrain
    alb *= mix(vec3(1.0), vec3(1.06, 1.0, 0.86), vRnd * 0.6);           // slight hue variety between clumps
    alb = seasonGrass(alb, vRnd);
    float ao = mix(0.45, 1.0, smoothstep(0.0, 0.55, vT));
    alb = mix(alb, vec3(0.78, 0.81, 0.86), clamp(uSnow * smoothstep(uSnowY - 6.4, uSnowY + 6.4, vWPos.y) * 1.3 - (1.0 - vT) * 0.5, 0.0, 1.0) * 0.85);
    vec3 L = normalize(uSunDir), V = normalize(uCamPos - vWPos);
    float nl = dot(N, L);
    float sh = shadowAll(vLPos, vWPos, nl) * cloudSh(vWPos);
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

// ---------------------------------------------------------------- map screen: tile quads and the weather radar layer
static const char* kMapVS = R"(#version 300 es
uniform vec2 uScreen; uniform vec4 uRect; uniform vec4 uWRect;
out vec2 vUV; out vec2 vW;
void main() {
    vec2 p = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vUV = p; vW = uWRect.xy + p * uWRect.zw;
    vec2 s = uRect.xy + p * uRect.zw;
    gl_Position = vec4(s.x / uScreen.x * 2.0 - 1.0, 1.0 - s.y / uScreen.y * 2.0, 0.0, 1.0);
}
)";
static const char* kMapFS = R"(#version 300 es
precision mediump float;
uniform sampler2D uTex; uniform float uAlpha;
in vec2 vUV; in vec2 vW; out vec4 oCol;
void main() { oCol = vec4(texture(uTex, vUV).rgb, uAlpha); }
)";
// weather radar: rain as the usual radar colours (green - yellow - orange - red), cloud as soft white, fog banks as
// lilac grey, summer heat as a warm orange wash, all from the same weather field the sky uses
static const char* kMapWxFS = R"(#version 300 es
precision highp float;
precision highp int;
uniform sampler2D uWx; uniform vec4 uWxXf; uniform float uAlpha; uniform float uTime;
in vec2 vUV; in vec2 vW; out vec4 oCol;
void main() {
    vec2 uv = (vW - uWxXf.xy) / uWxXf.z + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) { oCol = vec4(0.0); return; }
    vec4 w = texture(uWx, uv);
    float cover = clamp((w.r - 0.04) / 0.9, 0.0, 1.0);
    vec4 c = vec4(1.0, 1.0, 1.0, smoothstep(0.25, 0.9, cover) * 0.28);
    c = mix(c, vec4(0.80, 0.74, 0.88, 0.45), smoothstep(0.3, 0.8, w.b));
    c = mix(c, vec4(1.0, 0.55, 0.15, 0.22), smoothstep(0.4, 0.9, w.a) * (1.0 - c.a));
    float r = w.g;
    if (r > 0.08) {
        vec3 rc = r < 0.35 ? mix(vec3(0.15, 0.75, 0.25), vec3(0.10, 0.55, 0.15), (r - 0.08) / 0.27)
                : r < 0.6 ? mix(vec3(0.95, 0.90, 0.15), vec3(1.0, 0.65, 0.10), (r - 0.35) / 0.25)
                : mix(vec3(1.0, 0.40, 0.08), vec3(0.85, 0.08, 0.10), clamp((r - 0.6) / 0.3, 0.0, 1.0));
        c = vec4(rc, mix(0.45, 0.75, smoothstep(0.08, 0.6, r)));
    }
    oCol = vec4(c.rgb, c.a * uAlpha);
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
