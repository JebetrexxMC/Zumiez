// Tonemap.fx - Zumiez GLSL ES port of Tonemap by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
#technique Tonemap
uniform float Gamma = 1.0;        // 0.0 .. 2.0
uniform float Exposure = 0.0;     // -1.0 .. 1.0
uniform float Saturation = 0.0;   // -1.0 .. 1.0
uniform float Bleach = 0.0;       // 0.0 .. 1.0
uniform float Defog = 0.0;        // 0.0 .. 1.0
uniform vec3 FogColor = vec3(0.0, 0.0, 1.0);
vec3 fx(vec3 c, vec2 uv) {
    vec3 color = clamp(c - Defog * FogColor * 2.55, 0.0, 1.0);
    color *= pow(2.0, Exposure);
    color = pow(max(color, 0.0), vec3(Gamma));
    float lum = dot(vec3(0.2126, 0.7152, 0.0722), color);
    float L = clamp(10.0 * (lum - 0.45), 0.0, 1.0);
    vec3 A2 = Bleach * color;
    vec3 result1 = 2.0 * color * lum;
    vec3 result2 = 1.0 - 2.0 * (1.0 - lum) * (1.0 - color);
    vec3 newColor = mix(result1, result2, L);
    vec3 mixRGB = A2 * newColor;
    color += (1.0 - A2) * mixRGB;
    vec3 middlegray = vec3(dot(color, vec3(1.0 / 3.0)));
    vec3 diffcolor = color - middlegray;
    return (color + diffcolor * Saturation) / (1.0 + (diffcolor * Saturation));
}
