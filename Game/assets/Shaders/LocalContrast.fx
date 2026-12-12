// LocalContrast.fx - Zumiez GLSL ES port (approximation) of LocalContrast (CLAHE style local contrast), ReShade.
// Increases contrast against the blurred surroundings, limited by ContrastLimit.
#technique LocalContrast
#pragma mips
uniform float ContrastLimit = 40.0;   // 1 .. 100
uniform float CorrectGamma = 1.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 lin = CorrectGamma > 0.5 ? c * c : c;
    vec3 bl = texLod(uv, 4.0) * 0.5 + texLod(uv, 3.0) * 0.5;
    vec3 blin = CorrectGamma > 0.5 ? bl * bl : bl;
    float k = ContrastLimit / 100.0;
    float d = luma(lin) - luma(blin);
    vec3 o = lin + clamp(d * k * 0.9, -0.06, 0.06);
    return CorrectGamma > 0.5 ? sqrt(max(o, 0.0)) : o;
}
