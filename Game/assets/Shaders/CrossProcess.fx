// CrossProcess.fx - Zumiez GLSL ES port of CrossProcess (ReShade legacy, by mbah.primbon / Ganossa), cross-processed film look.
#technique Cross
uniform float CrossContrast = 1.0;
uniform float CrossSaturation = 1.0;
uniform float CrossBrightness = 0.0;
uniform float CrossAmount = 0.5;
vec3 fx(vec3 c, vec2 uv) {
    vec3 image1 = c;
    float gray = dot(vec3(0.5), image1);
    vec3 image2 = mix(vec3(gray), image1, CrossSaturation);
    image2 = mix(vec3(0.35), image2, CrossContrast);
    image2.r = image2.g > 0.5 ? (1.0 - 2.0 * (1.0 - image2.r) * (1.0 - image2.g)) : (2.0 * image2.r * image2.g);
    image2.g = clamp(image2.g * 1.05 + 0.02, 0.0, 1.0);
    image2.b = image2.b * 0.85 + 0.12;
    image2 += CrossBrightness;
    return mix(image1, image2, CrossAmount);
}
