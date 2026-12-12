// PD80_04_BlacknWhite.fx - Zumiez GLSL ES port (simplified) of prod80 Black & White by Bas Veth (prod80), MIT.
#technique prod80_04_Black_and_White
uniform vec3 bwWeights = vec3(0.4, 0.4, 0.2);   // red / green / blue filter
uniform float bwStrength = 1.0;
vec3 fx(vec3 c, vec2 uv) { float g = dot(c, bwWeights / max(dot(bwWeights, vec3(1.0)), 1e-4)); return mix(c, vec3(g), bwStrength); }
