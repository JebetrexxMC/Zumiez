// CAS.fx - Zumiez GLSL ES port of AMD FidelityFX Contrast Adaptive Sharpening (CAS), MIT (c) Advanced Micro Devices.
#technique ContrastAdaptiveSharpen
uniform float Contrast = 0.0;     // 0.0 .. 1.0
uniform float Sharpening = 1.0;   // 0.0 .. 1.0
vec3 fx(vec2 uv) {
    vec3 a = texOff(uv, vec2(-1.0, -1.0)), b = texOff(uv, vec2(0.0, -1.0)), c = texOff(uv, vec2(1.0, -1.0));
    vec3 d = texOff(uv, vec2(-1.0, 0.0)), e = tex(uv), f = texOff(uv, vec2(1.0, 0.0));
    vec3 g = texOff(uv, vec2(-1.0, 1.0)), h = texOff(uv, vec2(0.0, 1.0)), i = texOff(uv, vec2(1.0, 1.0));
    vec3 mnRGB = min(min(min(d, e), min(f, b)), h);
    vec3 mnRGB2 = min(mnRGB, min(min(a, c), min(g, i)));
    mnRGB += mnRGB2;
    vec3 mxRGB = max(max(max(d, e), max(f, b)), h);
    vec3 mxRGB2 = max(mxRGB, max(max(a, c), max(g, i)));
    mxRGB += mxRGB2;
    vec3 rcpMRGB = 1.0 / max(mxRGB, 1e-4);
    vec3 ampRGB = clamp(min(mnRGB, 2.0 - mxRGB) * rcpMRGB, 0.0, 1.0);
    ampRGB = inversesqrt(max(ampRGB, 1e-4));
    float peak = -3.0 * Contrast + 8.0;
    vec3 wRGB = -(1.0 / (ampRGB * peak));
    vec3 rcpWeightRGB = 1.0 / (4.0 * wRGB + 1.0);
    vec3 window = (b + d) + (f + h);
    vec3 outColor = clamp((window * wRGB + e) * rcpWeightRGB, 0.0, 1.0);
    return mix(e, outColor, Sharpening);
}
