// NightVision.fx - Zumiez GLSL ES port (simplified) of NightVision (ReShade): green amplified image with noise and a round mask.
#technique Nightvision
uniform float NVGain = 2.5;
vec3 fx(vec3 c, vec2 uv) {
    float L = luma(c) * NVGain + (hash12(uv * 900.0 + uTime * 37.0) - 0.5) * 0.12;
    vec2 p = (uv - 0.5) * vec2(1.0 / (BUFFER_RCP_WIDTH / BUFFER_RCP_HEIGHT), 1.0);
    float m = 1.0 - smoothstep(0.38, 0.5, length(p * vec2(BUFFER_RCP_WIDTH / BUFFER_RCP_HEIGHT, 1.0)));
    return vec3(0.1, 0.95, 0.2) * L * m;
}
