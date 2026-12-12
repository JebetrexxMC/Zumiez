// ColorInversion.fx - Zumiez GLSL ES port of ColorInversion (ReShade), per channel inversion amounts.
#technique ColorInversion
uniform float nInversionRed = 1.0;
uniform float nInversionGreen = 1.0;
uniform float nInversionBlue = 1.0;
vec3 fx(vec3 c, vec2 uv) { return mix(c, 1.0 - c, vec3(nInversionRed, nInversionGreen, nInversionBlue)); }
