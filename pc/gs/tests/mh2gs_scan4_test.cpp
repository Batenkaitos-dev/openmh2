/* The 4x scan-out (MH2GS_SCANOUT=4, development builds): with 16 samples and high resolution the picture is four times the mode's size and each
 * sample is a pixel of its own. The test draws triangles whose edges are a quarter pixel apart on the sample grid and reads the pictures:
 *   - with the switch unset, 16 samples and high resolution give the double picture; with it set and only 4 samples, the double one too;
 *   - with it set and 16 samples the picture is four times the mode's size, and a band of a quarter pixel in each pixel of a square lights
 *     exactly one column (then one row) in each 4x4 block of the picture, the columns 0, 1, 2 and 3 for the bands at 0, 1/4, 2/4 and 3/4
 *     (the order of the samples in the scan-out's shader), nothing else.
 * Needs a Vulkan GPU (it exits 77, "skipped", where mh2gs finds none, and in a release build, which has no switch). Part of the port (CC0 1.0).
 *
 *   mh2gs_scan4_test */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>

#include "../mh2gs.h"

#ifdef _WIN32
#include <stdlib.h>
#endif

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { PRIM = 0x00, RGBAQ = 0x01, UV = 0x03, XYZ2 = 0x05, TEX0_1 = 0x06, TEX1_1 = 0x14, XYOFFSET_1 = 0x18, PRMODECONT = 0x1A, TEXFLUSH = 0x3F,
       SCISSOR_1 = 0x40, COLCLAMP = 0x46, TEST_1 = 0x47, FRAME_1 = 0x4C, ZBUF_1 = 0x4E, BITBLTBUF = 0x50, TRXPOS = 0x51, TRXREG = 0x52, TRXDIR = 0x53 };

struct Gif
{
    std::vector<uint64_t> ads;
    void ad(uint32_t reg, uint64_t data) { ads.push_back(data); ads.push_back(reg); }
    std::vector<uint64_t> out;
    void flush_ads()
    {
        if (ads.empty())
            return;
        out.push_back(uint64_t(ads.size() / 2) | (1ull << 15) | (0ull << 58) | (1ull << 60));   /* NLOOP, EOP, PACKED, NREG 1 */
        out.push_back(0xE);                                                                    /* REGS: A+D */
        out.insert(out.end(), ads.begin(), ads.end());
        ads.clear();
    }
    void image(const void *data, size_t bytes)   /* bytes a multiple of 16 */
    {
        flush_ads();
        out.push_back((bytes / 16) | (1ull << 15) | (2ull << 58));                               /* IMAGE */
        out.push_back(0);
        const uint64_t *q = static_cast<const uint64_t *>(data);
        out.insert(out.end(), q, q + bytes / 8);
    }
    void send()
    {
        flush_ads();
        if (!out.empty())
            mh2gs_gif(3, out.data(), out.size() * 8);
        out.clear();
    }
};

static const uint32_t FB_W = 640, FB_H = 448, OFS = 1728, OFSY = 1824;   /* the offsets that put (0,0) at the corner */
static const uint32_t ZBP = 140;
static const int R0 = 100, N = 16;                                        /* the square: N x N pixels from (R0, R0) */

static void setup(Gif &g)
{
    g.ad(FRAME_1, 0ull | (10ull << 16));                                   /* base 0, 640 wide, CT32 */
    g.ad(ZBUF_1, ZBP | (1ull << 32));                                      /* Z32, writes off */
    g.ad(XYOFFSET_1, uint64_t(OFS << 4) | (uint64_t(OFSY << 4) << 32));
    g.ad(SCISSOR_1, 0ull | (uint64_t(FB_W - 1) << 16) | (0ull << 32) | (uint64_t(FB_H - 1) << 48));
    g.ad(TEST_1, 0);
    g.ad(COLCLAMP, 1);
    g.ad(PRMODECONT, 1);
}

/* a rectangle of two triangles, corners in sixteenths of a pixel, flat colour */
static void rect16(Gif &g, int x0, int y0, int x1, int y1, uint32_t rgba)
{
    /* different Z at the three vertices of a triangle: with equal Z the library takes a triangle for a flat UI primitive and does not separate its samples */
    auto v = [&](int x, int y, uint32_t z) { g.ad(XYZ2, uint64_t((x + int(OFS) * 16)) | (uint64_t((y + int(OFSY) * 16)) << 16) | (uint64_t(z) << 32)); };
    g.ad(RGBAQ, rgba | (0x3F800000ull << 32));
    g.ad(PRIM, 3);
    v(x0, y0, 1000); v(x1, y0, 1001); v(x0, y1, 1002);
    v(x1, y0, 1001); v(x1, y1, 1003); v(x0, y1, 1002);
}

static void clear(Gif &g)
{
    g.ad(PRIM, 6 | (1u << 8));                                             /* a sprite */
    g.ad(RGBAQ, 0x00000000u | (0x3F800000ull << 32));
    g.ad(XYZ2, uint64_t(OFS << 4) | (uint64_t(OFSY << 4) << 16));
    g.ad(XYZ2, uint64_t((FB_W + OFS) << 4) | (uint64_t((FB_H + OFSY) << 4) << 16));
}

static void display()
{
    mh2gs_priv_write(0x12000000, 0xFF25);                                  /* PMODE: circuit 1, alpha from ALP */
    mh2gs_priv_write(0x12000010, (32ull << 3) | (2ull << 13));             /* SMODE1: NTSC, analogue */
    mh2gs_priv_write(0x12000020, 0);                                       /* SMODE2: progressive */
    mh2gs_priv_write(0x12000070, 0ull | (10ull << 9) | (0ull << 15));      /* DISPFB1: base 0, 640 wide, CT32 */
    mh2gs_priv_write(0x12000080, 636ull | (50ull << 12) | (3ull << 23) | (0ull << 27) | (2559ull << 32) | (447ull << 44));
    mh2gs_priv_write(0x120000E0, 0);
}

struct Picture
{
    std::vector<uint8_t> px;   /* RGBA8 */
    uint32_t w = 0, h = 0, mw = 0, mh = 0;
    bool lit(uint32_t x, uint32_t y) const { return px[(size_t(y) * w + x) * 4] > 128; }
};

static bool picture(Picture &p)
{
    uint64_t id = mh2gs_vsync(0, 1);
    mh2gs_frame f;
    memset(&f, 0, sizeof(f));
    if (!id || !mh2gs_get_frame(id, &f))
        return false;
    p.w = f.width;
    p.h = f.height;
    p.mw = f.mode_width;
    p.mh = f.mode_height;
    p.px.resize(size_t(f.width) * f.height * 4);
    for (uint32_t y = 0; y < f.height; y++)
        memcpy(&p.px[size_t(y) * f.width * 4], static_cast<const uint8_t *>(f.pixels) + size_t(y) * f.stride, size_t(f.width) * 4);
    return true;
}

/* a stream with 3D triangles (a different Z at each vertex), Gouraud colours and a 64x64 texture, the same at every call */
static uint32_t rng_state = 1;
static uint32_t rnd() { rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 8; }

static void scene(Gif &g)
{
    std::vector<uint32_t> tex(64 * 64);
    rng_state = 77;
    for (auto &t : tex)
        t = (rnd() & 0x00FFFFFF) | 0x80000000u;
    g.ad(BITBLTBUF, (uint64_t(9000) << 32) | (uint64_t(1) << 48) | (uint64_t(0) << 56));
    g.ad(TRXPOS, 0);
    g.ad(TRXREG, 64 | (uint64_t(64) << 32));
    g.ad(TRXDIR, 0);
    g.image(tex.data(), tex.size() * 4);
    g.ad(TEX0_1, 9000 | (uint64_t(1) << 14) | (uint64_t(0) << 20) | (uint64_t(6) << 26) | (uint64_t(6) << 30) | (1ull << 34));
    g.ad(TEX1_1, 0);
    g.ad(TEXFLUSH, 0);
    for (int pass = 0; pass < 2; pass++)
    {
        g.ad(PRIM, 3 | (1u << 3) | (pass ? (1u << 4) | (1u << 8) : 0u));   /* a triangle, Gouraud; the second pass textured (UV) */
        for (int t = 0; t < 120; t++)
        {
            int cx = 200 + int(rnd() % 64), cy = 200 + int(rnd() % 64);
            for (int k = 0; k < 3; k++)
            {
                int x = (cx + int(rnd() % 25) - 12) * 16 + int(rnd() % 16), y = (cy + int(rnd() % 25) - 12) * 16 + int(rnd() % 16);
                uint32_t z = 1000 + rnd() % 4000;
                g.ad(RGBAQ, (rnd() & 0xFFFFFF) | 0x80000000u | (0x3F800000ull << 32));
                if (pass)
                    g.ad(UV, uint64_t((rnd() % 60) << 4) | (uint64_t((rnd() % 60) << 4) << 16));
                g.ad(XYZ2, uint64_t(x + int(OFS) * 16) | (uint64_t(y + int(OFSY) * 16) << 16) | (uint64_t(z) << 32));
            }
        }
    }
}

static void set_switch(bool on)
{
#ifdef _WIN32
    _putenv(on ? "MH2GS_SCANOUT=4" : "MH2GS_SCANOUT=");
#else
    if (on)
        setenv("MH2GS_SCANOUT", "4", 1);
    else
        unsetenv("MH2GS_SCANOUT");
#endif
}

/* init, one picture of the plain screen, its size; returns 0 on success, 77 where no GPU */
static int open_and_size(uint32_t samples, bool sw, Picture &p)
{
    set_switch(sw);
    mh2gs_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.abi_version = MH2GS_ABI_VERSION;
    cfg.super_sampling = samples;
    cfg.high_resolution_scanout = 1;
    int r = mh2gs_init(&cfg);
    if (r != 0)
        return 77;
    display();
    Gif g;
    setup(g);
    clear(g);
    g.send();
    if (!picture(p))
    {
        printf("FAIL: no picture\n");
        failures++;
    }
    return 0;
}

/* init (16 samples, the switch on or off), the stream of triangles, one picture; returns 0, or 77 where there is no card */
static int open_stream(bool sw, Picture &p)
{
    set_switch(sw);
    mh2gs_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.abi_version = MH2GS_ABI_VERSION;
    cfg.super_sampling = 16;
    cfg.high_resolution_scanout = 1;
    if (mh2gs_init(&cfg) != 0)
        return 77;
    display();
    Gif g;
    setup(g);
    clear(g);
    scene(g);
    g.send();
    if (!picture(p))
    {
        printf("FAIL: no picture\n");
        failures++;
    }
    return 0;
}

/* The textured case: two screen-aligned squares of two triangles each, a 64x64 texture, one magnified (0.5 texel a pixel) and one minified (1.9 texels a
 * pixel), drawn with the texture filter nearest or bilinear (TEX1_1's MMAG and MMIN, decal, no mip levels), at 2x and at 4x in one process. */
struct TexRect
{
    int x0, y0, w;
    double s;
};
static const TexRect TEXR[2] = { { 100, 100, 64, 0.5 }, { 200, 100, 32, 1.9 } };

static std::vector<uint32_t> make_tex()
{
    std::vector<uint32_t> t(64 * 64);
    rng_state = 4321;
    for (auto &v : t)
        v = (rnd() & 0x00FFFFFF) | 0x80000000u;
    return t;
}

static void tex_scene(Gif &g, bool bilinear)
{
    std::vector<uint32_t> tex = make_tex();
    g.ad(BITBLTBUF, (uint64_t(9000) << 32) | (uint64_t(1) << 48) | (uint64_t(0) << 56));
    g.ad(TRXPOS, 0);
    g.ad(TRXREG, 64 | (uint64_t(64) << 32));
    g.ad(TRXDIR, 0);
    g.image(tex.data(), tex.size() * 4);
    g.ad(TEX0_1, 9000 | (uint64_t(1) << 14) | (uint64_t(0) << 20) | (uint64_t(6) << 26) | (uint64_t(6) << 30) | (1ull << 34) | (1ull << 35));   /* RGBA, decal */
    g.ad(TEX1_1, bilinear ? ((1ull << 5) | (1ull << 6)) : 0ull);                                                                            /* MMAG, MMIN: linear or nearest */
    g.ad(TEXFLUSH, 0);
    g.ad(RGBAQ, 0x80808080u | (0x3F800000ull << 32));
    g.ad(PRIM, 3 | (1u << 4) | (1u << 8));   /* a triangle, textured, UV */
    for (const TexRect &r : TEXR)
    {
        const int x0 = r.x0 * 16, y0 = r.y0 * 16, x1 = (r.x0 + r.w) * 16, y1 = (r.y0 + r.w) * 16;
        auto v = [&](int x, int y, uint32_t z)
        {
            const int u = int((x - x0) * r.s + 0.5), w = int((y - y0) * r.s + 0.5);   /* sixteenths of a texel */
            g.ad(UV, uint64_t(u) | (uint64_t(w) << 16));
            g.ad(XYZ2, uint64_t(x + int(OFS) * 16) | (uint64_t(y + int(OFSY) * 16) << 16) | (uint64_t(z) << 32));
        };
        v(x0, y0, 1000); v(x1, y0, 1001); v(x0, y1, 1002);
        v(x1, y0, 1001); v(x1, y1, 1003); v(x0, y1, 1002);
    }
}

/* init (16 samples, the switch on or off), the textured stream, one picture; returns 0, or 77 where there is no card */
static int open_tex(bool sw, bool bilinear, Picture &p)
{
    set_switch(sw);
    mh2gs_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.abi_version = MH2GS_ABI_VERSION;
    cfg.super_sampling = 16;
    cfg.high_resolution_scanout = 1;
    if (mh2gs_init(&cfg) != 0)
        return 77;
    display();
    Gif g;
    setup(g);
    clear(g);
    tex_scene(g, bilinear);
    g.send();
    if (!picture(p))
    {
        printf("FAIL: no picture\n");
        failures++;
    }
    return 0;
}

/* the bilinear model's variant, set by the caller: g_quant 0 the texel coordinate as it is, 1 held to sixteenths of a texel (floor), 2 (rounded); g_trunc the
 * blend cut instead of rounded */
static int g_quant = 0, g_trunc = 0;

/* a channel of the expected value of a sample at texel coordinates (u, v): nearest (the texel the point lies in) or bilinear (the four around it) */
static int expect_ch(const std::vector<uint32_t> &tex, double u, double v, bool bilinear, int ch)
{
    auto at = [&](int x, int y)
    {
        x = x < 0 ? 0 : (x > 63 ? 63 : x);
        y = y < 0 ? 0 : (y > 63 ? 63 : y);
        return double((tex[size_t(y) * 64 + size_t(x)] >> (8 * ch)) & 0xFF);
    };
    if (!bilinear)
        return int(at(int(std::floor(u)), int(std::floor(v))));
    double tu = u - 0.5, tv = v - 0.5;
    if (g_quant == 1)
    {
        tu = std::floor(tu * 16) / 16;
        tv = std::floor(tv * 16) / 16;
    }
    else if (g_quant == 2)
    {
        tu = std::floor(tu * 16 + 0.5) / 16;
        tv = std::floor(tv * 16 + 0.5) / 16;
    }
    const int iu = int(std::floor(tu)), iv = int(std::floor(tv));
    const double fu = tu - iu, fv = tv - iv;
    const double a = at(iu, iv) * (1 - fu) + at(iu + 1, iv) * fu, b = at(iu, iv + 1) * (1 - fu) + at(iu + 1, iv + 1) * fu;
    return int(a * (1 - fv) + b * fv + (g_trunc ? 0.0 : 0.5));
}

struct TexStats
{
    long n = 0, over1 = 0;
    int largest = 0;
};

/* where the squares are in the picture: each one's box found by its drawn pixels (the clear colour is black; a texel with all three channels 0 would be
 * taken for the background, and the texture holds none), the origin TEXR names read from it, and the distinct colours drawn in each box counted */
struct Placed
{
    bool ok = false;
    TexRect r[2];
    long drawn[2] = { 0, 0 }, colours[2] = { 0, 0 };
    int ox = 0, oy = 0;
};

static Placed find_squares(const Picture &p)
{
    Placed q;
    q.r[0] = TEXR[0];
    q.r[1] = TEXR[1];
    auto drawn = [&](uint32_t x, uint32_t y)
    {
        const uint8_t *c = &p.px[(size_t(y) * p.w + x) * 4];
        return (c[0] | c[1] | c[2]) != 0;
    };
    std::vector<char> col(p.w, 0);
    for (uint32_t y = 0; y < p.h; y++)
        for (uint32_t x = 0; x < p.w; x++)
            if (drawn(x, y))
                col[x] = 1;
    int runs = 0;
    uint32_t xs[2] = { 0, 0 }, xe[2] = { 0, 0 };
    for (uint32_t x = 0; x < p.w; x++)
        if (col[x])
        {
            if (x == 0 || !col[x - 1])
            {
                if (runs < 2)
                    xs[runs] = x;
                runs++;
            }
            if (runs >= 1 && runs <= 2)
                xe[runs - 1] = x;
        }
    if (runs != 2)
    {
        printf("textured: %d column runs of drawn pixels, two expected\n", runs);
        return q;
    }
    bool ok = true;
    int ox[2] = { 0, 0 }, oy[2] = { 0, 0 };
    for (int i = 0; i < 2; i++)
    {
        uint32_t y0 = p.h, y1 = 0;
        std::set<uint32_t> seen;
        for (uint32_t y = 0; y < p.h; y++)
            for (uint32_t x = xs[i]; x <= xe[i]; x++)
                if (drawn(x, y))
                {
                    y0 = y < y0 ? y : y0;
                    y1 = y > y1 ? y : y1;
                    q.drawn[i]++;
                    const uint8_t *c = &p.px[(size_t(y) * p.w + x) * 4];
                    seen.insert(uint32_t(c[0]) | (uint32_t(c[1]) << 8) | (uint32_t(c[2]) << 16));
                }
        q.colours[i] = long(seen.size());
        const uint32_t side = uint32_t(TEXR[i].w) * 4;
        const bool box = xe[i] - xs[i] + 1 == side && y1 - y0 + 1 == side && q.drawn[i] == long(side) * long(side) && xs[i] % 4 == 0 && y0 % 4 == 0;
        ok = ok && box;
        ox[i] = int(xs[i] / 4) - TEXR[i].x0;
        oy[i] = int(y0 / 4) - TEXR[i].y0;
        q.r[i].x0 = int(xs[i] / 4);
        q.r[i].y0 = int(y0 / 4);
        printf("textured: square %d box x %u..%u y %u..%u (%ux%u of the 4x picture, %ld pixels drawn, %ld distinct colours); TEXR puts it at (%d, %d) pixels\n",
               i, xs[i], xe[i], y0, y1, xe[i] - xs[i] + 1, y1 - y0 + 1, q.drawn[i], q.colours[i], TEXR[i].x0, TEXR[i].y0);
    }
    q.ox = ox[0];
    q.oy = oy[0];
    q.ok = ok && ox[0] == ox[1] && oy[0] == oy[1];
    return q;
}

/* each 4x pixel two pixels inside the squares against the expected value of its sample, the sample at (X / 4 + delta, Y / 4 + delta) in pixels */
static TexStats vs_samples(const Picture &p4, const std::vector<uint32_t> &tex, bool model_bilinear, double delta, const std::vector<TexRect> &R)
{
    TexStats s;
    for (const TexRect &r : R)
        for (int Y = (r.y0 + 2) * 4; Y < (r.y0 + r.w - 2) * 4; Y++)
            for (int X = (r.x0 + 2) * 4; X < (r.x0 + r.w - 2) * 4; X++)
            {
                const double u = (X / 4.0 + delta - r.x0) * r.s, v = (Y / 4.0 + delta - r.y0) * r.s;
                int worst = 0;
                for (int c = 0; c < 3; c++)
                {
                    int d = expect_ch(tex, u, v, model_bilinear, c) - int(p4.px[(size_t(Y) * p4.w + size_t(X)) * 4 + size_t(c)]);
                    d = d < 0 ? -d : d;
                    worst = d > worst ? d : worst;
                }
                s.n++;
                s.over1 += worst > 1;
                s.largest = worst > s.largest ? worst : s.largest;
            }
    return s;
}

/* each 2x pixel against the mean of the expected values of the four samples of its quarter (the four pixels of its 2x2 block of the 4x picture) */
static TexStats vs_quarters(const Picture &p2, const std::vector<uint32_t> &tex, bool model_bilinear, double delta, const std::vector<TexRect> &R)
{
    TexStats s;
    for (const TexRect &r : R)
        for (int y = (r.y0 + 2) * 2; y < (r.y0 + r.w - 2) * 2; y++)
            for (int x = (r.x0 + 2) * 2; x < (r.x0 + r.w - 2) * 2; x++)
            {
                int worst = 0;
                for (int c = 0; c < 3; c++)
                {
                    int sum = 0;
                    for (int j = 0; j < 2; j++)
                        for (int i = 0; i < 2; i++)
                        {
                            const double u = ((2 * x + i) / 4.0 + delta - r.x0) * r.s, v = ((2 * y + j) / 4.0 + delta - r.y0) * r.s;
                            sum += expect_ch(tex, u, v, model_bilinear, c);
                        }
                    int d = sum - 4 * int(p2.px[(size_t(y) * p2.w + size_t(x)) * 4 + size_t(c)]);
                    d = d < 0 ? -d : d;
                    worst = d > worst ? d : worst;
                }
                s.n++;
                s.over1 += worst > 4;   /* a sum of four: over 1 of 255 a pixel */
                s.largest = worst > s.largest ? worst : s.largest;
            }
    return s;
}

/* the 2x picture against the 2x2 block means of the 4x picture, over the squares and their surroundings (the whole picture) */
static TexStats vs_blocks(const Picture &p2, const Picture &p4)
{
    TexStats s;
    for (uint32_t y = 0; y < p2.h; y++)
        for (uint32_t x = 0; x < p2.w; x++)
        {
            int worst = 0;
            for (int c = 0; c < 3; c++)
            {
                int sum = 0;
                for (int j = 0; j < 2; j++)
                    for (int i = 0; i < 2; i++)
                        sum += p4.px[(size_t(2 * y + uint32_t(j)) * p4.w + 2 * x + uint32_t(i)) * 4 + size_t(c)];
                int d = sum - 4 * int(p2.px[(size_t(y) * p2.w + x) * 4 + size_t(c)]);
                d = d < 0 ? -d : d;
                worst = d > worst ? d : worst;
            }
            s.n++;
            s.over1 += worst > 4;
            s.largest = worst > s.largest ? worst : s.largest;
        }
    return s;
}

/* a picture of the square drawn as bands; ((vertical ? column : row) of each 4x4 block that is lit) */
static void bands(Picture &p, bool vertical, int k, int bx, int by, int *residue, int *wrong)
{
    Gif g;
    setup(g);
    clear(g);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++)
        {
            int px = (R0 + i) * 16, py = (R0 + j) * 16;   /* the pixel's sample point, in sixteenths */
            if (vertical)
                rect16(g, px + k * 4 - 2, py - 2, px + k * 4 + 2, py + 14, 0xFFFFFFFFu);
            else
                rect16(g, px - 2, py + k * 4 - 2, px + 14, py + k * 4 + 2, 0xFFFFFFFFu);
        }
    g.send();
    CHECK(picture(p));
    /* which residue of the offset into its 4x4 block is lit, and how many lit pixels are outside "that residue, inside the square" */
    int cnt[4] = {0, 0, 0, 0};
    long lit = 0;
    for (uint32_t y = 0; y < p.h; y++)
        for (uint32_t x = 0; x < p.w; x++)
            if (p.lit(x, y))
            {
                lit++;
                int off = vertical ? (int(x) - bx) : (int(y) - by);
                cnt[((off % 4) + 4) % 4]++;
            }
    int best = 0;
    for (int i = 1; i < 4; i++)
        if (cnt[i] > cnt[best])
            best = i;
    *residue = best;
    long expect = long(N) * 4 * N * 4 / 4 * 1;   /* N x N blocks, 4 lit pixels each (one column or one row of 4) */
    *wrong = int(lit - cnt[best]) + int(expect > cnt[best] ? expect - cnt[best] : cnt[best] - expect);
    for (uint32_t y = 0; y < p.h; y++)
        for (uint32_t x = 0; x < p.w; x++)
            if (p.lit(x, y))
            {
                int dx = int(x) - bx, dy = int(y) - by;
                bool inside = dx >= 0 && dx < N * 4 && dy >= 0 && dy < N * 4;
                if (!inside)
                    (*wrong)++;
            }
}

int main()
{
    printf("SKIP: a release build has no MH2GS_SCANOUT\n");
    return 77;
}
