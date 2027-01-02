#version 450
// The frame at the picture's size in the window, by the host's sharp filter (pc/host/scale.c): a cubic one, as wide as the frame's pixels when the picture is smaller than the frame.
// a 0: between the four nearest pixels of the picture that scan.frag makes, as the window's device draws it.
// The frame's own numbers: mh2hw_blend.hpp. CC0 1.0.
layout(set = 0, binding = 0) uniform sampler2D frame;
layout(push_constant) uniform P { ivec2 size; ivec2 shown; float a; int each; } p;   // the frame's and the picture's size; the filter's edge
layout(location = 0) out vec4 o;
const int MOST = 24;
float cubic(float x)
{
    x = abs(x);
    return x < 1.0 ? ((p.a + 2.0) * x - (p.a + 3.0)) * x * x + 1.0 : x < 2.0 ? (((x - 5.0) * x + 8.0) * x - 4.0) * p.a : 0.0;
}
vec3 at(ivec2 q)
{
    const vec3 base = vec3(2048.0, 1024.0, 1024.0);
    return clamp(round(texelFetch(frame, clamp(q, ivec2(0), p.size - 1), 0).rgb * base) - base, 0.0, 255.0);
}
vec3 pixel(ivec2 q)
{
    q = clamp(q, ivec2(0), ivec2(p.size.x / p.each * 5 / 4, p.size.y / p.each) - 1) * p.each;
    vec3 sum = vec3(0.0);
    for (int j = 0; j < p.each; j++)
        for (int i = 0; i < p.each; i++)
        {
            float x = (float(q.x + i) + 0.5) * 0.8 - 0.5, x0 = floor(x);
            sum += mix(at(ivec2(int(x0), q.y + j)), at(ivec2(int(x0) + 1, q.y + j)), x - x0);
        }
    return round(sum / float(p.each * p.each));
}
void main()
{
    if (p.a == 0.0)
    {
        vec2 c = (floor(gl_FragCoord.xy) + 0.5) * vec2(ivec2(p.size.x * 5 / 4, p.size.y) / p.each) / vec2(p.shown) - 0.5, c0 = floor(c), f = c - c0;
        ivec2 q = ivec2(c0);
        o = vec4(mix(mix(pixel(q), pixel(q + ivec2(1, 0)), f.x), mix(pixel(q + ivec2(0, 1)), pixel(q + 1), f.x), f.y) / 255.0, 1.0);
        return;
    }
    vec2 r = vec2(p.size) / vec2(p.shown), w = max(r, vec2(1.0)), c = (floor(gl_FragCoord.xy) + 0.5) * r - 0.5;
    ivec2 first = ivec2(floor(c - 2.0 * w)) + 1, n = min(ivec2(ceil(4.0 * w)) + 1, ivec2(MOST));
    float wx[MOST], all_x = 0.0, all_y = 0.0;
    for (int i = 0; i < n.x; i++)
        all_x += wx[i] = cubic((float(first.x + i) - c.x) / w.x);
    vec3 sum = vec3(0.0);
    for (int j = 0; j < n.y; j++)
    {
        float wy = cubic((float(first.y + j) - c.y) / w.y);
        all_y += wy;
        if (wy == 0.0)
            continue;
        vec3 row = vec3(0.0);
        for (int i = 0; i < n.x; i++)
            if (wx[i] != 0.0)
                row += at(first + ivec2(i, j)) * wx[i];
        sum += row * wy;
    }
    o = vec4(clamp(sum / (all_x * all_y * 255.0), 0.0, 1.0), 1.0);
}
