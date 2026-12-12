// Reinhard.fx - Zumiez GLSL ES port of the ReShade Reinhard tone mapper (Reinhard et al. 2002, extended white point).
#technique Reinhard
uniform float ReinhardWhitepoint = 1.25;
uniform float ReinhardScale = 0.5;
vec3 fx(vec3 c, vec2 uv) {
    vec3 x = c * (1.0 + ReinhardScale);
    vec3 m = x * (1.0 + x / (ReinhardWhitepoint * ReinhardWhitepoint)) / (1.0 + x);
    return m;
}
