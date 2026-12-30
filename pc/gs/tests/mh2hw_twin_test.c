/* The CPU twin (mh2hw_twin.c), tested on streams made up here: a flat sprite over the frame (its picture and its FRAME hash) and a blend (the equation
 * and its rounding). No graphics card. Licence: GNU LGPL, version 3 or (at your option) any later version, as the twin it includes.
 *
 *   mh2hw_twin_test       the checks
 *   mh2hw_twin_test N     the same with the twin's control N (TWIN_CTL: 3 the blend rounds up, 5 every picture is marked, 6 a 16-bit palette's
 *                         colours are not widened, 7 an upload of 16-bit pixels has its bytes the other way round, 1 the palette's index order is not swapped,
 *                         2 the texture coordinate's snap has no epsilon, 8 two triangles that [PGS] joins are drawn one by one, 10 a line's parallelogram has no fold offsets, 4 the scan-out takes the left column alone, 13 the 4 MB block mask is kept):
 *                         a check must fail
 *   mh2hw_twin_test N 0 blit   only the blit case: the scan-out reads a made-up table of the card's blit (TWIN_BLIT; N 0, or 14: the texels swapped)
 *   mh2hw_twin_test N V   the same with a local memory of V MB (the 8 MB case: blocks of 16384 or more, N 0 or 13) */
#include "../mh2hw_twin.c"
#include <unistd.h>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

enum { PRIM = 0x00, RGBAQ = 0x01, XYZ2 = 0x05, XYOFFSET_1 = 0x18, PRMODECONT = 0x1A, SCISSOR_1 = 0x40, ALPHA_1 = 0x42, COLCLAMP = 0x46, TEST_1 = 0x47,
       FRAME_1 = 0x4C, ZBUF_1 = 0x4E };

static uint64_t pk[256];
static int npk;
static void ad(uint32_t reg, uint64_t data) { pk[npk++] = data; pk[npk++] = reg; }
static void send(void)
{
    uint64_t tag[2] = { (uint64_t)(npk / 2) | (1ull << 15) | (1ull << 60), 0xE };
    uint64_t buf[260];
    memcpy(buf, tag, 16);
    memcpy(buf + 2, pk, (size_t)npk * 8);
    mh2gs_gif(3, buf, (size_t)(npk + 2) * 8);
    npk = 0;
}

static const uint32_t OFS = 1728, OFSY = 1824;

static void setup(void)
{
    ad(FRAME_1, 0ull | (8ull << 16));
    ad(ZBUF_1, 140ull | (1ull << 32));
    ad(XYOFFSET_1, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 32));
    ad(SCISSOR_1, 0ull | (511ull << 16) | (0ull << 32) | (447ull << 48));
    ad(TEST_1, 0);
    ad(COLCLAMP, 1);
    ad(PRMODECONT, 1);
    ad(ALPHA_1, 0x44);   /* (Cs - Cd) * As + Cd */
    send();
}

/* a flat sprite over the whole frame, with or without the blend */
static void cover(uint32_t r, uint32_t g, uint32_t b, uint32_t a, int blend)
{
    ad(PRIM, 6 | (blend ? (1u << 6) : 0));
    ad(RGBAQ, r | ((uint64_t)g << 8) | ((uint64_t)b << 16) | ((uint64_t)a << 24) | (0x3F800000ull << 32));
    ad(XYZ2, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 16));
    ad(XYZ2, ((uint64_t)(512 + OFS) << 4) | ((uint64_t)(448 + OFSY) << 4 << 16));
    send();
}

static void display(void)
{
    mh2gs_priv_write(0x12000000, 0x7F27);
    mh2gs_priv_write(0x12000020, 1);
    mh2gs_priv_write(0x12000070, 0ull | (8ull << 9));
    mh2gs_priv_write(0x12000090, 0ull | (8ull << 9));
    mh2gs_priv_write(0x12000080, 636ull | (51ull << 12) | (4ull << 23) | (0x9FFull << 32) | (447ull << 44));
    mh2gs_priv_write(0x120000A0, 636ull | (50ull << 12) | (4ull << 23) | (0x9FFull << 32) | (447ull << 44));
}

static const uint8_t *picture(void)
{
    mh2gs_frame f;
    memset(&f, 0, sizeof(f));
    uint64_t id = mh2gs_vsync(0, 1);
    if (!id || !mh2gs_get_frame(id, &f) || f.width != 640 || f.height != 448)
        return NULL;
    return (const uint8_t *)f.pixels;
}

/* every pixel's red, green and blue are the given ones */
static int all_rgb(const uint8_t *p, uint32_t r, uint32_t g, uint32_t b)
{
    for (size_t i = 0; i < 640 * 448; i++)
        if (p[i * 4] != r || p[i * 4 + 1] != g || p[i * 4 + 2] != b)
            return 0;
    return 1;
}

/* a GIF packet of the image format (a made-up host to local transfer's data) */
static void image(const void *d, size_t bytes)
{
    uint64_t buf[2 + 256];
    buf[0] = (uint64_t)(bytes / 16) | (1ull << 15) | (2ull << 58);
    buf[1] = 0;
    memcpy(buf + 2, d, bytes);
    mh2gs_gif(3, buf, 16 + bytes);
}

/* a 16-bit palette (TEXA with AEM on): a 16 x 16 texture of the indexes 0 to 255 over a flat frame. Expected, as paraLLEl-GS makes it: entry i is read from
 * the 16 x 16 layout at x = i bits 0-2 and 4, y = i bits 3 and 5-7 (gs/shaders/clut_write.comp, CSM1), widened by 3 bits to 8 bits (shaders/utils.h,
 * unpack_color16), its alpha the entry's top bit's TA1 or TA0, and 0 for an entry of 0 under AEM (rgba16_to_rgba32). With upload set, the palette's 16 x 16
 * halfwords arrive as a PSMCT16 transfer ([GS]: row by row, a pixel a little-endian halfword) in place of being written into the twin's memory. */
static void pal16_case(int upload)
{
    enum { TBP = 12000, TEX0_1 = 0x06, TEX1_1 = 0x14, UV = 0x03, TEXA = 0x3B, BITBLTBUF = 0x50, TRXPOS = 0x51, TRXREG = 0x52, TRXDIR = 0x53 };
    const uint32_t CBP = upload ? 14000 : 13000, TA0 = 0x10, TA1 = 0x70;
    uint16_t pal[256], img[256];
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    for (uint32_t i = 0; i < 256; i++)
        pal[i] = (uint16_t)((i * 131u) ^ (i << 7) ^ ((i & 1) ? 0x8000u : 0));
    pal[0] = 0;
    for (uint32_t i = 0; i < 256; i++)
    {
        uint32_t x = (i & 7) | (((i >> 4) & 1) << 3), y = ((i >> 3) & 1) | ((i >> 5) << 1);
        if (upload)
            img[y * 16 + x] = pal[i];
        else
            *a16(CBP, 1, x, y, 0) = pal[i];
    }
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++)
            *a8(TBP, 1, x, y) = (uint8_t)(y * 16 + x);
    if (upload)
    {
        ad(BITBLTBUF, ((uint64_t)CBP << 32) | (1ull << 48) | (2ull << 56));
        ad(TRXPOS, 0);
        ad(TRXREG, 16 | (16ull << 32));
        ad(TRXDIR, 0);
        send();
        image(img, sizeof img);
    }
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEXA, TA0 | (1ull << 15) | ((uint64_t)TA1 << 32));
    ad(TEX0_1, (uint64_t)TBP | (1ull << 14) | (0x13ull << 20) | (4ull << 26) | (4ull << 30) | (1ull << 34) | (1ull << 35) | ((uint64_t)CBP << 37) |
               (2ull << 51) | (1ull << 61));
    ad(TEX1_1, 0);
    ad(PRIM, 6 | (1u << 4) | (1u << 8));
    ad(RGBAQ, 0x80808080ull | (0x3F800000ull << 32));
    ad(UV, 8 | (8ull << 16));
    ad(XYZ2, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 16));
    ad(UV, (16 * 16 + 8) | ((uint64_t)(16 * 16 + 8) << 16));
    ad(XYZ2, ((uint64_t)(16 + OFS) << 4) | ((uint64_t)(16 + OFSY) << 4 << 16));
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++)
        {
            uint32_t v = pal[y * 16 + x], al = v == 0 ? 0 : (v >> 15) ? TA1 : TA0;
            words[y * 512 + x] = ((v & 31) << 3) | (((v >> 5) & 31) << 3 << 8) | (((v >> 10) & 31) << 3 << 16) | (al << 24);
        }
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

/* a 32-bit palette: the 16 x 16 texture of the indexes 0 to 255 through a palette of 32-bit entries, entry i at the CSM1 layout's x = i bits 0-2 and 4,
 * y = i bits 3 and 5-7 (the same layout as the 16-bit palette's; [GS], gs/shaders/clut_write.comp). TWIN_CTL 1 (the order not swapped) must fail here. */
static void pal32_case(void)
{
    enum { TBP = 12000, CBP = 15000, TEX0_1 = 0x06, TEX1_1 = 0x14, UV = 0x03 };
    uint32_t pal[256];
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    for (uint32_t i = 0; i < 256; i++)
    {
        pal[i] = (i * 0x01030507u) ^ 0x80000000u ^ (i << 11);
        *a32(CBP, 1, (i & 7) | (((i >> 4) & 1) << 3), ((i >> 3) & 1) | ((i >> 5) << 1)) = pal[i];
    }
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++)
            *a8(TBP, 1, x, y) = (uint8_t)(y * 16 + x);
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEX0_1, (uint64_t)TBP | (1ull << 14) | (0x13ull << 20) | (4ull << 26) | (4ull << 30) | (1ull << 34) | (1ull << 35) | ((uint64_t)CBP << 37) | (1ull << 61));
    ad(TEX1_1, 0);
    ad(PRIM, 6 | (1u << 4) | (1u << 8));
    ad(RGBAQ, 0x80808080ull | (0x3F800000ull << 32));
    ad(UV, 8 | (8ull << 16));
    ad(XYZ2, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 16));
    ad(UV, (16 * 16 + 8) | ((uint64_t)(16 * 16 + 8) << 16));
    ad(XYZ2, ((uint64_t)(16 + OFS) << 4) | ((uint64_t)(16 + OFSY) << 4 << 16));
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++)
            words[y * 512 + x] = pal[y * 16 + x];
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

/* the texture coordinate's snap ([PGS] shaders/ubershader.comp: floor(uv * 16 + 1/64)): a sprite 7 pixels wide over a 64 x 1 texture, its UV from 8/16 to
 * 64/16 texels, nearest. Pixel i takes the texel floor((8 + i * 56 / 7) / 16) in exact arithmetic; the float evaluation of the line lands just below the integer
 * at pixel 1 (and others), which the epsilon lifts. TWIN_CTL 2 (no epsilon) must fail here. */
static void snap_case(void)
{
    enum { TBP = 12200, TEX0_1 = 0x06, TEX1_1 = 0x14, UV = 0x03, W = 7, U0 = 8, U1 = 64 };
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    uint32_t tex[64];
    for (uint32_t x = 0; x < 64; x++)
    {
        tex[x] = 0x80000000u | (x * 4) | ((x * 3) << 8) | ((x * 2) << 16);
        *a32(TBP, 1, x, 0) = tex[x];
    }
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEX0_1, (uint64_t)TBP | (1ull << 14) | (6ull << 26) | (0ull << 30) | (1ull << 34) | (1ull << 35));
    ad(TEX1_1, 0);
    ad(PRIM, 6 | (1u << 4) | (1u << 8));
    ad(RGBAQ, 0x80808080ull | (0x3F800000ull << 32));
    ad(UV, U0 | (8ull << 16));
    ad(XYZ2, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 16));
    ad(UV, U1 | (24ull << 16));
    ad(XYZ2, ((uint64_t)(W + OFS) << 4) | ((uint64_t)(1 + OFSY) << 4 << 16));
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (uint32_t i = 0; i < W; i++)
        words[i] = tex[((U0 * W + i * (U1 - U0)) / W) >> 4];
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

/* the scan-out stretches 512 columns to 640 with a linear filter ([PGS] gs_renderer.cpp, vsync: blit_circuit with LinearClamp): a frame of a black left half
 * and a grey right half has, in the picture, a column that is neither (the mix of its two neighbours). TWIN_CTL 4 (the left column alone) must fail here. */
static void scan_case(void)
{
    uint32_t pass = 0;
    for (uint32_t k = 0; k < 2; k++)
    {
        ad(PRIM, 6);
        ad(RGBAQ, (k ? 200u : 0u) | ((k ? 200u : 0u) << 8) | ((k ? 200u : 0u) << 16) | (0x80u << 24) | (0x3F800000ull << 32));
        ad(XYZ2, ((uint64_t)((k ? 256 : 0) + OFS) << 4) | ((uint64_t)OFSY << 4 << 16));
        ad(XYZ2, ((uint64_t)((k ? 512 : 256) + OFS) << 4) | ((uint64_t)(448 + OFSY) << 4 << 16));
        send();
    }
    const uint8_t *p = picture();
    CHECK(p != NULL);
    if (p)
        for (uint32_t x = 0; x < 640; x++)
            if (p[(100 * 640 + x) * 4] > 0 && p[(100 * 640 + x) * 4] < 200)
                pass++;
    CHECK(pass >= 1);
}

/* [CARD] the scan-out reads the card's blit table (TWIN_BLIT): a made-up table (a result for each phase, left texel and right texel, not symmetric in the two
 * texels) and a frame whose 512 columns are 512 different colours; every channel of the picture is the table's cell for its column's phase (x % 5) and its two
 * texels (the left is floor(((2x + 1) * 512 - 640) / 1280), clamped, the right the next). Run as "mh2hw_twin_test N 0 blit"; TWIN_CTL 14 (the texels swapped)
 * must fail here. */
static char blit_dir[64];
static uint16_t blit_cell(uint32_t p, uint32_t a, uint32_t b) { return (uint16_t)((a * 7 + b * 13 + p * 29 + (a ^ b)) & 255); }
static void blit_make(void)
{
    strcpy(blit_dir, "/tmp/twin_blit_XXXXXX");
    if (!mkdtemp(blit_dir))
    {
        printf("FAIL: no temporary folder\n");
        exit(1);
    }
    char path[128];
    snprintf(path, sizeof(path), "%s/blit.bin", blit_dir);
    FILE *f = fopen(path, "wb");
    if (!f)
    {
        printf("FAIL: no table file\n");
        exit(1);
    }
    for (uint32_t p = 0; p < 5; p++)
        for (uint32_t a = 0; a < 256; a++)
            for (uint32_t b = 0; b < 256; b++)
            {
                uint16_t v = blit_cell(p, a, b);
                fputc(v & 255, f);
                fputc(v >> 8, f);
            }
    fclose(f);
    setenv("TWIN_BLIT", blit_dir, 1);
}
static void blit_clean(void)
{
    char path[128];
    snprintf(path, sizeof(path), "%s/blit.bin", blit_dir);
    remove(path);
    rmdir(blit_dir);
}
static uint32_t blit_col(uint32_t x) { return ((x * 37 + 11) & 255) | (((x * 53 + 7) & 255) << 8) | (((x * 29 + 3) & 255) << 16) | (0x80u << 24); }
static void blit_case(void)
{
    for (uint32_t x = 0; x < 512; x++)
    {
        ad(PRIM, 6);
        ad(RGBAQ, (uint64_t)blit_col(x) | (0x3F800000ull << 32));
        ad(XYZ2, ((uint64_t)(x + OFS) << 4) | ((uint64_t)OFSY << 4 << 16));
        ad(XYZ2, ((uint64_t)(x + 1 + OFS) << 4) | ((uint64_t)(448 + OFSY) << 4 << 16));
        if (npk >= 240)
            send();
    }
    if (npk)
        send();
    const uint8_t *p = picture();
    CHECK(p != NULL);
    uint32_t bad = 0, mixed = 0;
    if (p)
        for (uint32_t y = 0; y < 448; y += 111)
            for (uint32_t x = 0; x < 640; x++)
            {
                int32_t num = (int32_t)((2 * x + 1) * 512) - 640, den = 1280;
                int32_t i0 = num >= 0 ? num / den : -1, i1 = i0 + 1;
                if (i0 < 0)
                    i0 = 0;
                if (i1 > 511)
                    i1 = 511;
                uint32_t a = blit_col((uint32_t)i0), b = blit_col((uint32_t)i1);
                for (int k = 0; k < 4; k++)
                {
                    uint32_t ca = (a >> (8 * k)) & 255, cb = (b >> (8 * k)) & 255, want = blit_cell(x % 5, ca, cb);
                    if (p[(y * 640 + x) * 4 + k] != want)
                        bad++;
                    if (want != ca && want != cb)
                        mixed++;
                }
            }
    CHECK(bad == 0);
    CHECK(mixed > 1000);   /* the table's cells are not the texels themselves: the check can fail */
}

/* lines, as paraLLEl-GS rasterises them, each with the pixels it covers worked from the library's source (gs_interface.cpp 2689 to 2737, gs/shaders/triangle_setup.comp
 * 150 to 345 and 620 to 623, intersect.h 83 to 103 and 134 to 160; the older vertex first, in sixteenths of a pixel; the expected pixels are the library's):
 *  A  (10, 30) to (20, 30), the older vertex on the left: the vertices come out as a = (160, 489), b = (320, 489), c = (160, 472), d = (320, 472); the fold's offsets are 1
 *     (b) and 2 (c); the setup's box of the four corners is x 10 to 19 and y 30 (lowest + 15 and highest - 1 in whole pixels), so the pixels of row 30 from 10 to 19 are
 *     covered and the end pixel 20 is not, though the vertex box (a pixel wider each way) holds it and its fold test is exactly 0. TWIN_CTL 16 (the vertex box alone)
 *     draws pixel 20 and must fail here.
 *  B  the same line, the older vertex on the right: one sixteenth of shift (the coordinates sit on the grid and the line runs to the left), the pixels 11 to 20 of row 30.
 *  C  (10, 30) to (10, 40): the vertical line, vertex-major, the pixels 30 to 39 of column 10.
 *  D  (10, 29) to (14, 25), a diagonal of one pixel's width: four pixels; its fold needs the offsets, so TWIN_CTL 10 (none) loses the pixel (10, 29) and must fail here.
 *  E  (10, 30) to (15, 35), at 45 degrees: five pixels on the diagonal. */
typedef struct { int ox, oy, nx, ny, n; int px[12][2]; } LineCase;
static void line_run(const LineCase *lc)
{
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(PRIM, 1);
    ad(RGBAQ, 0x80C0C0C0ull | (0x3F800000ull << 32));
    ad(XYZ2, ((uint64_t)(lc->ox + (OFS << 4))) | ((uint64_t)(lc->oy + (OFSY << 4)) << 16));
    ad(XYZ2, ((uint64_t)(lc->nx + (OFS << 4))) | ((uint64_t)(lc->ny + (OFSY << 4)) << 16));
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (int i = 0; i < lc->n; i++)
        words[lc->px[i][1] * 512 + lc->px[i][0]] = 0x80C0C0C0u;
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

static void line_case(void)
{
    static const LineCase cases[] = {
        { 160, 480, 320, 480, 10, { { 10, 30 }, { 11, 30 }, { 12, 30 }, { 13, 30 }, { 14, 30 }, { 15, 30 }, { 16, 30 }, { 17, 30 }, { 18, 30 }, { 19, 30 } } },   /* A */
        { 320, 480, 160, 480, 10, { { 11, 30 }, { 12, 30 }, { 13, 30 }, { 14, 30 }, { 15, 30 }, { 16, 30 }, { 17, 30 }, { 18, 30 }, { 19, 30 }, { 20, 30 } } },   /* B */
        { 160, 480, 160, 640, 10, { { 10, 30 }, { 10, 31 }, { 10, 32 }, { 10, 33 }, { 10, 34 }, { 10, 35 }, { 10, 36 }, { 10, 37 }, { 10, 38 }, { 10, 39 } } },   /* C */
        { 160, 464, 224, 400, 4, { { 13, 26 }, { 12, 27 }, { 11, 28 }, { 10, 29 } } },   /* D */
        { 160, 480, 240, 560, 5, { { 10, 30 }, { 11, 31 }, { 12, 32 }, { 13, 33 }, { 14, 34 } } },   /* E */
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        line_run(&cases[i]);
}

/* the chops of S, T and Q ([PGS] gs/shaders/triangle_setup.comp 408 to 457, worked by hand): a triangle of three vertices with the same S, T and Q, over a 256 x 1 texture of
 * different texels, nearest; every pixel it covers takes the texel floor((S / Q * 256 * 16 + 1/64) / 16) (the snap of snap_case) with S, T and Q as the setup leaves them.
 *  Q: S = 0.5, Q = 0x3F8000FF (1 + 255 ulps, 1.0000304): its 8 low mantissa bits are dropped, Q is 1.0 and the texel is floor(128 + 1/1024) = 128; with Q whole the
 *     division gives 127.9961 and the texel 127.
 *  S: S = 0x3F00FFFF (0.50390625 less one ulp), Q = 1.0: S's exponent is 126 and Q's 127, so 9 + 127 - 126 = 10 low mantissa bits are dropped, S is 0x3F00FC00
 *     = 0.5039063 - 2^-14 and the texel is floor(128.984 + 1/1024) = 128; with S whole it is 128.99998 and the texel 129.
 * TWIN_CTL 9 (no chops) must fail here. The triangle is (0.25, 0.25), (16.25, 0.25), (0.25, 16.25), so no pixel centre is on an edge: it covers the pixels with x and y
 * from 1 and x + y up to 16. */
static void chop_run(uint32_t sbits, uint32_t qbits, uint32_t want)
{
    enum { TBP = 12400, TEX0_1 = 0x06, TEX1_1 = 0x14, ST = 0x02 };
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    uint32_t tex[256];
    for (uint32_t x = 0; x < 256; x++)
    {
        tex[x] = 0x80000000u | x | ((255 - x) << 8) | (((x * 7) & 255) << 16);
        *a32(TBP, 4, x, 0) = tex[x];
    }
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEX0_1, (uint64_t)TBP | (4ull << 14) | (8ull << 26) | (0ull << 30) | (1ull << 34) | (1ull << 35));
    ad(TEX1_1, 0);
    ad(PRIM, 3 | (1u << 4));
    static const int vx[3] = { 4, 260, 4 }, vy[3] = { 4, 4, 260 };
    for (int i = 0; i < 3; i++)
    {
        ad(RGBAQ, 0x80808080ull | ((uint64_t)qbits << 32));
        ad(ST, (uint64_t)sbits);
        ad(XYZ2, ((uint64_t)(vx[i] + (OFS << 4))) | ((uint64_t)(vy[i] + (OFSY << 4)) << 16));
    }
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (uint32_t y = 1; y <= 15; y++)
        for (uint32_t x = 1; x + y <= 16; x++)
            words[y * 512 + x] = tex[want];
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

static void chop_case(void)
{
    chop_run(0x3F000000u, 0x3F8000FFu, 128);   /* Q's low bits */
    chop_run(0x3F00FFFFu, 0x3F800000u, 128);   /* S's low bits */
}

/* the joined pairs ([PGS] gs_util.cpp 237 and 310, gs_interface.cpp 2766 to 2790, triangle_setup.comp 548 to 590, worked by hand): two triangles of one rectangle, the
 * second the other half, are one parallelogram when no state register changed between them and the corners and attributes match; the first's corners are drawn, the second
 * is not. The pixels are the two triangles' (searched over 46,000 pairs: no difference), the interpolation is not: a texture sampled nearest, from uv that follow the
 * positions one to one, over an area (the parallelogram's, in sixteenths squared) that is not a power of two, with the top left corner's x off a whole pixel (the uv grow
 * with x and not with y), loses 1/32 of a pixel in x: a sample on a texel's edge takes the texel before. The rectangle's pixels are x from 11 to 44 and y from 5 to 24 (left
 * 10.5, right 44.5, top 5, bottom 25), the pixel X showing texel X, or X - 1 when joined. Cases: joined; joined with a power of two for the area (no shift); a register
 * rewritten between the two (ALPHA, another value: not joined); the second triangle's corner one sixteenth off (no right angle: not joined); the second triangle at another Z
 * (not joined); a flat colour (the same either way). TWIN_CTL 8 (each triangle alone) must fail at the first. */
typedef struct { int x1, y1, d2x, z2, alpha, flat, shift; } JoinCase;
static void join_run(const JoinCase *jc)
{
    enum { TBP = 12400, TEX0_1 = 0x06, TEX1_1 = 0x14, UV = 0x03, ST = 0x02 };
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    uint32_t tex[256];
    const int x0 = 168, y0 = 80;
    for (uint32_t x = 0; x < 256; x++)
    {
        tex[x] = 0x80000000u | x | ((255 - x) << 8) | (((x * 7) & 255) << 16);
        *a32(TBP, 4, x, 0) = tex[x];
    }
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEX0_1, (uint64_t)TBP | (4ull << 14) | (8ull << 26) | (0ull << 30) | (1ull << 34) | (1ull << 35));
    ad(TEX1_1, 0);
    ad(PRIM, 3 | (jc->flat ? 0 : (1u << 4) | (1u << 8)));
    ad(RGBAQ, (jc->flat ? 0x80C08040ull : 0x80808080ull) | (0x3F800000ull << 32));
    const int vx[6] = { x0, jc->x1, x0, jc->x1 + jc->d2x, jc->x1, x0 }, vy[6] = { y0, y0, jc->y1, jc->y1, y0, jc->y1 };
    for (int i = 0; i < 6; i++)
    {
        if (i == 3 && jc->alpha)
            ad(ALPHA_1, 0x48);
        ad(UV, (uint64_t)vx[i] | ((uint64_t)vy[i] << 16));
        ad(XYZ2, ((uint64_t)(vx[i] + (OFS << 4))) | ((uint64_t)(vy[i] + (OFSY << 4)) << 16) | ((uint64_t)(i >= 3 ? jc->z2 : 0) << 32));
    }
    send();
    ad(ALPHA_1, 0x44);
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (int y = (y0 + 15) >> 4; y <= (jc->y1 - 1) >> 4; y++)
        for (int x = (x0 + 15) >> 4; x <= (jc->x1 - 1) >> 4; x++)
            words[y * 512 + x] = jc->flat ? 0x80C08040u : tex[x + jc->shift];
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

static void join_case(void)
{
    static const JoinCase cases[] = {
        { 712, 400, 0, 0, 0, 0, -1 },   /* joined, 544 x 320 sixteenths: the area is not a power of two */
        { 680, 336, 0, 0, 0, 0, 0 },    /* joined, 512 x 256: a power of two, no rounding */
        { 712, 400, 0, 0, 1, 0, 0 },    /* ALPHA rewritten between the triangles: not joined */
        { 712, 400, 1, 0, 0, 0, 0 },    /* the second triangle's corner one sixteenth off: not joined */
        { 712, 400, 0, 1, 0, 0, 0 },    /* the second triangle at another Z: not joined */
        { 712, 400, 0, 0, 0, 1, 0 },    /* a flat colour: the same */
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        join_run(&cases[i]);
}

/* a host to local transfer of w x h pixels of format psm to the block pointer dbp (16 bits), its data in the GIF's image format */
static void upload(uint32_t dbp, uint32_t psm, uint32_t w, uint32_t h, const void *d, size_t bytes)
{
    ad(0x50, ((uint64_t)dbp << 32) | (1ull << 48) | ((uint64_t)psm << 56));
    ad(0x51, 0);
    ad(0x52, w | ((uint64_t)h << 32));
    ad(0x53, 0);
    send();
    image(d, bytes);
}

/* a local memory of 8 MB and blocks of 16384 or more: a 16 x 16 texture of 8-bit indexes and its 32-bit palette uploaded to block 16384 + 11000 and 16384 + 12000
 * (BITBLTBUF's 16-bit pointers), a decoy of other contents uploaded to blocks 11000 and 12000, then a sprite drawn with TEX0 14-bit fields 11000 and 12000 and TEX1's
 * banks 1 and 1 (bits 48 and 52: [PGS] gs/gs_registers.hpp, tex_tbp0 and tex_cbp). The sprite must show the real contents. With the 4 MB mask kept (TWIN_CTL 13)
 * the real blocks alias the decoy's and the sprite shows the decoy. */
static void bank_case(void)
{
    enum { TEX0_1 = 0x06, TEX1_1 = 0x14, UV = 0x03 };
    uint32_t pal[256], dpal[256], idx[64], didx[64], img[256], dimg[256];
    static uint32_t words[512 * 448];
    uint64_t h = 0;
    for (uint32_t i = 0; i < 256; i++)
    {
        pal[i] = (i * 0x01030507u) ^ 0x80000000u ^ (i << 11);
        dpal[i] = ~pal[i];
        uint32_t x = (i & 7) | (((i >> 4) & 1) << 3), y = ((i >> 3) & 1) | ((i >> 5) << 1);
        img[y * 16 + x] = pal[i];
        dimg[y * 16 + x] = dpal[i];
    }
    uint8_t tx[256], dtx[256];
    for (uint32_t i = 0; i < 256; i++)
    {
        tx[i] = (uint8_t)i;
        dtx[i] = (uint8_t)(255 - i);
    }
    (void)idx; (void)didx;
    upload(16384 + 11000, 0x13, 16, 16, tx, 256);
    upload(16384 + 12000, 0, 16, 16, img, 1024);
    upload(11000, 0x13, 16, 16, dtx, 256);
    upload(12000, 0, 16, 16, dimg, 1024);
    cover(0x10, 0x20, 0x30, 0x80, 0);
    ad(TEX1_1, (1ull << 48) | (1ull << 52));
    ad(TEX0_1, 11000ull | (1ull << 14) | (0x13ull << 20) | (4ull << 26) | (4ull << 30) | (1ull << 34) | (1ull << 35) | (12000ull << 37) | (1ull << 61));
    ad(PRIM, 6 | (1u << 4) | (1u << 8));
    ad(RGBAQ, 0x80808080ull | (0x3F800000ull << 32));
    ad(UV, 8 | (8ull << 16));
    ad(XYZ2, ((uint64_t)OFS << 4) | ((uint64_t)OFSY << 4 << 16));
    ad(UV, (16 * 16 + 8) | ((uint64_t)(16 * 16 + 8) << 16));
    ad(XYZ2, ((uint64_t)(16 + OFS) << 4) | ((uint64_t)(16 + OFSY) << 4 << 16));
    send();
    CHECK(picture() != NULL);
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80302010u;
    for (uint32_t y = 0; y < 16; y++)
        for (uint32_t x = 0; x < 16; x++)
            words[y * 512 + x] = pal[y * 16 + x];
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
}

int main(int argc, char **argv)
{
    if (argc > 1)
        setenv("TWIN_CTL", argv[1], 1);
    mh2gs_config cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.abi_version = MH2GS_ABI_VERSION;
    cfg.super_sampling = 1;
    cfg.vram_mb = argc > 2 ? (uint32_t)atoi(argv[2]) : 0;
    int blit = argc > 3 && !strcmp(argv[3], "blit");
    if (blit)
        blit_make();
    CHECK(mh2gs_init(&cfg) == 0);
    display();
    setup();
    if (blit)
    {
        blit_case();
        blit_clean();
        printf(failures ? "twin blit: %d failure(s)\n" : "twin blit: all checks passed\n", failures);
        return failures ? 1 : 0;
    }
    mh2gs_hash_frame(1);

    /* a flat sprite: the picture is that colour everywhere, alike at its first and its second pixel, and the frame's hash is that of its words */
    cover(0x40, 0x80, 0xC0, 0x80, 0);
    const uint8_t *p = picture();
    CHECK(p != NULL);
    if (p)
    {
        CHECK(all_rgb(p, 0x40, 0x80, 0xC0));
        CHECK(p[3] == p[7]);   /* the alpha of the first pixel is the second's (a marked picture breaks it) */
    }
    uint64_t h = 0;
    static uint32_t words[512 * 448];
    for (size_t i = 0; i < 512 * 448; i++)
        words[i] = 0x80C08040u;
    CHECK(mh2gs_frame_hash(&h) == 1);
    CHECK(h == mh2gs_frame_hash_rows(words, 512, 448));
    words[300 * 512 + 100] ^= 1;
    CHECK(h != mh2gs_frame_hash_rows(words, 512, 448));   /* one word changed, another hash */

    /* a blend: Cs = 201 with As = 65 over Cd = 100 is ((201 - 100) * 65 >> 7) + 100 = 151 (rounding up would give 152) */
    cover(100, 100, 100, 0x80, 0);
    cover(201, 201, 201, 65, 1);
    p = picture();
    CHECK(p != NULL);
    if (p)
        CHECK(all_rgb(p, 151, 151, 151));

    pal16_case(0);   /* the palette written into the twin's memory by the test */
    pal16_case(1);   /* the palette uploaded as PSMCT16 through the GIF's image format */
    pal32_case();    /* a palette of 32-bit entries: the layout's index order */
    snap_case();     /* the texture coordinate's snap */
    scan_case();     /* the scan-out's mix of neighbouring columns */
    line_case();     /* a line: the library's parallelogram of one pixel */
    chop_case();     /* S, T and Q chopped by the setup */
    join_case();     /* two triangles joined into a parallelogram */
    if (cfg.vram_mb >= 8)
        bank_case();   /* blocks of 16384 or more */

    /* the display off: no frame hash */
    mh2gs_priv_write(0x12000000, 0);
    mh2gs_vsync(0, 1);
    CHECK(mh2gs_frame_hash(&h) == 0);

    printf(failures ? "twin: %d failure(s)\n" : "twin: all checks passed\n", failures);
    return failures ? 1 : 0;
}
