// Clarity.fx - Zumiez GLSL ES port (single pass with blurred mips) of Clarity by Ioxa, ReShade.
// Local contrast from a blurred copy: blend modes 0 soft light, 1 overlay, 2 hard light, 3 multiply, 4 vivid light, 5 linear light, 6 addition.
#technique Clarity
#pragma mips
uniform float ClarityRadius = 3.0;
uniform float ClarityOffset = 2.0;
uniform float ClarityBlendMode = 2.0;
uniform float ClarityBlendIfDark = 50.0;
uniform float ClarityBlendIfLight = 205.0;
uniform float ClarityViewBlendIfMask = 0.0;
uniform float ClarityStrength = 0.4;
uniform float ClarityDarkIntensity = 0.4;
uniform float ClarityLightIntensity = 0.0;
uniform float ClarityViewMask = 0.0;
float blendL(float b, float s, float mode) {
    if (mode < 0.5) return s < 0.5 ? 2.0 * b * s + b * b * (1.0 - 2.0 * s) : sqrt(b) * (2.0 * s - 1.0) + 2.0 * b * (1.0 - s);
    if (mode < 1.5) return b < 0.5 ? 2.0 * b * s : 1.0 - 2.0 * (1.0 - b) * (1.0 - s);
    if (mode < 2.5) return s < 0.5 ? 2.0 * b * s : 1.0 - 2.0 * (1.0 - b) * (1.0 - s);
    if (mode < 3.5) return b * s * 2.0;
    if (mode < 4.5) return s < 0.5 ? 1.0 - (1.0 - b) / max(2.0 * s, 1e-3) : b / max(2.0 * (1.0 - s), 1e-3);
    if (mode < 5.5) return b + 2.0 * s - 1.0;
    return b + s - 0.5;
}
vec3 fx(vec2 uv) {
    vec3 orig = tex(uv);
    float lod = clamp(log2(max(ClarityOffset * (ClarityRadius + 1.0), 1.0)), 0.0, 5.0);
    vec2 o = uTexel * exp2(lod) * 0.75;
    vec3 blurred = (texLod(uv, lod) * 2.0 + texLod(uv + vec2(o.x, o.y), lod) + texLod(uv - vec2(o.x, o.y), lod)
                  + texLod(uv + vec2(o.x, -o.y), lod) + texLod(uv - vec2(o.x, -o.y), lod)) / 6.0;
    float ol = luma(orig), bl = luma(blurred);
    float sharp = clamp(ol - bl + 0.5, 0.0, 1.0);                 // high pass, 0.5 = flat
    float nl = clamp(blendL(ol, sharp, ClarityBlendMode), 0.0, 1.0);
    float d = nl - ol;
    d *= d < 0.0 ? ClarityDarkIntensity / 0.4 : ClarityLightIntensity / 0.4;   // darkening / lightening amounts (0.4 = default)
    float dark = ClarityBlendIfDark / 255.0, light = ClarityBlendIfLight / 255.0;
    float mask = smoothstep(dark - 0.1, dark + 0.05, ol) * (1.0 - smoothstep(light - 0.05, light + 0.1, ol));
    if (ClarityViewMask > 0.5) return vec3(sharp);
    if (ClarityViewBlendIfMask > 0.5) return vec3(mask);
    float L2 = ol + d * ClarityStrength * 1.3 * mask;
    return orig * (L2 / max(ol, 1e-3));
}
