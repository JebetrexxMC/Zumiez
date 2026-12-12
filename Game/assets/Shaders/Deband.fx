// Deband.fx - Zumiez GLSL ES port (simplified) of Deband by haasn / JPulowski, ReShade reshade-shaders (mpsamp-open), MIT.
// Removes colour banding in smooth areas (the sky, fog) by averaging nearby pixels that are almost equal, plus a tiny dither.
#technique Deband
uniform float Threshold = 0.004;
uniform float Range = 16.0;
uniform float Iterations = 1.0;
uniform float Grain = 0.006;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 acc = c; float n = 1.0;
    float a = hash12(uv * 1000.0) * 6.2831853;
    for (int i = 0; i < 4; ++i) {
        float r = Range * (0.4 + 0.15 * float(i));
        vec2 d = vec2(cos(a), sin(a)) * r * uTexel;
        vec3 s1 = tex(uv + d), s2 = tex(uv - d);
        vec3 avg = (s1 + s2) * 0.5;
        if (all(lessThan(abs(avg - c), vec3(Threshold * 3.0)))) { acc += avg; n += 1.0; }
        a += 1.5707963;
    }
    return acc / n + (hash12(uv * 1931.0 + uTime) - 0.5) * Grain;
}
