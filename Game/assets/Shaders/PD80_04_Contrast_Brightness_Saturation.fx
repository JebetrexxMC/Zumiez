// PD80_04_Contrast_Brightness_Saturation.fx - Zumiez GLSL ES port (core controls) of prod80 CBS by Bas Veth (prod80), MIT.
#technique prod80_04_ContrastBrightnessSaturation
uniform float exposureN = 0.0;    // -4 .. 4 stops
uniform float contrast = 0.0;     // -1 .. 1.5
uniform float brightness = 0.0;   // -1 .. 1.5
uniform float saturation = 0.0;   // -1 .. 1
uniform float vibrance = 0.0;     // -1 .. 1
vec3 fx(vec3 c, vec2 uv) {
    vec3 o = c * exp2(exposureN);
    o = (o - 0.5) * (contrast + 1.0) + 0.5;
    o = o + brightness * 0.5 * (1.0 - o);
    float L = luma(o);
    o = mix(vec3(L), o, saturation + 1.0);
    float sat = max(max(o.r, o.g), o.b) - min(min(o.r, o.g), o.b);
    o = mix(vec3(luma(o)), o, 1.0 + vibrance * (1.0 - sat));
    return o;
}
