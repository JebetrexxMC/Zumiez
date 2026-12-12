// MagicBloom.fx - Zumiez GLSL ES port (simplified) of MagicBloom by luluco250, ReShade, MIT.
#technique MagicBloom
#pragma mips
uniform float fBloom_Intensity = 1.0;
uniform float fBloom_Threshold = 2.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 b = texLod(uv, 2.0) * 0.15 + texLod(uv, 3.0) * 0.25 + texLod(uv, 4.0) * 0.3 + texLod(uv, 5.0) * 0.3;
    b = pow(max(b, 0.0), vec3(max(fBloom_Threshold, 0.1)));
    vec3 add = b * fBloom_Intensity * 0.35;
    return 1.0 - (1.0 - c) * (1.0 - add);
}
