// Vibrance.fx - Zumiez GLSL ES port of ReShade / SweetFX Vibrance by Christian Cann Schuldt Jensen (CeeJay.dk), MIT.
// Intelligently saturates the pixels depending on their existing saturation: dull colours get more, bright ones less.
#technique Vibrance
uniform float Vibrance = 0.15;                         // -1.0 .. 1.0
uniform vec3 VibranceRGBBalance = vec3(1.0, 1.0, 1.0); // 0.0 .. 10.0, per channel
vec3 fx(vec3 c, vec2 uv) {
    vec3 coefVibrance = VibranceRGBBalance * Vibrance;
    float lum = dot(vec3(0.212656, 0.715158, 0.072186), c);
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    float sat = mx - mn;
    return mix(vec3(lum), c, 1.0 + (coefVibrance * (1.0 - (sign(coefVibrance) * sat))));
}
