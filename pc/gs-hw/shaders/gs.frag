#version 450
// The GS's pixel: the texture function, the fog, the alpha test, and the source of the blend (the card does the rest of it). Colours are 0 to 255. CC0 1.0.
layout(constant_id = 0) const int TEX = 1;      // 0 none, 1 modulate, 2 decal
layout(constant_id = 1) const int TCC = 1;
layout(constant_id = 2) const int FOG = 0;
layout(constant_id = 3) const int ATST = 0;     // 0 none, 1 greater, 2 not equal, 3 greater or equal
layout(constant_id = 4) const int BLEND = 0;    // mh2hw_stream.hpp, Blend
layout(constant_id = 5) const int CFIX = 0;
layout(constant_id = 6) const int LINEAR = 1;
layout(constant_id = 7) const int SNAP = 0;     // the texture coordinate in sixteenths of a texel, as the GS has it (at the original size only)
layout(constant_id = 8) const int SPRITE = 0;
layout(constant_id = 9) const int FILTER = 0;   // 1: the four texels mixed here in whole numbers, by sixteenths (with SNAP); 0: by the card's own filter, which differs from card to card
layout(constant_id = 10) const int DARK = 0;    // the blend's source colour is nought
layout(set = 0, binding = 0) uniform sampler2D tex_linear;
layout(set = 0, binding = 1) uniform sampler2D tex_nearest;
layout(set = 1, binding = 0) uniform sampler2D table;   // mh2hw_blend.hpp: by the source's colour and the alpha, the pair whose product is the source's share; for BLEND 6 a copy of the frame
layout(push_constant) uniform P { vec2 ofs; vec2 view; float scale; uint fogcol; uint aref; uint fix_; vec4 nudge; float whole; uint eq; } p;   // whole: the game's texels in one of the image's (1, less with a texture pack); eq: State::eq, and the highest bit (EQ_USUAL): the texture's alpha is the usual one
layout(location = 0) noperspective in vec4 v_col;
layout(location = 1) noperspective in vec3 v_stq;
layout(location = 2) noperspective in float v_fog;
layout(location = 3) flat in vec4 v_rect;
layout(location = 0, index = 0) out vec4 o;    // the frame's own numbers: mh2hw_blend.hpp
#ifdef ONE                                     // spv_gs_one_frag: for the draws whose blend needs no factor of the shader (mh2hw_spv.py)
vec4 o1;
#else
layout(location = 0, index = 1) out vec4 o1;   // the source's factor, and in its alpha the A of the blend as a share of 128
#endif
vec4 texel(ivec2 q, ivec2 last) { return round(texelFetch(tex_linear, q & last, 0) * 255.0); }   // both sides are powers of two and repeat
void main()
{
    vec4 c = floor(v_col + 1.0 / 256.0);
    if (TEX != 0)
    {
        const bool texels = SPRITE != 0 || SNAP != 0;       // else the coordinate goes to the card as it is
        vec2 size = texels ? vec2(textureSize(tex_linear, 0)) * p.whole : vec2(1.0);
        vec2 uv = SPRITE != 0 ? clamp(v_stq.xy, v_rect.xy, v_rect.zw) : v_stq.xy / v_stq.z * size;
        // what today's renderer adds; and a hair for a sprite, whose rule can end exactly on a border, where a card's own arithmetic may fall short of it
        const float margin = 1.0 / 64.0 + (SPRITE != 0 ? 1.0 / 4096.0 : 0.0);
        vec4 t;
        if (SNAP != 0 && FILTER != 0 && LINEAR != 0 && p.whole == 1.0)
        {
            ivec2 last = ivec2(size) - 1, q = ivec2(floor(uv * 16.0 + margin + p.nudge.xy)) - 8, b = q >> 4;
            vec2 f = vec2(q & 15), g = 16.0 - f;
            t = floor((texel(b, last) * g.x * g.y + texel(b + ivec2(1, 0), last) * f.x * g.y + texel(b + ivec2(0, 1), last) * g.x * f.y + texel(b + 1, last) * f.x * f.y) / 256.0 + 0.5);
        }
        else
        {
            if (SNAP != 0 && p.whole == 1.0)
                uv = (floor(uv * 16.0 + margin + p.nudge.xy) + 1.0 / 64.0) / 16.0;
            uv /= size;
            t = LINEAR != 0 ? textureLod(tex_linear, uv, 0.0) : textureLod(tex_nearest, uv, 0.0);
            t = round(t * 255.0);
            if ((p.eq & 0x80000000u) != 0u)     // a pack's file in BC7 goes to the card as it is, with 255 for a solid texel
                t.a = floor((t.a * 128.0 + 127.0) / 255.0);
        }
        if (TEX == 1)
        {
            c.rgb = min(floor(t.rgb * c.rgb / 128.0), 255.0);
            if (TCC != 0)
                c.a = min(floor(t.a * c.a / 128.0), 255.0);
        }
        else
            c = TCC != 0 ? t : vec4(t.rgb, c.a);
    }
    if (ATST == 1 && !(c.a > float(p.aref)))
        discard;
    if (ATST == 2 && c.a == float(p.aref))
        discard;
    if (ATST == 3 && c.a < float(p.aref))
        discard;
    if (FOG != 0)
    {
        vec3 fc = vec3(float(p.fogcol & 255u), float((p.fogcol >> 8) & 255u), float((p.fogcol >> 16) & 255u));
        float f = floor(v_fog + 0.5);
        c.rgb = floor((c.rgb * f + fc * (256.0 - f) + 128.0) / 256.0);
    }
    if (DARK != 0)
        c.rgb = vec3(0.0);
    // the game never writes the lowest bit of red (FBMSK 1 on every draw): it is taken off here, and in a blend by the frame's own digits
    const vec3 base = vec3(2048.0, 1024.0, 1024.0), one = 1.0 / base;
    float a = CFIX != 0 ? float(p.fix_) : c.a, f = a / 128.0;
    o1 = vec4(f);
    if (BLEND == 1 && a >= 128.0)               // 128: the source alone. More goes past it, by the same sum, and the draws after it bring it back into the range (mh2hw.cpp, draws)
    {
        o.rgb = (base + vec3(floor(c.r * 0.5) * 2.0, c.gb)) * one;
        o1.rgb = vec3(f);
    }
    else if (BLEND == 1)
    {
        int row = int(min(a, 128.0));
        vec4 r = texelFetch(table, ivec2(int(c.r), row), 0);
        vec2 g = texelFetch(table, ivec2(int(c.g), row), 0).xy, b = texelFetch(table, ivec2(int(c.b), row), 0).xy;
        o.rgb = vec3(r.z, g.x, b.x);
        o1.rgb = vec3(r.w, g.y, b.y);
    }
    else if (BLEND == 0 || BLEND == 4)
    {
        vec3 v = BLEND == 0 ? c.rgb : min(floor(c.rgb * f), 255.0);
        o.rgb = (base + vec3(floor(v.r * 0.5) * 2.0, v.gb)) * one;
    }
    else if (BLEND == 2)
    {
        vec3 v = floor(c.rgb * f);
        o.rgb = vec3(floor(v.r * 0.5) * 2.0, v.gb) * one;
    }
    else if (BLEND == 5)
    {
        vec3 v = ceil(c.rgb * f);
        o.rgb = vec3(ceil(v.r * 0.5) * 2.0, v.gb) * one;
    }
    else if (BLEND == 6)        // every other equation of the GS's: (A - B) C / 128 + D in whole numbers
    {
        vec4 under = texelFetch(table, ivec2(gl_FragCoord.xy), 0);
        ivec3 of[3] = ivec3[3](ivec3(c.rgb), clamp(ivec3(round(under.rgb * base - base)), 0, 255), ivec3(0));
        int by[3] = int[3](int(c.a), int(round(under.a * 255.0)), int(p.fix_));
        ivec3 v = ((of[p.eq & 3u] - of[p.eq >> 2 & 3u]) * by[p.eq >> 4 & 3u] >> 7) + of[p.eq >> 6 & 3u];
        if ((p.eq & 0x200u) != 0u && c.a < 128.0)
            v = ivec3(c.rgb);
        v = (p.eq & 0x100u) != 0u ? v & 255 : clamp(v, 0, 255);
        o.rgb = (base + vec3(v.r & 254, v.gb)) * one;
    }
    else                        // (Cd - Cs) F, the title's fade: the table's second half. F is 128 at the most (mh2hw_stream.hpp, state_build)
    {
        int row = 129 + int(a);
        vec4 r = texelFetch(table, ivec2(int(c.r), row), 0);
        vec2 g = texelFetch(table, ivec2(int(c.g), row), 0).xy, b = texelFetch(table, ivec2(int(c.b), row), 0).xy;
        o.rgb = vec3(r.z, g.x, b.x);
        o1.rgb = vec3(r.w, g.y, b.y);
    }
    o.a = c.a / 255.0;
}
