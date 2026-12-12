// DPX.fx - Zumiez GLSL ES port of DPX / Cineon from SweetFX / ReShade by Loadus, MIT.
// Emulates the look of a scanned film negative (DPX / Cineon log curve), mixed in by Strength.
#technique DPX
uniform vec3 RGB_Curve = vec3(8.0, 8.0, 8.0);
uniform vec3 RGB_C = vec3(0.36, 0.36, 0.34);
uniform float Contrast = 0.1;
uniform float Saturation = 3.0;
uniform float Colorfulness = 2.5;
uniform float Strength = 0.2;
const mat3 kRGB = mat3(2.6714711726599600, -1.2672360578624100, -0.4109956021722270,
                       -1.0251070293466400, 1.9840911624108900, 0.0439502493584124,
                       0.0610009456429445, -0.2236707508128630, 1.1590210416706100);
const mat3 kXYZ = mat3(0.5003033835433160, 0.3380975732227390, 0.1645897795458570,
                       0.2579688942747580, 0.6761952591447060, 0.0658358459823868,
                       0.0234517888692628, 0.1126992737203000, 0.8668396731242010);
vec3 fx(vec3 c, vec2 uv) {
    vec3 B = c * (1.0 - Contrast) + (0.5 * Contrast);
    vec3 Bt = 1.0 / (1.0 + exp(RGB_Curve / 2.0));
    B = ((1.0 / (1.0 + exp(-RGB_Curve * (B - RGB_C)))) / (-2.0 * Bt + 1.0)) + (-Bt / (-2.0 * Bt + 1.0));
    float value = max(max(B.r, B.g), max(B.b, 1e-4));
    vec3 color = B / value;
    color = pow(abs(color), vec3(1.0 / Colorfulness));
    vec3 c0 = color * value;
    c0 = c0 * kXYZ;                       // HLSL mul(XYZ, c0) with row-major rows
    float lw = dot(c0, vec3(0.30, 0.59, 0.11));
    c0 = (1.0 - Saturation) * lw + Saturation * c0;
    c0 = c0 * kRGB;
    return mix(c, c0, Strength);
}
