#version 450
// A triangle's vertex (mh2hw_stream.hpp, Vtx): the GS's own screen coordinates in sixteenths of a pixel. CC0 1.0.
layout(location = 0) in uvec2 xy;
layout(location = 1) in uint z;
layout(location = 2) in uvec4 rgba;
layout(location = 3) in vec3 stq;
layout(location = 4) in uint fog;
layout(push_constant) uniform P { vec2 ofs; vec2 view; float scale; uint fogcol; uint aref; uint fix_; vec4 nudge; float whole; uint eq; vec2 org; } p;   // view, org: the viewport's size and its corner in the frame, in pixels (mh2hw.cpp, view_of)
layout(location = 0) noperspective out vec4 v_col;
layout(location = 1) noperspective out vec3 v_stq;
layout(location = 2) noperspective out float v_fog;
layout(location = 3) flat out vec4 v_rect;
// The GS's depth is a whole number. A 32-bit float from 0.5 to 1 has its last digit at 2^-24: with one step of the depth there, the card rounds a slope's depth to a whole number by
// itself, to the nearest, as today's renderer does (13.72): surfaces that lie on each other tie, and the later one is seen. Sloped surfaces stay below 2^23 - 2^16; what lies above
// (the 2D's few constants) goes 65536 steps to one.
float depth(uint z)
{
    const uint top = 0x7F0000u;
    return 0.5 + (float(z < top ? z : top + ((z - top) >> 16)) + p.nudge.z) * (1.0 / 16777216.0);
}
void main()
{
    // the GS samples a pixel at its whole-numbered coordinate, the card at its middle: half a pixel of the picture, whatever its scale
    vec2 pos = (vec2(xy) - p.ofs) / 16.0 * p.scale + 0.5;
    gl_Position = vec4((pos - p.org) / p.view * 2.0 - 1.0, depth(z), 1.0);
    v_col = vec4(rgba);
    v_stq = stq;
    v_fog = float(fog);
    v_rect = vec4(0.0);
}
