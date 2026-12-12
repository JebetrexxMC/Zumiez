// Technicolor.fx - Zumiez GLSL ES port of Technicolor (three strip) by DKT70 / CeeJay.dk, ReShade, MIT.
#technique Technicolor
uniform float Power = 4.0;
uniform vec3 RGBNegativeAmount = vec3(0.88, 0.88, 0.88);
uniform float Strength = 0.4;
vec3 fx(vec3 c, vec2 uv) {
    const vec3 cyanfilter = vec3(0.0, 1.30, 1.0), magentafilter = vec3(1.0, 0.0, 1.05), yellowfilter = vec3(1.6, 1.6, 0.05);
    const vec2 redorangefilter = vec2(1.05, 0.620), greenfilter = vec2(0.30, 1.0), magentafilter2 = magentafilter.rb;
    vec3 tcol = clamp(c, 0.0, 1.0);
    vec2 negative_mul_r = tcol.rg * (1.0 / (RGBNegativeAmount.r * Power));
    vec2 negative_mul_g = tcol.rg * (1.0 / (RGBNegativeAmount.g * Power));
    vec2 negative_mul_b = tcol.rb * (1.0 / (RGBNegativeAmount.b * Power));
    vec3 output_r = vec3(dot(redorangefilter, negative_mul_r)) + cyanfilter;
    vec3 output_g = vec3(dot(greenfilter, negative_mul_g)) + magentafilter;
    vec3 output_b = vec3(dot(magentafilter2, negative_mul_b)) + yellowfilter;
    return mix(tcol, output_r * output_g * output_b, Strength);
}
