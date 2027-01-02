#version 450
// One small picture by which the renderer learns how the card rounds a blend (mh2hw.cpp, choose_sum): first the frame's colours, then the sources over them through the
// table of mh2hw_blend.hpp. A source and a frame colour of its own at each pixel; the alpha goes down the rows. CC0 1.0.
layout(set = 0, binding = 0) uniform sampler2D table;
layout(push_constant) uniform P { int second; } p;
layout(location = 0, index = 0) out vec4 o;
layout(location = 0, index = 1) out vec4 o1;
void main()
{
    ivec2 q = ivec2(gl_FragCoord.xy);
    ivec3 s = (q.x * ivec3(1, 37, 91) + q.y * ivec3(53, 29, 7) + ivec3(0, 11, 5)) & 255, d = (q.x * ivec3(35, 1, 13) + q.y * ivec3(17, 61, 3) + ivec3(9, 0, 77)) & 255;
    if (p.second == 0)
    {
        o = vec4(vec3(2048 + (d.r & 254), 1024 + d.gb) / vec3(2048.0, 1024.0, 1024.0), 0.0);
        o1 = vec4(0.0);
        return;
    }
    vec4 r = texelFetch(table, ivec2(s.r, q.y), 0), g = texelFetch(table, ivec2(s.g, q.y), 0), b = texelFetch(table, ivec2(s.b, q.y), 0);
    o = vec4(r.z, g.x, b.x, 0.0);
    o1 = vec4(r.w, g.y, b.y, float(q.y) / 128.0);
}
