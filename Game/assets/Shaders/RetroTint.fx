// RetroTint.fx - Zumiez GLSL ES port of RetroTint (ReShade) by Lord of Lunacy, colour tint by luminance.
#technique RetroTint
uniform vec3 fUIColor = vec3(0.1, 0.0, 0.3);
uniform float fUIStrength = 1.0;
vec3 fx(vec3 c, vec2 uv) { float L = luma(c); vec3 t = mix(fUIColor, vec3(1.0), L); return mix(c, L * t * 1.4 + c * 0.2, fUIStrength * 0.5); }
