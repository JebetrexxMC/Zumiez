// SimpleGrain.fx - Zumiez GLSL ES port of SimpleGrain (ReShade): plain animated luma grain.
#technique SimpleGrain
uniform float Intensity = 0.12;
vec3 fx(vec3 c, vec2 uv) { return c + (hash12(uv * 1543.0 + fract(uTime) * 91.0) - 0.5) * Intensity * 0.25; }
