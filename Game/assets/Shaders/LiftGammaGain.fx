// LiftGammaGain.fx - Zumiez GLSL ES port of LiftGammaGain by 3an and CeeJay.dk, ReShade, MIT.
#technique LiftGammaGain
uniform vec3 RGB_Lift = vec3(1.0, 1.0, 1.0);    // shadows
uniform vec3 RGB_Gamma = vec3(1.0, 1.0, 1.0);   // midtones
uniform vec3 RGB_Gain = vec3(1.0, 1.0, 1.0);    // highlights
vec3 fx(vec3 c, vec2 uv) {
    vec3 color = c * (1.5 - 0.5 * RGB_Lift) + 0.5 * RGB_Lift - 0.5;
    color = clamp(color, 0.0, 1.0);
    color *= RGB_Gain;
    return pow(max(color, 0.0), 1.0 / RGB_Gamma);
}
