// Curves.fx - Zumiez GLSL ES port of Curves by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// S-curve contrast. Mode 0 luma, 1 chroma, 2 both. Formula 0 sine, 1 abs split, 2 smoothstep, 3 exp, 4 simplified catmull-rom.
#technique Curves
uniform float Mode = 0.0;
uniform float Formula = 4.0;
uniform float Contrast = 0.65;   // -1.0 .. 1.0
float curve(float x) {
    if (Formula < 0.5) return sin(3.1415927 * 0.5 * x) * sin(3.1415927 * 0.5 * x);
    if (Formula < 1.5) { x = x - 0.5; return (x / (0.5 + abs(x))) + 0.5; }
    if (Formula < 2.5) return x * x * (3.0 - 2.0 * x);
    if (Formula < 3.5) return 1.1048 / (1.0 + exp(-3.0 * (x * 2.0 - 1.0))) - 0.0524;
    return x * x * x * (x * (x * 6.0 - 15.0) + 10.0);
}
vec3 fx(vec3 c, vec2 uv) {
    float L = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 chroma = c - L;
    float x = clamp(L, 0.0, 1.0);
    if (Mode < 0.5 || Mode > 1.5) L = mix(L, curve(x), Contrast);
    if (Mode > 0.5) { vec3 y = clamp(chroma * 0.5 + 0.5, 0.0, 1.0); vec3 cc = vec3(curve(y.r), curve(y.g), curve(y.b)) * 2.0 - 1.0; chroma = mix(chroma, cc, Contrast); }
    return L + chroma;
}
