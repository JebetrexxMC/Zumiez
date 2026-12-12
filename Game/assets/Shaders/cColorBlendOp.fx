// cColorBlendOp.fx - Zumiez GLSL ES port of CShade ColorBlendOp by Paul Dang (papadanku), MIT.
// Blends a constant colour over the image (multiply, alpha = amount). White = no change.
#technique CShade_ColorBlendOp
uniform vec4 _Color = vec4(1.0, 1.0, 1.0, 1.0);
vec3 fx(vec3 c, vec2 uv) { return mix(c, c * _Color.rgb, _Color.a); }
