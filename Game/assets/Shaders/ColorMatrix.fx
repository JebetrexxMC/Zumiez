// ColorMatrix.fx - Zumiez GLSL ES port of ColorMatrix by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
#technique ColorMatrix
uniform vec3 ColorMatrix_Red = vec3(0.817, 0.183, 0.000);
uniform vec3 ColorMatrix_Green = vec3(0.333, 0.667, 0.000);
uniform vec3 ColorMatrix_Blue = vec3(0.000, 0.125, 0.875);
uniform float Strength = 1.0;
vec3 fx(vec3 c, vec2 uv) {
    vec3 m = vec3(dot(ColorMatrix_Red, c), dot(ColorMatrix_Green, c), dot(ColorMatrix_Blue, c));
    return mix(c, m, Strength);
}
