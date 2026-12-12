// Levels.fx - Zumiez GLSL ES port of Levels by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// Sets a new black and white point (0..255): more contrast and deeper blacks.
#technique Levels
uniform float BlackPoint = 16.0;
uniform float WhitePoint = 235.0;
uniform float HighlightClipping = 0.0;
vec3 fx(vec3 c, vec2 uv) {
    float bp = BlackPoint / 255.0;
    float wp = WhitePoint == BlackPoint ? (255.0 / 0.00025) : (255.0 / (WhitePoint - BlackPoint));
    vec3 o = c * wp - (bp * wp);
    if (HighlightClipping > 0.5) {
        vec3 clipped = vec3(any(greaterThan(o, vec3(1.0))) ? 1.0 : 0.0, all(greaterThan(o, vec3(1.0))) ? 1.0 : 0.0, any(lessThan(o, vec3(0.0))) ? 1.0 : 0.0);
        o = mix(o, vec3(1.0, 0.0, 0.0), clipped.r * 0.5);
    }
    return o;
}
