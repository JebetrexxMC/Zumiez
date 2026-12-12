// Sepia.fx - Zumiez GLSL ES port of the ReShade "Tint" technique (Sepia.fx), MIT.
#technique Tint
uniform vec3 Tint = vec3(0.55, 0.43, 0.42);
uniform float Strength = 0.58;
vec3 fx(vec3 c, vec2 uv) { return mix(c, c * Tint * 2.55, Strength); }
