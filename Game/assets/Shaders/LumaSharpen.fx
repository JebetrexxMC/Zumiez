// LumaSharpen.fx - Zumiez GLSL ES port of LumaSharpen by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// Sharpens only the luma (no colour fringes), clamped so it never halos.
#technique LumaSharpen
uniform float sharp_strength = 0.65;   // 0.1 .. 3.0
uniform float sharp_clamp = 0.035;     // 0.0 .. 1.0
uniform float pattern = 1.0;           // 0 fast, 1 normal, 2 wider, 3 pyramid
uniform float offset_bias = 1.0;
uniform float show_sharpen = 0.0;
vec3 fx(vec2 uv) {
    vec3 ori = tex(uv);
    vec2 p = uTexel * offset_bias;
    vec3 blur;
    if (pattern < 0.5) {
        blur = (tex(uv + p * vec2(1.0 / 3.0, -1.0 / 3.0)) + tex(uv + p * vec2(-1.0 / 3.0, 1.0 / 3.0))) * 0.5;
    } else if (pattern < 1.5) {
        blur = (tex(uv + p * vec2(0.5, -0.5)) + tex(uv - p * vec2(0.5, -0.5)) + tex(uv + p * 0.5) + tex(uv - p * 0.5)) * 0.25;
    } else if (pattern < 2.5) {
        blur = tex(uv + p * vec2(0.4, -1.2)) + tex(uv - p * vec2(1.2, 0.4)) + tex(uv + p * vec2(1.2, 0.4)) + tex(uv - p * vec2(0.4, -1.2));
        blur *= 0.25;
    } else {
        blur = tex(uv + p * vec2(0.5, -1.0)) + tex(uv + p * vec2(-1.0, -0.5)) + tex(uv + p * vec2(1.0, 0.5)) + tex(uv + p * vec2(-0.5, 1.0));
        blur *= 0.25;
    }
    vec3 sharp = ori - blur;
    vec3 sl = vec3(0.2126, 0.7152, 0.0722) * sharp_strength;
    float sharp_luma = clamp(dot(vec4(sharp, 1.0), vec4(sl * (0.5 / sharp_clamp), 0.5)), 0.0, 1.0);
    sharp_luma = (sharp_clamp * 2.0) * sharp_luma - sharp_clamp;
    if (show_sharpen > 0.5) return clamp(0.5 + sharp_luma * 4.0, 0.0, 1.0) * vec3(1.0);
    return ori + sharp_luma;
}
