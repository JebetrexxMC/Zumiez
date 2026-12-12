// PD80_04_Color_Temperature.fx - Zumiez GLSL ES port of prod80 Color Temperature by Bas Veth (prod80), MIT.
#technique prod80_04_ColorTemperature
uniform float Kelvin = 6500.0;        // 1000 .. 40000
uniform float LumPreservation = 1.0;
uniform float kMix = 1.0;
vec3 kelvin2rgb(float k) {
    float t = k / 100.0; vec3 r;
    r.r = t <= 66.0 ? 1.0 : clamp(1.29293618606 * pow(t - 60.0, -0.1332047592), 0.0, 1.0);
    r.g = t <= 66.0 ? clamp(0.39008157876 * log(t) - 0.63184144378, 0.0, 1.0) : clamp(1.12989086089 * pow(t - 60.0, -0.0755148492), 0.0, 1.0);
    r.b = t >= 66.0 ? 1.0 : t <= 19.0 ? 0.0 : clamp(0.54320678911 * log(t - 10.0) - 1.19625408914, 0.0, 1.0);
    return r;
}
vec3 fx(vec3 c, vec2 uv) {
    vec3 k = kelvin2rgb(Kelvin);
    vec3 o = mix(c, c * k, kMix);
    float l0 = luma(c), l1 = luma(o);
    return mix(o, o * (l0 / max(l1, 1e-4)), LumPreservation);
}
