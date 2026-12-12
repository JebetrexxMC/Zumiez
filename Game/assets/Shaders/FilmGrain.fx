// FilmGrain.fx - Zumiez GLSL ES port of FilmGrain by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// Gaussian film grain that is strongest in the mid tones.
#technique FilmGrain
uniform float Intensity = 0.50;
uniform float Variance = 0.40;
uniform float Mean = 0.5;
uniform float SignalToNoiseRatio = 6.0;
vec3 fx(vec3 c, vec2 uv) {
    float inv_luma = dot(c, vec3(-1.0 / 3.0)) + 1.0;
    float stn = SignalToNoiseRatio > 0.0 ? pow(abs(inv_luma), SignalToNoiseRatio) : 1.0;
    float variance = (Variance * Variance) * stn;
    float t = fract(uTime * 0.7);
    float u1 = max(hash12(uv * 1931.0 + t * 113.0), 1e-4), u2 = hash12(uv * 1777.0 - t * 97.0);
    float g = sqrt(-2.0 * log(u1)) * cos(6.2831853 * u2) * sqrt(variance) + (Mean - 0.5);
    return c + vec3(g * Intensity * 0.1);
}
