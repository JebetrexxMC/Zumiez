// Emboss.fx - Zumiez GLSL ES port of Emboss (ReShade): a relief / bump look from the image itself.
#technique Emboss_Tech
uniform float iEmbossPower = 1.5;
uniform float iEmbossOffset = 1.0;
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    float d = luma(texOff(uv, vec2(-iEmbossOffset))) - luma(texOff(uv, vec2(iEmbossOffset)));
    return c + d * iEmbossPower * 0.5;
}
