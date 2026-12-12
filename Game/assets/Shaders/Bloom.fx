// Bloom.fx - Zumiez GLSL ES port (bloom part only) of BloomAndLensFlares by Marty McFly / Ganossa, ReShade.
// iBloomMixmode: 0 linear add, 1 screen, 2 screen with saturation, 3 lighten.
#technique BloomAndLensFlares
#pragma mips
uniform float iBloomMixmode = 2.0;
uniform float fBloomThreshold = 0.8;
uniform float fBloomAmount = 0.8;
uniform float fBloomSaturation = 0.8;
uniform vec3 fBloomTint = vec3(0.7, 0.8, 1.0);
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 b = texLod(uv, 3.0) * 0.3 + texLod(uv, 4.0) * 0.35 + texLod(uv, 5.0) * 0.35;
    b = max(b - fBloomThreshold, 0.0) / max(1.0 - fBloomThreshold, 0.05);
    float bl = luma(b);
    b = mix(vec3(bl), b, fBloomSaturation) * fBloomTint * fBloomAmount;
    if (iBloomMixmode < 0.5) return c + b;
    if (iBloomMixmode < 1.5) return 1.0 - (1.0 - c) * (1.0 - b);
    if (iBloomMixmode < 2.5) { vec3 s = 1.0 - (1.0 - c) * (1.0 - b); return mix(s, s * (1.0 + 0.2 * (s - luma(s))), 0.5); }
    return max(c, b);
}
