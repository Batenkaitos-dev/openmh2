#version 450
// The frame's 512 columns shown 640 wide: each column of the picture between the two of the frame it lies between. A frame drawn finer than it is shown
// (anti-aliasing): the mean of the `each` x `each` pixels that one of the picture's stands for. The frame's own numbers: mh2hw_blend.hpp. CC0 1.0.
layout(set = 0, binding = 0) uniform sampler2D frame;
layout(push_constant) uniform P { float step_; int last; int each; } p;
layout(location = 0) out vec4 o;
vec3 at(ivec2 q)
{
    const vec3 base = vec3(2048.0, 1024.0, 1024.0);
    return clamp(round(texelFetch(frame, ivec2(clamp(q.x, 0, p.last), q.y), 0).rgb * base) - base, 0.0, 255.0);
}
void main()
{
    ivec2 q = ivec2(gl_FragCoord.xy) * p.each;
    vec3 sum = vec3(0.0);
    for (int j = 0; j < p.each; j++)
        for (int i = 0; i < p.each; i++)
        {
            float x = (float(q.x + i) + 0.5) * p.step_ - 0.5, x0 = floor(x);
            sum += mix(at(ivec2(int(x0), q.y + j)), at(ivec2(int(x0) + 1, q.y + j)), x - x0);
        }
    o = vec4(sum / (255.0 * float(p.each * p.each)), 1.0);
}
