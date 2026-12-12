// AmbientLight.fx - Zumiez GLSL ES port (simplified, single pass with mips) of AmbientLight by Marty McFly, ReShade.
// A soft, wide glow from the bright parts of the image, with a little adaptation to the scene brightness.
#technique AmbientLight
#pragma mips
uniform float alInt = 10.15;          // 0 .. 20
uniform float alThreshold = 15.0;     // 0 .. 100
uniform float alAdapt = 0.7;
uniform float AL_Adaptation = 1.0;
uniform float alAdaptBaseMult = 1.0;
uniform float alAdaptBaseBlackLvL = 2.0;
uniform float AL_Dither = 1.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 glow = texLod(uv, 5.0) * 0.6 + texLod(uv, 4.0) * 0.4;
    float th = alThreshold / 100.0;
    vec3 bright = max(glow - th * 0.5, 0.0) / max(1.0 - th * 0.5, 0.05);
    float scene = luma(texLod(vec2(0.5), 5.0) * 0.5 + texLod(vec2(0.25, 0.5), 5.0) * 0.25 + texLod(vec2(0.75, 0.5), 5.0) * 0.25);
    float adapt = AL_Adaptation > 0.5 ? mix(1.0, clamp(0.35 / max(scene, 0.05), 0.4, 1.6), clamp(alAdapt * 0.5, 0.0, 1.0)) : 1.0;
    vec3 add = bright * alInt * 0.012 * adapt;
    vec3 o = 1.0 - (1.0 - c) * (1.0 - add);          // screen blend
    if (AL_Dither > 0.5) o += (hash12(uv * 2048.0) - 0.5) / 255.0;
    return o;
}
