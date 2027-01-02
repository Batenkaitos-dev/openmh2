/* The GS's blend by a card's own blender, to the last bit where the card allows it. Part of the port (CC0 1.0).
 *
 * The GS mixes a source Cs over the frame's Cd as floor((Cs - Cd) A / 128) + Cd, and the game's frames never take red's lowest bit (FBMSK 1). A card's blender on a frame of
 * 8-bit colours does the sum with too few digits: 23 % of all (Cs, Cd, A) come out a step or two off on an NVIDIA card, 3 % on an AMD one (mh2hw_compare steps).
 *
 * So the frame is one of 16-bit floats and holds 1024 + the colour (red: 2048 + the colour). A 16-bit float has 11 binary digits, so between 1024 and 2047 its last digit is one
 * whole step of a colour, and between 2048 and 4095 two steps: what the card does to a sum it stores is then the GS's own rounding, and red's lowest bit cannot be written at all.
 * What is stored is that divided by 1024 (red: by 2048), a power of two that changes nothing of this: black is then 1, 1, 1, and with the alpha kept as a share of 255 the game's
 * clear is one that a card can do without touching the pixels (an AMD Radeon 890M: 0.2 ms less a picture at 4x).
 * The blend is S x F + frame x (1 - A / 128): the card's factor of the source, F, is a second output of the shader, and S x F must be (1024 + Cs) A / 128, less what makes
 * the card's rounding one down. Both are 16-bit floats, so not every product can be had: this table holds, for each Cs and A, a pair whose product gives the right answer
 * for every Cd, or for the most of them.
 *
 * What a card does to the sum was measured with made-up pictures, over all 256 x 256 x 127 values:
 *   SUM_CUT      the exact sum, cut off (an AMD Radeon 890M; the processor's Vulkan): every value can be had right.
 *   SUM_NEAREST  each product is kept in eighths of the last digit, with one more bit that says that something was cut off, and the sum of the two is rounded to the nearest,
 *                a tie to the even (an NVIDIA RTX 5070): the frame's share is then uncertain by up to 7/128 of a step, which no source can know, and some 3 % of the
 *                values are one step off (none where A is a multiple of 32).
 * The renderer measures which of the two a card does as it starts (mh2hw.cpp, choose_sum). */
#ifndef MH2HW_BLEND_HPP
#define MH2HW_BLEND_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace mh2hw
{
enum CardSum { SUM_CUT, SUM_NEAREST, SUM_COUNT };
static const char *const sum_name[SUM_COUNT] = {"cut off", "rounded to the nearest"};

/* a number of at most 11 binary digits, 2^-14 to 65504 or 0, or below nought, as a 16-bit float */
static inline uint16_t to_half(double v)
{
    if (v < 0)
        return uint16_t(0x8000 | to_half(-v));
    if (v == 0)
        return 0;
    int e;
    const double m = frexp(v, &e);              /* v = m 2^e, m from 0.5 */
    return uint16_t((e + 14) << 10 | (int(m * 2048.0) - 1024));
}
static inline double from_half(uint16_t h)
{
    const int e = h >> 10 & 31, m = h & 1023;
    const double v = e ? ldexp(double(1024 + m), e - 25) : ldexp(double(m), -24);
    return h & 0x8000 ? -v : v;
}
static inline double digits11(double v)         /* the nearest number of 11 binary digits */
{
    int e;
    frexp(v, &e);
    const double u = ldexp(1.0, e - 11);
    return floor(v / u + 0.5) * u;
}

struct BlendTable
{
    enum { W = 256, ROWS = 129, H = 2 * ROWS };  /* Cs across, A down: first for (Cs - Cd) A / 128 + Cd, then for (Cd - Cs) A / 128, whose source is below nought in places */
    std::vector<uint16_t> t;                    /* four halves each: S / 1024 and F of green and blue, S / 2048 and F of red */
    long wrong = 0, all = 0;                    /* how many of the results (each Cs, A and Cd; red and one other) are not the GS's, by the model */
};

static inline BlendTable make_blend_table(CardSum how)
{
    BlendTable b;
    b.t.assign(size_t(BlendTable::W) * BlendTable::H * 4, 0);
    /* which whole numbers are a product of two of at most 11 digits, and one of the two */
    std::vector<uint16_t> part(1 << 16);
    if (how == SUM_NEAREST)
        for (int p = 1; p < 2048; p++)
            for (int q = 1; q < 2048 && p * q < 1 << 16; q++)
                part[size_t(p * q)] = uint16_t(p);
    int frame[256], kept[256];
    for (int row = 0; row < BlendTable::H; row++)
        for (int red = 0; red < 2; red++)
        {
            const bool turned = row >= BlendTable::ROWS;
            const int A = turned ? row - BlendTable::ROWS : row, of_frame = turned ? A : 128 - A;       /* the frame's share, in 128ths */
            const int u = red ? 2 : 1, nd = red ? 128 : 256;       /* steps of the colour in the last digit; how many values the frame can have */
            /* everything in 256ths of the last digit. The frame's share of the sum, and as SUM_NEAREST keeps it, in sixteenths */
            for (int k = 0; k < nd; k++)
            {
                frame[k] = (1024 + k) * of_frame * 2;
                kept[k] = (frame[k] >> 5) * 2 + ((frame[k] & 31) != 0);
            }
            const int nought = 1024 << 8;                           /* a sum below this is brought up to it afterwards */
            for (int cs = 0; cs < 256; cs++)
            {
                uint16_t *const o = &b.t[(size_t(row) * 256 + size_t(cs)) * 4 + (red ? 2 : 0)];
                b.all += nd;
                /* the source's share: whole in 256ths for red as well */
                const int own = turned ? (1024 * u * (128 - A) - cs * A) * 2 / u : (1024 * u + cs) * A * 2 / u;
                if (!of_frame)                                      /* nothing of the frame */
                {
                    o[0] = to_half((turned ? 1024.0 * u : 1024 * u + (red ? cs & 254 : cs)) / (1024.0 * u));
                    o[1] = to_half(1.0);
                    continue;
                }
                if (!own)                                           /* nothing of the source */
                    continue;
                double s = 0, f = 0;
                if (how == SUM_CUT)
                {
                    /* the sums' fractions are `low`, low + g, low + 2 g ...: the source's share may be `low` less, and up to g - low more */
                    int g = of_frame * 2;
                    for (int x = 256, y; x; y = g % x, g = x, x = y) {}
                    const int low = (own + frame[0]) % g;
                    const double from = own - low, to = from + g;   /* `to` itself is too much */
                    double off = 1e9;
                    if (!turned && cs % u == 0)
                    {
                        s = 1024 * u + cs;
                        f = A / 128.0;
                        off = 0;
                    }
                    for (int p = 1024; p < 2048 && off > 0; p++)
                    {
                        const double q = digits11((from + to) * 0.5 / 256 * u / p), v = p * q * 256 / u, d = v < from ? from - v : v >= to ? v - to + 1e-9 : 0;
                        if (d < off)                                /* none fits: the nearest there is */
                        {
                            off = d;
                            s = p;
                            f = q;
                        }
                    }
                    const double share = s * f * 256 / u;
                    if (share < from || share >= to)
                        for (int k = 0; k < nd; k++)
                            b.wrong += int(floor(std::max(double(nought), share + frame[k]) / 256)) != std::max(nought, own + frame[k]) >> 8;
                }
                else
                {
                    /* the source's share as the card keeps it, a whole number of sixteenths: the one that is wrong for the fewest frames */
                    const int mid = (own - 128) >> 4;
                    int best = 1 << 30, at = 0;
                    for (int j = 0; j < 9; j++)
                    {
                        const int k = mid + (j & 1 ? -(j + 1) / 2 : j / 2), size = abs(k);
                        if (!k || (!turned && k < 1) || (!(k & 1) && !part[size_t(size)]))
                            continue;
                        int bad = 0;
                        for (int c = 0; c < nd && bad < best; c++)
                        {
                            const int v = std::max(nought >> 4, k + kept[c]), r = v & 15;
                            bad += (v >> 4) + (r > 8 || (r == 8 && (v >> 4 & 1))) != std::max(nought, own + frame[c]) >> 8;
                        }
                        if (bad < best)
                        {
                            best = bad;
                            at = k;
                        }
                    }
                    b.wrong += best;
                    if (at & 1)                                     /* anything strictly between the two eighths */
                        for (int p = 1024; p < 2048 && f == 0; p++)
                        {
                            const double q = digits11(at / 16.0 * u / p), v = p * q * 16 / u;
                            if (v > at - 0.999 && v < at + 0.999)
                            {
                                s = p;
                                f = q;
                            }
                        }
                    else
                    {
                        s = part[size_t(abs(at))];
                        f = at / s / 16.0 * u;
                    }
                }
                if (f < 0)
                {
                    s = -s;
                    f = -f;
                }
                for (; f != 0 && f < 1 / 1024.0; f *= 2)            /* a 16-bit float's smallest numbers have fewer digits */
                    s /= 2;
                o[0] = to_half(s / (1024.0 * u));
                o[1] = to_half(f);
            }
        }
    return b;
}
}
#endif
