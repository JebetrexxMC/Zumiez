// Posterize.fx - Zumiez GLSL ES port of the posterize part of prod80 Posterize Pixelate, MIT.
#technique prod80_06_Posterize_Pixelate
uniform float number_of_levels = 255.0;
uniform float effect_strength = 1.0;
vec3 fx(vec3 c, vec2 uv) { float n = max(number_of_levels - 1.0, 1.0); return mix(c, floor(c * n + 0.5) / n, effect_strength); }
