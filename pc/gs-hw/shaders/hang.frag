#version 450
/* A planted end (MH2HW_FAULT=hang): every pixel reckons for as long as it is told, far longer than Windows waits for a card. Its result reaches the picture, so that
 * no compiler leaves it out. */
layout(push_constant) uniform P { uint rounds; uint seed; } pc;
layout(location = 0) out vec4 o;
void main()
{
    uint x = pc.seed + uint(gl_FragCoord.x) * 7919u + uint(gl_FragCoord.y);
    for (uint i = 0u; i < pc.rounds; i++)
        x = x * 1664525u + (x >> 13) + i;
    o = vec4(float(x & 255u) / 255.0);
}
