// AdaptiveSharpen.fx - Zumiez GLSL ES port (single pass, simplified) of AdaptiveSharpen by bacondither, ReShade.
// Sharpens more where there is little detail, limits overshoot (light / dark) so edges stay clean.
#technique AdaptiveSharpen
uniform float curve_height = 1.0;   // main strength, 0.01 .. 2.0
uniform float curveslope = 0.5;
uniform float L_overshoot = 0.003;
uniform float D_overshoot = 0.009;
uniform float L_compr_low = 0.167;
uniform float D_compr_low = 0.250;
uniform float scale_lim = 0.1;
uniform float scale_cs = 0.056;
uniform float pm_p = 0.7;
uniform float L_compr_high = 0.334;
uniform float D_compr_high = 0.500;
vec3 fx(vec2 uv) {
    vec3 e = tex(uv);
    float lc = luma(e);
    float n = luma(texOff(uv, vec2(0.0, -1.0))), s = luma(texOff(uv, vec2(0.0, 1.0)));
    float w = luma(texOff(uv, vec2(-1.0, 0.0))), ea = luma(texOff(uv, vec2(1.0, 0.0)));
    float nw = luma(texOff(uv, vec2(-1.0, -1.0))), ne = luma(texOff(uv, vec2(1.0, -1.0)));
    float sw = luma(texOff(uv, vec2(-1.0, 1.0))), se = luma(texOff(uv, vec2(1.0, 1.0)));
    float blur = (2.0 * (n + s + w + ea) + (nw + ne + sw + se) + 4.0 * lc) / 16.0;
    float edge = abs(n - s) + abs(w - ea) + 0.5 * (abs(nw - se) + abs(ne - sw));
    float weight = curve_height / (1.0 + curveslope * 40.0 * edge * edge);
    float sharpdiff = (lc - blur) * weight * 2.0;
    float mx = max(max(max(n, s), max(w, ea)), lc), mn = min(min(min(n, s), min(w, ea)), lc);
    float hi = mx + L_overshoot - lc, lo = lc - (mn - D_overshoot);
    sharpdiff = sharpdiff > 0.0 ? min(sharpdiff, hi * (1.0 + L_compr_low * 4.0)) : max(sharpdiff, -lo * (1.0 + D_compr_low * 4.0));
    return e + sharpdiff;
}
