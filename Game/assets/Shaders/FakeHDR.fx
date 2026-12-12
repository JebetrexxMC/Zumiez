// FakeHDR.fx - Zumiez GLSL ES port of FakeHDR (technique HDR) by Christian Cann Schuldt Jensen (CeeJay.dk), ReShade, MIT.
// Not real HDR: brightens the darks and darkens the brights against two blur rings.
#technique HDR
uniform float HDRPower = 1.30;   // 0.0 .. 8.0
uniform float radius1 = 0.793;   // 0.0 .. 8.0
uniform float radius2 = 0.87;    // 0.0 .. 8.0
vec3 ring(vec2 uv, float r) {
    vec2 p = uTexel * r * 1.5;
    vec3 s = tex(uv + vec2(1.5, -1.5) * p) + tex(uv + vec2(-1.5, -1.5) * p) + tex(uv + vec2(1.5, 1.5) * p) + tex(uv + vec2(-1.5, 1.5) * p)
           + tex(uv + vec2(0.0, -2.5) * p) + tex(uv + vec2(0.0, 2.5) * p) + tex(uv + vec2(-2.5, 0.0) * p) + tex(uv + vec2(2.5, 0.0) * p);
    return s * 0.005;
}
vec3 fx(vec2 uv) {
    vec3 color = tex(uv);
    vec3 b1 = ring(uv, radius1), b2 = ring(uv, radius2);
    float dist = radius2 - radius1;
    vec3 hdr = (color + (b2 - b1)) * dist;
    vec3 blend = hdr + color;
    return pow(abs(blend), vec3(abs(HDRPower))) + hdr;
}
