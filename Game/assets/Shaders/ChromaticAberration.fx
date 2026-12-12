// ChromaticAberration.fx - Zumiez GLSL ES port of CA (ChromaticAberration.fx) by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
#technique CA
uniform vec2 Shift = vec2(2.5, -0.5);   // pixels
uniform float Strength = 0.5;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 o = c;
    o.r = texture(uSrc, uv + Shift * uTexel).r;
    o.b = texture(uSrc, uv - Shift * uTexel).b;
    return mix(c, o, Strength);
}
