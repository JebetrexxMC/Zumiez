// Unsharp.fx - Zumiez GLSL ES port of the ReShade Unsharp mask (Amount, BlurScale).
#technique Unsharp
uniform float Amount = 1.0;
uniform float BlurScale = 1.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec2 p = uTexel * BlurScale;
    vec3 b = c * 0.25
           + (tex(uv + vec2(p.x, 0.0)) + tex(uv - vec2(p.x, 0.0)) + tex(uv + vec2(0.0, p.y)) + tex(uv - vec2(0.0, p.y))) * 0.125
           + (tex(uv + p) + tex(uv - p) + tex(uv + vec2(p.x, -p.y)) + tex(uv - vec2(p.x, -p.y))) * 0.0625;
    vec3 d = c - b;
    float dl = dot(d, vec3(0.2126, 0.7152, 0.0722));
    return c + clamp(dl * Amount, -0.08, 0.08);   // luma only, limited (no white halos on mobile screens)
}
