// dh_ambient_remove.fx - Zumiez GLSL ES port (simplified) of DH Ambient Remove by AlucardDH, MIT.
// Takes the flat ambient tint out of the shadows (source ambient colour) and optionally puts a new one in.
#technique DH_Ambient_Remove
uniform vec3 cSourceAmbientLightColor = vec3(0.12, 0.17, 0.16);
uniform vec3 cTargetAmbientLightColor = vec3(0.05, 0.05, 0.05);
uniform float fSourceAmbientIntensity = 0.5;
uniform float bRemoveAmbientPreserveBrightness = 0.0;
uniform float bAddAmbient = 0.0;
vec3 fx(vec3 c, vec2 uv) {
    float lb = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float shadow = 1.0 - smoothstep(0.05, 0.6, lb);       // the ambient tint shows in the shadows
    vec3 amb = cSourceAmbientLightColor * fSourceAmbientIntensity * shadow;
    vec3 tint = amb - vec3(dot(amb, vec3(0.333)));         // remove the hue of the ambient, keep its brightness
    vec3 o = max(c - tint * 0.6, 0.0);
    if (bAddAmbient > 0.5) o += cTargetAmbientLightColor * shadow * 0.3;
    if (bRemoveAmbientPreserveBrightness > 0.5) o *= lb / max(dot(o, vec3(0.2126, 0.7152, 0.0722)), 1e-4);
    return o;
}
