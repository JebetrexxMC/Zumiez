// SunsetFilter.fx - Zumiez GLSL ES port of SunsetFilter by Jacob Maximilian Fober, CC BY-SA 3.0. A coloured screen gradient.
#technique SunsetFilter
uniform vec3 ColorA = vec3(1.0, 0.0, 0.0);
uniform vec3 ColorB = vec3(0.0, 0.0, 0.0);
uniform float Flip = 0.0;
uniform float Axis = -7.0;    // degrees
uniform float Scale = 1.0;
uniform float Offset = 0.0;
vec3 fx(vec3 c, vec2 uv) {
    float a = radians(Axis);
    vec2 p = uv - 0.5;
    float g = clamp((p.x * sin(a) + p.y * cos(a)) * Scale + 0.5 + Offset, 0.0, 1.0);
    if (Flip > 0.5) g = 1.0 - g;
    vec3 grad = mix(ColorA, ColorB, g);
    return 1.0 - (1.0 - c) * (1.0 - grad * 0.25);
}
