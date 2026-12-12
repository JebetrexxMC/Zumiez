// Cartoon.fx - Zumiez GLSL ES port of Cartoon by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT. Dark ink edges.
#technique Cartoon
uniform float Power = 1.5;      // 0.1 .. 10
uniform float EdgeSlope = 1.5;  // 0.1 .. 6
vec3 fx(vec2 uv) {
    vec3 c = tex(uv);
    vec3 cw = vec3(0.2126, 0.7152, 0.0722) * Power;
    float diff1 = dot(cw, texOff(uv, vec2(1.0, 0.0)) - texOff(uv, vec2(-1.0, 0.0)));
    float diff2 = dot(cw, texOff(uv, vec2(0.0, 1.0)) - texOff(uv, vec2(0.0, -1.0)));
    float edge = dot(vec2(diff1, diff2), vec2(diff1, diff2));
    return clamp(pow(edge, EdgeSlope) * -1.0 + c, 0.0, 1.0);
}
