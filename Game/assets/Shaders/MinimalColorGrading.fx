// MinimalColorGrading.fx - Zumiez GLSL ES port of the idea of MinimalColorGrading (ReShade): split toning shadows / highlights.
#technique MinimalColorGrading
uniform vec3 ShadowTint = vec3(0.45, 0.55, 0.65);
uniform vec3 HighlightTint = vec3(0.65, 0.55, 0.45);
uniform float GradeStrength = 0.15;
vec3 fx(vec3 c, vec2 uv) {
    float L = luma(c);
    vec3 t = mix(ShadowTint, HighlightTint, smoothstep(0.15, 0.85, L)) * 2.0;
    return mix(c, c * t, GradeStrength);
}
