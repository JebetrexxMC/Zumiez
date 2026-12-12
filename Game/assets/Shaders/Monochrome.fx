// Monochrome.fx - Zumiez GLSL ES port of Monochrome by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
#technique Monochrome
uniform vec3 Monochrome_conversion_values = vec3(0.21, 0.72, 0.07);
uniform float Monochrome_color_saturation = 0.0;
vec3 fx(vec3 c, vec2 uv) {
    float g = dot(Monochrome_conversion_values, c);
    return mix(vec3(g), c, Monochrome_color_saturation);
}
