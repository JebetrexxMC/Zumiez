// Colourfulness.fx - Zumiez GLSL ES port of Colourfulness by bacondither (ReShade), MIT-style licence.
// Raises colourfulness with a soft limit so that already vivid colours do not clip.
#technique Colourfulness
uniform float colourfulness = 0.4;    // -1.0 .. 2.0
uniform float lim_luma = 0.7;         // 0.1 .. 1.0, lower = more aggressive limit
uniform float enable_dither = 0.0;
uniform float col_noise = 1.0;
uniform float backbuffer_bits = 8.0;
float softlim(float v, float s) { return clamp(abs(v / s) * (27.0 + pow(v / s, 2.0)) / (27.0 + 9.0 * pow(v / s, 2.0)), 0.0, 1.0) * s * sign(v); }
vec3 fx(vec3 c, vec2 uv) {
    float lumo = dot(c, vec3(0.2558, 0.6511, 0.0931));
    vec3 diff_luma = c - lumo;
    vec3 c_diff = diff_luma * (colourfulness + 1.0) - diff_luma;
    if (colourfulness > 0.0) {
        vec3 rlc_diff = clamp((c_diff * 1.2) + c, -0.0001, 1.0001) - c;
        float poslim = (1.0002 - lumo) / (abs(max(max(diff_luma.r, diff_luma.g), diff_luma.b)) * (colourfulness + 1.0) + 0.0001);
        float neglim = (lumo + 0.0002) / (abs(min(min(diff_luma.r, diff_luma.g), diff_luma.b)) * (colourfulness + 1.0) + 0.0001);
        vec3 diffmax = diff_luma * min(min(poslim, neglim), 32.0) - diff_luma;
        c_diff.r = softlim(c_diff.r, max(lim_luma * diffmax.r, abs(rlc_diff.r)));
        c_diff.g = softlim(c_diff.g, max(lim_luma * diffmax.g, abs(rlc_diff.g)));
        c_diff.b = softlim(c_diff.b, max(lim_luma * diffmax.b, abs(rlc_diff.b)));
    }
    vec3 o = c + c_diff;
    if (enable_dither > 0.5) o += (hash12(uv * 4096.0 + uTime) - 0.5) / (exp2(backbuffer_bits) - 1.0);
    return o;
}
