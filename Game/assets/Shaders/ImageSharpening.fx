// ImageSharpening.fx - Zumiez GLSL ES port (simplified) of the ImageSharpening shader (NVIDIA style sharpen + denoise).
#technique ImageSharpening
uniform float g_sldSharpen = 0.5;   // 0.0 .. 1.0
uniform float g_sldDenoise = 0.17;  // 0.0 .. 1.0, ignores tiny differences (noise)
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 b = (texOff(uv, vec2(1.0, 0.0)) + texOff(uv, vec2(-1.0, 0.0)) + texOff(uv, vec2(0.0, 1.0)) + texOff(uv, vec2(0.0, -1.0))) * 0.25;
    float d = luma(c) - luma(b);
    float th = g_sldDenoise * 0.02;
    d = sign(d) * max(abs(d) - th, 0.0);
    return c + clamp(d * g_sldSharpen * 2.5, -0.1, 0.1);
}
