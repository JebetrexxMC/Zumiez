// Border.fx - Zumiez GLSL ES port of Border by Oomek and CeeJay.dk, ReShade, MIT (cinematic bars).
#technique Border
uniform vec2 border_width = vec2(0.0, 1.0);    // pixels (x, y); 0, 0 uses border_ratio
uniform float border_ratio = 2.35;
uniform vec3 border_color = vec3(0.0, 0.0, 0.0);
vec3 fx(vec3 c, vec2 uv) {
    vec2 screen = BUFFER_SCREEN_SIZE;
    vec2 bw = border_width;
    if (bw.x <= 0.0 && bw.y <= 0.0) {
        float ar = screen.x / screen.y;
        bw = ar < border_ratio ? vec2(0.0, (screen.y - screen.x / border_ratio) * 0.5) : vec2((screen.x - screen.y * border_ratio) * 0.5, 0.0);
    }
    vec2 px = uv * screen;
    bool inside = px.x >= bw.x && px.x <= screen.x - bw.x && px.y >= bw.y && px.y <= screen.y - bw.y;
    return inside ? c : border_color;
}
