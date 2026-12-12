// HighPassSharpen.fx - Zumiez GLSL ES port (simplified, mip based) of HighPassSharpen by Ioxa, ReShade.
#technique HighPassSharp
#pragma mips
uniform float HighPassSharpStrength = 0.5;
uniform float HighPassSharpRadius = 1.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 b = texLod(uv, clamp(HighPassSharpRadius, 0.0, 3.0));
    float hp = luma(c) - luma(b);
    return c + clamp(hp * HighPassSharpStrength * 1.5, -0.08, 0.08);
}
