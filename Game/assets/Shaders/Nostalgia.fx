// Nostalgia.fx - Zumiez GLSL ES port (simplified) of Nostalgia by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// An old 16 colour palette look with a soft scanline.
#technique Nostalgia
uniform float Nostalgia_strength = 1.0;
vec3 fx(vec3 c, vec2 uv) {
    vec3 q = floor(c * 3.0 + 0.5) / 3.0;
    q *= 0.92 + 0.08 * step(0.5, fract(uv.y / uTexel.y * 0.5));
    return mix(c, q, Nostalgia_strength);
}
