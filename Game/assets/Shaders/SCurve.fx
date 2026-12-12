// SCurve.fx - Zumiez GLSL ES port of the ReShade SCurve contrast curve.
#technique SCurve
uniform float fCurve = 1.0;   // 0.5 .. 3.0
vec3 fx(vec3 c, vec2 uv) {
    vec3 x = clamp(c, 0.0, 1.0);
    vec3 s = mix(x, x * x * (3.0 - 2.0 * x), clamp(fCurve - 0.5, 0.0, 1.0));
    return fCurve > 1.5 ? mix(s, s * s * (3.0 - 2.0 * s), clamp(fCurve - 1.5, 0.0, 1.0)) : s;
}
