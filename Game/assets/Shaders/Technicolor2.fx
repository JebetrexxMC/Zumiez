// Technicolor2.fx - Zumiez GLSL ES port of Technicolor2 by Prod80 (Bas Veth), ReShade, MIT.
#technique Technicolor2
uniform vec3 ColorStrength = vec3(0.2, 0.2, 0.2);
uniform float Brightness = 1.0;
uniform float Saturation = 1.0;
uniform float Strength = 1.0;
vec3 fx(vec3 c, vec2 uv) {
    vec3 color = clamp(c, 0.0, 1.0);
    vec3 temp = 1.0 - color;
    vec3 target = temp.grg;
    vec3 target2 = temp.bbr;
    vec3 temp2 = color * target;
    temp2 *= target2;
    temp = temp2 * ColorStrength;
    temp2 *= Brightness;
    target = temp.yxy;
    target2 = temp.zzx;
    temp = color - target;
    temp += temp2;
    temp2 = temp - target2;
    color = mix(color, temp2, Strength);
    return mix(vec3(dot(color, vec3(0.333))), color, Saturation);
}
