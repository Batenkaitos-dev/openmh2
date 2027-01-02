#version 450
// A sprite, one instance a record (mh2hw_stream.hpp, Spr); its four corners by the vertex's number. CC0 1.0.
layout(location = 0) in uvec4 xyxy;
layout(location = 1) in uint z;
layout(location = 2) in uvec4 rgba;
layout(location = 3) in vec4 uvuv_;
layout(location = 4) in uint fog;
layout(push_constant) uniform P { vec2 ofs; vec2 view; float scale; uint fogcol; uint aref; uint fix_; vec4 nudge; float whole; uint eq; vec2 org; } p;   // view, org: the viewport's size and its corner in the frame, in pixels (mh2hw.cpp, view_of)
layout(location = 0) noperspective out vec4 v_col;
layout(location = 1) noperspective out vec3 v_stq;
layout(location = 2) noperspective out float v_fog;
layout(location = 3) flat out vec4 v_rect;   // the texels the original picture's samples lie between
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
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    vec2 a = (vec2(xyxy.xy) - p.ofs) / 16.0, b = (vec2(xyxy.zw) - p.ofs) / 16.0;
    vec2 pos = mix(a, b, corner) * p.scale + 0.5;
    gl_Position = vec4((pos - p.org) / p.view * 2.0 - 1.0, depth(z), 1.0);
    vec2 d = b - a;
    d = mix(d, vec2(1.0), equal(d, vec2(0.0)));
    vec2 step_ = (uvuv_.zw - uvuv_.xy) / d;
    // at the original size: a side whose first corner is the right or the lower one (the game mirrors its gauges so) is sampled a 64th of a pixel further on, as today's
    // renderer has it (mh2hw_compare steps, sprite), but for a length that is a power of two: where a coordinate that falls lies exactly between two sixteenths of a texel, it
    // takes the lower one
    uvec2 len = uvec2(abs(ivec2(xyxy.zw) - ivec2(xyxy.xy)));
    bvec2 far = bvec2(xyxy.z < xyxy.x && (len.x & (len.x - 1u)) != 0u, xyxy.w < xyxy.y && (len.y & (len.y - 1u)) != 0u);
    vec4 uvuv = uvuv_ + (p.scale == 1.0 ? mix(vec2(0.0), step_ / 64.0, far).xyxy : vec4(0.0));
    // finer than the original, a pixel's part is sampled in its own middle (nothing moves at scale 1) and never beyond the texels the original touched:
    // so a glyph keeps its place, and its neighbours in the texture do not show at its edge
    vec2 uv = mix(uvuv.xy, uvuv.zw, corner) + (0.5 / p.scale - 0.5) * step_;
    vec2 lo = min(a, b), hi = max(a, b);
    bvec2 copied = bvec2(false);
    // An unfiltered copy, a texel for a pixel (the still picture behind the game's pause): each texel fills its own pixel of the original, whichever point of the texel the original
    // takes. By the rule above one taken at its very edge would begin half a pixel late, and the whole picture would move as it becomes a still one.
    if (p.nudge.w != 0.0 && p.scale > 1.0)
    {
        vec2 took = uvuv.xy + (ceil(lo) - a) * step_ + 1.0 / 1024.0;
        copied = lessThan(abs(abs(step_) - 1.0), vec2(1.0 / 4096.0));
        uv += mix(vec2(0.0), 0.5 - fract(took), copied);
    }
    // from the texel at the sprite's low edge (a letter's cell can begin between two of the original's pixels) to the last one the original took, or the last
    // before its high edge, which lies outside the sprite
    vec2 last = max(ceil(hi) - 1.0, ceil(lo));
    vec2 ulo = uvuv.xy + (lo - a) * step_, uhi = uvuv.xy + (hi - a) * step_, ulast = uvuv.xy + (last - a) * step_;
    vec2 way = sign(uhi - ulo), uend = way * max(way * ulast, way * uhi - 1.0);
    uend = mix(uend, ulo, equal(way, vec2(0.0)));
    v_rect = vec4(min(ulo, uend), max(ulo, uend));
    // and in such a copy all of the first and of the last texel: an image finer than the game's texture (the frame kept, a pack's) has more than one pixel in each
    v_rect = mix(v_rect, vec4(floor(v_rect.xy + 1.0 / 1024.0), floor(v_rect.zw + 1.0 / 1024.0) + 1.0 - 1.0 / 1024.0), copied.xyxy);
    v_col = vec4(rgba);
    v_stq = vec3(uv, 1.0);
    v_fog = float(fog);
}
