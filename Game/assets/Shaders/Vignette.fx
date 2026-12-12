// Vignette.fx - Zumiez GLSL ES port of Vignette by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
#technique Vignette
uniform float Type = 0.0;               // 0 original, 1 new, 2 TV style, 3 untitled 1, 4 untitled 2
uniform float Ratio = 1.0;              // 0.15 .. 6.0
uniform float Radius = 2.0;             // -1.0 .. 3.0
uniform float Amount = -1.0;            // -2.0 .. 1.0 (negative darkens)
uniform float Slope = 2.0;
uniform vec2 Center = vec2(0.5, 0.5);
vec3 fx(vec3 c, vec2 uv) {
    vec2 ctr = (Center.x == 0.0 && Center.y == 0.0) ? vec2(0.5) : Center;
    vec2 tc = uv - ctr;
    tc *= vec2(BUFFER_RCP_HEIGHT / BUFFER_RCP_WIDTH / max(Ratio, 0.15) * 0.15 * 6.66, 1.0);
    if (Type > 1.5 && Type < 2.5) { tc = uv * (1.0 - uv.yx); return c * pow(tc.x * tc.y * 16.0, -Amount * 0.25); }
    float v = dot(tc, tc);
    float vig = 1.0 + pow(v, Slope * 0.5) * Amount * (Radius < 0.0 ? 1.0 : 1.0 / max(Radius, 0.01));
    return c * clamp(vig, 0.0, 1.0);
}
