/* The GS stream turned into draws for a graphics card's own rasteriser: the decoder of the new renderer (mh2hw.cpp) and of its
 * prototype. Part of the port (CC0 1.0).
 *
 * What the game asks of the GS is a small closed set (plan 18, 2.1: two frames and one depth buffer that never move, never read back as a texture, four
 * blends, three alpha tests, palettised textures without mip levels, repeat on both axes), and this decoder takes that set and counts what lies outside it
 * (Unsup). It keeps a copy of the texture memory on the processor, fed by the uploads, and gives each distinct texture (its texels with its palette) a
 * number the first time it is drawn; the renderer makes one image of each and never changes it, so a texture address that the game fills again in the middle
 * of a frame needs no care on the card.
 *
 * GS behaviour is from its public description: register layouts, the GIF's formats, the page and block order, CSM1 palettes. Inside a block the copy keeps
 * its own row order, which is enough while no texture is read in another format than it was uploaded in (the census: never).
 */
#ifndef MH2HW_STREAM_HPP
#define MH2HW_STREAM_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "../gs/mh2gs_block.hpp"

namespace mh2hw
{
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

enum { REC_GIF = 1, REC_PRIV = 2, REC_VSYNC = 3 };   /* the ring's record types (pc/ipc/mh2ipc.h) */

struct Vtx { u16 x, y; u32 z, rgba; float s, t, q; u32 fog; };                        /* a triangle's vertex: 28 bytes */
struct Spr { u16 x0, y0, x1, y1; u32 z, rgba; float u0, v0, u1, v1; u32 fog; };       /* a sprite, one record an instance: 36 bytes; u, v in texels */

/* Cs; (Cs-Cd)F+Cd; CsF+Cd; (Cd-Cs)F; CsF; Cd-CsF: the card's own blender does these. B_READ: any other of the GS's (State::eq), in whole numbers over a copy of the frame */
enum Blend { B_OPAQUE, B_OVER, B_ADD, B_REVSUB, B_SRC, B_SUB, B_READ };
static const u32 EQ_USUAL = 0x80000000u;             /* the shader's word alone (gs.frag): the texture is a pack's in BC7, with 255 for a solid texel, not the GS's 128 */
enum { EQ_WRAPS = 0x100, EQ_BY_SIGN = 0x200 };      /* State::eq beside the ALPHA register's low byte: COLCLAMP off, a sum keeps its low 8 bits; PABE, a pixel whose alpha is under 128 is not blended */
enum ATest { A_NONE, A_GREATER, A_NOTEQUAL, A_GEQUAL };

struct State
{
    u8 sprite, tex, tcc, fog, lin;   /* tex: 0 none, 1 modulate, 2 decal */
    u8 blend, cfix, atst, aref, fix;
    u8 ztst, zwrite, cwrite, target; /* ztst: 1 always, 2 greater or equal, 3 greater */
    u8 dark;                         /* the blend's Cs is nought, whatever the pixel's colour */
    u16 eq;                          /* B_READ */
    u16 ofx, ofy;
    u16 sx0, sy0, sx1, sy1;
    u32 fogcol;
    int32_t texid;
    bool operator==(const State &o) const { return memcmp(this, &o, sizeof(State)) == 0; }
};
/* The frame in tiles of 16 pixels, a bit each: what a draw may touch. */
struct Tiles
{
    enum { W = 32, H = 28 };
    u32 row[H] = {};
    bool any() const { u32 v = 0; for (u32 r : row) v |= r; return v != 0; }
};

/* The draws of one state, in the game's order. Where they are laid over the frame by their alpha (B_OVER), a run of primitives whose every pixel has the whole alpha, 128, is
 * a draw of its own (whole): it needs nothing of the frame. */
struct Draw
{
    State st;
    u32 first, count;
    bool whole = false;
    int32_t tiles = -1;                                /* for a draw that adds to the frame, takes from it or is laid over it and is not whole: its number in Decoder::tiles */
    float area = 0;                                    /* of the boxes of its primitives, in pixels, no more than the frame each */
    u16 x0 = 0xFFFF, y0 = 0xFFFF, x1 = 0, y1 = 0;      /* the box of its corners, in sixteenths */
    u8 a0 = 255, a1 = 0;                               /* the least and the most alpha of its corners */
};

struct TexInfo
{
    u32 w, h;
    u64 key;
    u8 a0 = 0, a1 = 255;        /* the least and the most alpha of its texels */
    std::vector<u32> part;      /* where only some of it has the alpha 128: over squares of 8 texels, how many squares left of and above a corner hold another alpha */
    /* whether every texel from (x0, y0) to (x1, y1), both ends taken, has the alpha 128; it repeats on both sides */
    bool whole(int x0, int y0, int x1, int y1) const
    {
        if (a0 == 128 && a1 == 128)
            return true;
        if (part.empty())
            return false;
        int xs[2][2], ys[2][2];
        const int nx = turn(x0, x1, int(w), xs), ny = turn(y0, y1, int(h), ys), row = int((w + 7) / 8) + 1;
        for (int i = 0; i < nx; i++)
            for (int k = 0; k < ny; k++)
            {
                const int l = xs[i][0] >> 3, r_ = (xs[i][1] >> 3) + 1, t = ys[k][0] >> 3, b = (ys[k][1] >> 3) + 1;
                if (part[size_t(b * row + r_)] - part[size_t(t * row + r_)] - part[size_t(b * row + l)] + part[size_t(t * row + l)])
                    return false;
            }
        return true;
    }
    static int turn(int a, int b, int n, int out[2][2])
    {
        if (b - a >= n - 1)
        {
            out[0][0] = 0;
            out[0][1] = n - 1;
            return 1;
        }
        a &= n - 1;
        b &= n - 1;
        out[0][0] = a;
        out[0][1] = b;
        if (a <= b)
            return 1;
        out[0][1] = n - 1;
        out[1][0] = 0;
        out[1][1] = b;
        return 2;
    }
    void look(const u32 *t)     /* its texels as they are made */
    {
        u32 lo = 255, hi = 0;
        for (size_t i = 0; i < size_t(w) * h; i++)
        {
            lo = std::min(lo, t[i] >> 24);
            hi = std::max(hi, t[i] >> 24);
        }
        a0 = u8(lo);
        a1 = u8(hi);
        if (lo > 128 || hi < 128 || lo == hi)
            return;
        const u32 cw = (w + 7) / 8, ch = (h + 7) / 8;
        std::vector<u8> bad(size_t(cw) * ch);
        for (u32 y = 0; y < h; y++)
            for (u32 x = 0; x < w; x++)
                bad[size_t(y >> 3) * cw + (x >> 3)] |= t[size_t(y) * w + x] >> 24 != 128;
        part.assign(size_t(cw + 1) * (ch + 1), 0);
        for (u32 y = 0; y < ch; y++)
            for (u32 x = 0; x < cw; x++)
                part[size_t(y + 1) * (cw + 1) + x + 1] = part[size_t(y) * (cw + 1) + x + 1] + part[size_t(y + 1) * (cw + 1) + x] - part[size_t(y) * (cw + 1) + x] + bad[size_t(y) * cw + x];
        if (part.back() == cw * ch)
            part.clear();
    }
};

/* The textures by number. One reading makes a new one (under Decoder::makes) while others look at those that are there: none is moved once it is in. */
class TexList
{
    enum { PART = 1024, PARTS = 1024 };
    std::unique_ptr<std::unique_ptr<TexInfo[]>[]> part{new std::unique_ptr<TexInfo[]>[PARTS]};
    std::atomic<size_t> n{0};
public:
    size_t size() const { return n.load(std::memory_order_acquire); }
    TexInfo &operator[](size_t i) { return part[i / PART][i % PART]; }
    const TexInfo &operator[](size_t i) const { return part[i / PART][i % PART]; }
    bool full() const { return size() >= size_t(PART) * PARTS; }
    TexInfo &next()                  /* the place of a new one, which counts from add() on */
    {
        const size_t i = size();
        if (!part[i / PART])
            part[i / PART].reset(new TexInfo[PART]);
        return (*this)[i] = TexInfo();
    }
    void add() { n.store(size() + 1, std::memory_order_release); }
    void clear() { n.store(0, std::memory_order_release); }
};

enum Unsup { U_FBP, U_ZBP, U_BLEND, U_ATEST, U_CLAMP, U_MXL, U_TEXPSM, U_CPSM, U_UPPSM, U_TFX, U_CTX2, U_AA1, U_DATE, U_POINT, U_ALPHA_OVER, U_FULL, U_FRAMEUP, U_READ, U_DEPTH, U_COUNT };
static const char *const unsup_name[U_COUNT] = {"frame-pointer", "depth-pointer", "blend", "alpha-test", "clamp", "mip", "texture-format", "palette-format",
                                                "upload-format", "texture-function", "context-2", "AA1", "dest-alpha-test", "point", "alpha-above-128", "buffer-full", "upload-into-a-frame", "read-of-memory", "slope-in-the-highest-depths"};
static const u32 Z_TOP = 0x7F0000;      /* the depths from here on are kept 65536 to one (tri.vert): for flat surfaces alone */

static const u8 blk32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23}, {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}};
static const u8 blk4[8][4] = {{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15}, {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}};

static inline u64 rd64(const u8 *p) { u64 v; memcpy(&v, p, 8); return v; }
static inline float asf(u32 v) { float f; memcpy(&f, &v, 4); return f; }

/* A quick 64-bit content hash (multiply and fold); only equality within a session matters. */
static inline u64 hash64(const void *data, size_t n, u64 h)
{
    const u8 *p = static_cast<const u8 *>(data);
    h ^= n * 0x9E3779B97F4A7C15ull;
    for (; n >= 16; n -= 16, p += 16)
    {
        unsigned __int128 m = (unsigned __int128)(rd64(p) ^ 0xA0761D6478BD642Full ^ h) * (rd64(p + 8) ^ 0xE7037ED1A0B428DBull);
        h = u64(m) ^ u64(m >> 64);
    }
    for (; n >= 4; n -= 4, p += 4)
    {
        u32 v;
        memcpy(&v, p, 4);
        h = (h ^ v) * 0x9FB21C651E98DF25ull;
        h ^= h >> 32;
    }
    return h;
}

/* A pixel format's block: width and height in pixels (every block is 256 bytes), and the block's number in its page. */
struct Fmt { u32 bw, bh, pw, ph, bits; };
static inline bool fmt_of(u32 psm, Fmt &f)
{
    switch (psm)
    {
    case 0x00: case 0x01: f = {8, 8, 64, 32, 32}; return true;
    case 0x02: case 0x0A: f = {16, 8, 64, 64, 16}; return true;
    case 0x13: f = {16, 16, 128, 64, 8}; return true;
    case 0x14: f = {32, 16, 128, 128, 4}; return true;
    default: return false;
    }
}
static inline u32 block_in_page(u32 psm, u32 bx, u32 by)   /* the block's column and row in its page */
{
    if (psm == 0x14 || psm == 0x02)
        return blk4[by & 7][bx & 3];
    if (psm == 0x0A)
        return (by & 1) | ((bx & 1) << 1) | (by & 4) | ((by & 2) << 2) | ((bx & 2) << 3);
    return blk32[by & 3][bx & 7];
}
/* The block of pixel (x, y): bp and the buffer's width bw in 64 pixels. */
static inline u32 block_of(u32 psm, const Fmt &f, u32 bp, u32 bw, u32 x, u32 y)
{
    u32 pages_row = f.pw == 128 ? bw >> 1 : bw;
    if (!pages_row)
        pages_row = 1;
    return bp + ((x / f.pw) + (y / f.ph) * pages_row) * 32 + block_in_page(psm, (x % f.pw) / f.bw, (y % f.ph) / f.bh);
}

/* Where the pixels of a block lie in the GS's memory (the public descriptions of its pixel storage: a block is four columns of 64 bytes; the pictures of the emulators' documents). The decoder keeps
 * a block's pixels row by row in the order of the format they came in (1: 32 and 24 bits, 2: 16, 3: 8, 4: 4), which is all it needs as long as they are read in that format. What is read in
 * another one, or is written over in part, is turned first: a texture larger than its picture has such leavings beside it, and a texture pack's names are made of them too. */
struct Orders
{
    u16 at[5][512];                  /* the place of the row by row order's nibble k, in nibbles */
    Orders()
    {
        static const u8 c32[16] = {0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15};
        static const u8 c16[32] = {0, 2, 8, 10, 16, 18, 24, 26, 1, 3, 9, 11, 17, 19, 25, 27, 4, 6, 12, 14, 20, 22, 28, 30, 5, 7, 13, 15, 21, 23, 29, 31};
        /* 8 bits: the first of four pixels' places in the column's two halves; the second half's words change places, the other way round in every other column */
        static const u8 c8[4][4] = {{0, 4, 16, 20}, {8, 12, 24, 28}, {33, 37, 49, 53}, {41, 45, 57, 61}};
        for (u32 k = 0; k < 512; k++)
        {
            const u32 p32 = k >> 3, p16 = k >> 2, p8 = k >> 1, y8 = p8 >> 4, x8 = p8 & 15, y4 = k >> 5, x4 = k & 31;
            at[0][k] = u16(k);
            at[1][k] = u16(((p32 >> 4) * 16 + c32[p32 & 15]) * 8 + (k & 7));
            at[2][k] = u16(((p16 >> 5) * 32 + c16[p16 & 31]) * 4 + (k & 3));
            /* a column of 16 x 4: each row's 8 pixels to the left lie in the even bytes' halves, those to the right two further */
            const u32 col = y8 >> 2, row = y8 & 3, far = (x8 >> 2 & 1) ^ (row >> 1) ^ (col & 1);
            at[3][k] = u16((col * 64 + (c8[row][x8 & 3] & ~32u) % 32 + far * 32 + (x8 >> 3) * 2) * 2 + (k & 1));
            const u32 col4 = y4 >> 2, row4 = y4 & 3, far4 = (x4 >> 2 & 1) ^ (row4 >> 1) ^ (col4 & 1);
            at[4][k] = u16(col4 * 128 + (row4 >> 1) + (row4 & 1) * 16 + (x4 & 1) * 8 + (x4 >> 1 & 1) * 32 + far4 * 64 + (x4 >> 3) * 2);
        }
    }
    static u8 of(const Fmt &f) { return f.bits == 32 ? 1 : f.bits == 16 ? 2 : f.bits == 8 ? 3 : 4; }
    void turn(const u8 *in, u32 from, u32 into, u8 *out) const
    {
        u8 lies[512];
        for (u32 k = 0; k < 512; k++)
            lies[at[from][k]] = in[k >> 1] >> ((k & 1) * 4) & 15;
        for (u32 k = 0; k < 256; k++)
            out[k] = u8(lies[at[into][k * 2]] | lies[at[into][k * 2 + 1]] << 4);
    }
};

class Decoder
{
public:
    /* where a picture's vertices go: the renderer's mapped memory (written once, in order, never read) */
    Vtx *vb = nullptr;
    u32 *ib = nullptr;
    Spr *sb = nullptr;
    u32 cap_v = 0, cap_i = 0, cap_s = 0;
    u32 nv = 0, ni = 0, ns = 0;
    std::vector<Draw> draws;
    std::vector<Tiles> tiles;        /* Draw::tiles */
    bool runs = true;                /* the whole primitives of a draw stand by themselves */
    u32 wrong_eq = ~0u;              /* a test's control: the ALPHA byte that is taken for another */
    std::map<u32, u64> read_eq;      /* how often a state asked for a blend that only the shader can do (B_READ), by State::eq */

    /* The compare's (sums): each upload since step(), by where it goes and what it holds. */
    struct Up { u64 to, size, hash; };
    bool sums = false;
    std::vector<Up> ups;

    /* textures: made once, by number. The texels wait in new_texels until the renderer has taken them (new_tex: the numbers). */
    TexList texs;
    std::mutex makes;                /* another reading, on its thread, has this one make a texture (texture_by_key); held too where the new ones are taken meanwhile */
    struct NewTex { u32 id; size_t at; };
    std::vector<NewTex> new_tex;
    std::vector<u32> new_texels;

    u64 reg[0x80] = {};
    u64 priv[0x40] = {};
    u64 unsup[U_COUNT] = {};
    u64 n_kicks = 0, n_vertices = 0, n_uploads = 0, upload_bytes = 0, n_tex_decode = 0, n_tex_hash = 0;
    bool drew = false;               /* something was drawn since begin() */
    int last_target = 0;

    /* A picture's textures in the order they were looked up. An in-between picture is the same stream with moved vertices: it takes its textures by this list
     * and sends no texel again (second = true). In the library the list is a step's (step()), whatever the step was split into, and the second reading is another Decoder's,
     * which has no memory of its own (vram_mb 0) and looks at the first one's textures (look). */
    const TexList *look = &texs;
    /* The core's second pass draws the step again with its own clipping: its textures come in another order than the step's own. That reading finds them by what the registers say
     * (tex_key) and by the count of uploads so far, which are the same in both. */
    struct Look { u64 key; u32 gen, clut_gen; int32_t id; };
    std::vector<Look> looks;         /* the step's lookups, in the game's order until sort_looks() */
    bool keeps = false;              /* what the step's uploads write over is kept for it: it can draw what the step's own clipping left out, with a texture that is gone by the step's end */
    Decoder *from = nullptr;         /* second: whose lookups to search; null: by the list */
    u64 n_by_key = 0, n_by_memory = 0, n_by_old = 0;      /* found among the lookups; made from the memory; of those, where the step wrote over it later */
    std::vector<int32_t> tex_order;
    std::vector<u8> clut_order;      /* and whether each palette load was a new one */
    bool second = false;
    bool no_textures = false;        /* the picture will not be drawn: no texture is looked up or decoded for it (the memory is still kept) */
    size_t tex_next = 0, clut_next = 0;

    /* The library's: full, when the buffers have no room for the next primitive (the draws so far are given to the card, the buffers changed for new ones,
     * then restart()); read, when the game asks for a rectangle of the memory (the draws so far come before it). Without them a full buffer drops the
     * primitive and a read gives nothing, both counted. */
    struct ReadReq { u32 bp, bw, psm, x, y, w, h; };
    void (*on_full)(void *user) = nullptr;
    void (*on_read)(void *user, const ReadReq &r) = nullptr;
    void *user = nullptr;

    /* The compare tool's: the state the vertex numbered `mark` (of those that draw) was drawn with. */
    u64 mark = ~0ull, n_drawing = 0;
    State mark_state = {};
    u32 mark_prim = 0, mark_path = 0, mark_lin = 0;

    /* the least and the most alpha a pixel of the draw can have after the texture function */
    void alpha_range(const Draw &d, u32 &lo, u32 &hi) const
    {
        lo = d.a0;
        hi = d.a1;
        if (!d.st.tex || !d.st.tcc || size_t(d.st.texid) >= look->size())
            return;
        const TexInfo &t = (*look)[size_t(d.st.texid)];
        lo = d.st.tex == 2 ? t.a0 : u32(t.a0) * lo >> 7;
        hi = d.st.tex == 2 ? t.a1 : std::min(255u, u32(t.a1) * hi >> 7);
    }

    explicit Decoder(u32 vram_mb = 4)
        : vram(size_t(vram_mb) << 20), gen((size_t(vram_mb) << 20) / 256), pgen((size_t(vram_mb) << 20) / 8192), how((size_t(vram_mb) << 20) / 256), vmask((vram_mb << 12) - 1)
    {
        draws.reserve(4096);
    }

    void begin(bool second_pass)
    {
        nv = ni = ns = 0;
        draws.clear();
        tiles.clear();
        drew = false;
        second = second_pass;
        tex_next = clut_next = 0;
        if (!second)
        {
            tex_order.clear();
            clut_order.clear();
        }
        vqn = 0;
        dirty = true;
        tex_dirty = true;
        have = false;
    }

    /* The buffers are new ones (a VSync between two parts of a stream, or a full buffer): the draws begin again, and the vertices a primitive in hand still
     * needs are written once more. */
    void restart()
    {
        nv = ni = ns = 0;
        draws.clear();
        tiles.clear();
        drew = false;
        dirty = true;
        have = false;
        for (int i = 0; i < vqn; i++)
            vqi[i] = ~0u;
    }

    /* The next step begins (after each VSync): its textures are looked up from its first draw on, as a second reading of it does. */
    void step()
    {
        tex_order.clear();
        clut_order.clear();
        looks.clear();
        ups.clear();
        forget_old();
        dirty = tex_dirty = true;
    }

    /* The registers and the packets as they stand, and a second reading begun with them: textures and palettes by the first one's lists. */
    struct Start { u64 reg[0x80]; float q; u32 gen, clut[256]; u64 clut_src, clut_hash; struct { u32 nloop, flg, nreg, ri; u64 regs; } path[4]; };
    void start_out(Start &s) const
    {
        memcpy(s.reg, reg, sizeof(reg));
        s.q = q_latch;
        s.gen = gen_now;
        s.clut_src = clut_src;
        s.clut_hash = clut_hash;
        memcpy(s.clut, clut, sizeof(clut));
        for (int i = 0; i < 4; i++)
            s.path[i] = {paths[i].nloop, paths[i].flg, paths[i].nreg, paths[i].ri, paths[i].regs};
    }
    void sort_looks()
    {
        std::stable_sort(looks.begin(), looks.end(), [](const Look &a, const Look &b) { return a.key < b.key; });
    }
    /* by_key: another stream of the same step; `first` has sorted its lookups */
    void read_again(const Start &s, Decoder &first, bool by_key = false)      /* (several of them at once, on a thread each, where the first one stands still) */
    {
        begin(true);
        from = by_key ? &first : nullptr;
        gen_now = s.gen;
        clut_src = s.clut_src;
        clut_gen = s.gen;
        clut_here = true;
        clut_hash = s.clut_hash;
        memcpy(clut, s.clut, sizeof(clut));
        memcpy(reg, s.reg, sizeof(reg));
        q_latch = s.q;
        for (int i = 0; i < 4; i++)
        {
            paths[i].nloop = s.path[i].nloop;
            paths[i].flg = s.path[i].flg;
            paths[i].nreg = s.path[i].nreg;
            paths[i].ri = s.path[i].ri;
            paths[i].regs = s.path[i].regs;
        }
        xf.on = false;
        look = &first.texs;
        if (by_key)
            return;
        tex_order = first.tex_order;
        clut_order = first.clut_order;
    }

    /* Texture packs: told of each new texture, with its texels as the game has them (the numbers of its colours, or 32, 24 or 16 bits each). True: a pack has it, and nothing may be
     * taken from the alphas of the game's own any more. */
    struct Fresh { u32 id, psm, w, h, texa; const std::vector<u32> *raw; const u32 *palette; u32 colours; const u32 *texels; };
    bool (*on_fresh)(void *user, const Fresh &) = nullptr;
    std::vector<u32> raw;

    /* (a test) a texture another decoder made, by its content; its number here. invert: one that is not here yet gets its colours inverted (that test's control) */
    int32_t take_over(const Decoder &o, const NewTex &x, bool invert)
    {
        const TexInfo &t = o.texs[x.id];
        const auto it = by_key.find(t.key);
        if (it != by_key.end())
            return it->second;
        const int32_t id = int32_t(texs.size());
        texs.next() = t;
        by_key[t.key] = id;
        new_tex.push_back({u32(id), new_texels.size()});
        for (size_t i = 0; i < size_t(t.w) * t.h; i++)
            new_texels.push_back(o.new_texels[x.at + i] ^ (invert ? 0xFFFFFF : 0));
        texs.add();
        return id;
    }

    /* the renderer has let its images go: every texture is new again */
    void forget_textures()
    {
        texs.clear();
        new_tex.clear();
        new_texels.clear();
        seen.clear();
        by_key.clear();
        tex_dirty = dirty = true;
        have = false;
    }

    void write_priv(u32 addr, u64 v)
    {
        if (!(addr & 0x1000))   /* the display's registers; CSR and its neighbours are the core's */
            priv[(addr >> 4) & 0x3F] = v;
    }

    /* The frame the display shows: 0 or 1 (the second frame), -1 when the display is off or shows something else. */
    int shown() const
    {
        const u64 pmode = priv[0];
        if (!(pmode & 3))
            return -1;
        const u64 dfb = (pmode & 2) ? priv[9] : priv[7];
        const u32 fbp = u32(dfb & 0x1FF);
        return fbp == 0 ? 0 : fbp == 0x70 ? 1 : -1;
    }

    size_t state_bytes() const { return sizeof(StateHead) + vram.size() + how.size(); }
    /* false: an upload or a packet is half given */
    bool state_put(u8 *out) const
    {
        for (const Path &g : paths)
            if (g.nloop)
                return false;
        if (xf.on && xf.y < xf.h)
            return false;
        StateHead h;
        memset(&h, 0, sizeof(h));
        memcpy(h.reg, reg, sizeof(reg));
        memcpy(h.priv, priv, sizeof(priv));
        memcpy(h.clut, clut, sizeof(clut));
        h.clut_hash = clut_hash;
        h.q = q_latch;
        h.vram = u32(vram.size());
        memcpy(out, &h, sizeof(h));
        memcpy(out + sizeof(h), vram.data(), vram.size());
        memcpy(out + sizeof(h) + vram.size(), how.data(), how.size());
        return true;
    }
    bool state_take(const u8 *in, size_t n)
    {
        StateHead h;
        if (n != state_bytes())
            return false;
        memcpy(&h, in, sizeof(h));
        if (h.vram != vram.size())
            return false;
        memcpy(reg, h.reg, sizeof(reg));
        memcpy(priv, h.priv, sizeof(priv));
        memcpy(clut, h.clut, sizeof(clut));
        clut_hash = h.clut_hash;
        q_latch = h.q;
        memcpy(vram.data(), in + sizeof(h), vram.size());
        memcpy(how.data(), in + sizeof(h) + vram.size(), how.size());
        for (u8 &o : how)
            o = o > 4 ? 0 : o;
        for (Path &g : paths)
            g = Path();
        taken();
        return true;
    }

    /* A save state's block, the same whichever renderer writes it (mh2gs_block.hpp). The frames are the renderer's: FRAME, two of them, 512 x 448 words each.
     * The depth is not in it (its pages are left as they are): the game clears it before it draws. False: an upload is half given. */
    static const u32 FRAME_BYTES = 512 * 448 * 4, FRAME_BLOCKS = 0x70 * 32;       /* a frame's 112 pages */
    size_t block_bytes() const { return mh2gs_block::META + vram.size(); }
    bool block_put(u8 *out, const u8 *frame) const
    {
        namespace B = mh2gs_block;
        if (xf.on && xf.y < xf.h)
            return false;
        memset(out, 0, B::META);
        for (const B::Reg &r : B::regs)
            memcpy(out + B::REGS + r.at, &reg[r.number], 8);
        memcpy(out + B::REGS + B::AT_Q, &q_latch, 4);
        for (u32 i = 0; i < 0x40; i++)
            memcpy(out + B::PRIV + i * 16, &priv[i], 8);
        for (u32 i = 0; i < 4; i++)
        {
            /* the tag as if the loops still to come were all it had */
            const Path &g = paths[i];
            const B::Path p = {u64(g.nloop) | 1ull << 15 | u64(g.flg) << 58 | u64(g.nreg & 15) << 60, g.regs, g.ri, 0};
            if (g.nloop)
                memcpy(out + B::PATHS + i * B::PATH_BYTES, &p, sizeof(p));
        }
        memcpy(out + B::CLUT, palette, sizeof(palette));
        B::make_tex(out + B::TEX, out + B::CLUT, u32(vram.size()));
        u8 *const mem = out + B::META;
        for (u32 b = 0; b < how.size(); b++)
        {
            if (how[b])
                orders().turn(&vram[size_t(b) * 256], how[b], 0, mem + size_t(b) * 256);
            else
                memcpy(mem + size_t(b) * 256, &vram[size_t(b) * 256], 256);
        }
        Fmt f;
        fmt_of(0, f);
        u8 rows[256];
        for (u32 t = 0; t < 2; t++, frame += FRAME_BYTES)
            for (u32 y = 0; y < 448; y += 8)
                for (u32 x = 0; x < 512; x += 8)
                {
                    for (u32 k = 0; k < 8; k++)
                        memcpy(rows + k * 32, frame + (size_t(y + k) * 512 + x) * 4, 32);
                    orders().turn(rows, Orders::of(f), 0, mem + size_t(block_of(0, f, t * FRAME_BLOCKS, 8, x, y)) * 256);
                }
        B::seal(out, u32(vram.size()), B::FLAG_TEXTURES);
        return true;
    }
    /* 0, or the MH2GS_STATE_* code it is refused with */
    int block_take(const u8 *in, size_t n, u8 *frame)
    {
        namespace B = mh2gs_block;
        if (const int bad = B::check(in, n, u32(vram.size())))
            return bad;
        for (const B::Reg &r : B::regs)
            memcpy(&reg[r.number], in + B::REGS + r.at, 8);
        memcpy(&q_latch, in + B::REGS + B::AT_Q, 4);
        for (u32 i = 0; i < 0x40; i++)
            memcpy(&priv[i], in + B::PRIV + i * 16, 8);
        for (u32 i = 0; i < 4; i++)
        {
            B::Path p;
            memcpy(&p, in + B::PATHS + i * B::PATH_BYTES, sizeof(p));
            paths[i] = Path();
            const u32 all = u32(p.tag & 0x7FFF), nreg = u32(p.tag >> 60) ? u32(p.tag >> 60) : 16;
            if (p.loop < all && p.reg < nreg)
            {
                paths[i].nloop = all - p.loop;
                paths[i].flg = u32(p.tag >> 58) & 3;
                paths[i].nreg = nreg;
                paths[i].ri = p.reg;
                paths[i].regs = p.regs;
            }
        }
        memcpy(palette, in + B::CLUT, sizeof(palette));
        clut_of_palette();
        const u8 *const mem = in + B::META;
        for (u32 b = 0; b < how.size(); b++)
        {
            how[b] = 1;
            orders().turn(mem + size_t(b) * 256, 0, how[b], &vram[size_t(b) * 256]);
        }
        Fmt f;
        fmt_of(0, f);
        for (u32 t = 0; t < 2; t++, frame += FRAME_BYTES)
            for (u32 y = 0; y < 448; y++)
                for (u32 x = 0; x < 512; x += 8)
                    memcpy(frame + (size_t(y) * 512 + x) * 4, &vram[size_t(block_of(0, f, t * FRAME_BLOCKS, 8, x, y)) * 256 + (y & 7) * 32], 32);
        taken();
        return 0;
    }
private:
    void taken()        /* another memory, other registers: nothing that was found out from them holds */
    {
        forget_old();
        gen_now++;
        std::fill(gen.begin(), gen.end(), gen_now);
        std::fill(pgen.begin(), pgen.end(), gen_now);
        xf.on = false;
        xf.part.clear();
        clut_src = ~0ull;
        clut_gen = 0;
        vqn = 0;
        tex_dirty = dirty = true;
        have = false;
    }
public:
    /* A rectangle of the memory as the game reads it (32-bit pixels of the texture area alone: the frames are the renderer's). */
    bool read_mem(const ReadReq &r, u8 *out) const
    {
        Fmt f;
        if (r.psm != 0 || !fmt_of(0, f))
            return false;
        for (u32 y = 0; y < r.h; y++)
            for (u32 x = 0; x < r.w; x++)
                memcpy(out + (size_t(y) * r.w + x) * 4, &vram[size_t(block_of(0, f, r.bp, r.bw, r.x + x, r.y + y) & vmask) * 256 + ((r.y + y) & 7) * 32 + ((r.x + x) & 7) * 4], 4);
        return true;
    }

    void gif(u32 path, const u8 *d, size_t bytes)
    {
        Path &g = paths[path & 3];
        path_now = path;
        size_t p = 0;
        while (p + 16 <= bytes)
        {
            if (!g.nloop)
            {
                const u64 lo = rd64(d + p), hi = rd64(d + p + 8);
                p += 16;
                g.nloop = u32(lo & 0x7FFF);
                g.flg = u32((lo >> 58) & 3);
                g.nreg = u32(lo >> 60) ? u32(lo >> 60) : 16;
                g.regs = hi;
                g.ri = 0;
                if (g.nloop && ((lo >> 46) & 1) && g.flg == 0)
                    write_reg(0x00, (lo >> 47) & 0x7FF);
                continue;
            }
            if (g.flg == 0)
            {
                if (g.ri == 0 && g.nreg == 3 && (g.regs & 0xFFF) == 0x412)   /* the VU1 programs' vertices: ST, RGBAQ, XYZF2 */
                {
                    size_t n = (bytes - p) / 48;
                    if (n > g.nloop)
                        n = g.nloop;
                    if (n)
                    {
                        run_stq(d + p, u32(n));
                        p += n * 48;
                        g.nloop -= u32(n);
                        continue;
                    }
                }
                packed(u32((g.regs >> (4 * g.ri)) & 15), rd64(d + p), rd64(d + p + 8));
                p += 16;
                if (++g.ri == g.nreg)
                {
                    g.ri = 0;
                    g.nloop--;
                }
            }
            else if (g.flg == 1)
            {
                for (int h = 0; h < 2 && g.nloop; h++)
                {
                    const u32 r = u32((g.regs >> (4 * g.ri)) & 15);
                    if (r != 0xE && r != 0xF)
                        write_reg(r, rd64(d + p + 8 * h));
                    if (++g.ri == g.nreg)
                    {
                        g.ri = 0;
                        g.nloop--;
                    }
                }
                p += 16;
            }
            else
            {
                size_t n = size_t(g.nloop) * 16;
                if (n > bytes - p)
                    n = (bytes - p) & ~size_t(15);
                image(d + p, n);
                p += n;
                g.nloop -= u32(n / 16);
            }
        }
    }

private:
    struct Path { u32 nloop = 0, flg = 0, nreg = 0, ri = 0; u64 regs = 0; };
    struct StateHead { u64 reg[0x80], priv[0x40]; u32 clut[256]; u64 clut_hash; float q; u32 vram; };
    Path paths[4];
    std::vector<u8> vram;
    std::vector<u32> gen, pgen;  /* for each block and each page, the number of the upload that last wrote it */
    std::vector<u8> how;         /* for each block the order its pixels are kept in (Orders); 0: never written */
    u32 vmask, gen_now = 0;
    static const Orders &orders()
    {
        static const Orders o;
        return o;
    }
    const u8 *in_order(u32 block, u8 order, u8 *room) const      /* the block in that order: where it lies, or in ROOM (256 bytes) */
    {
        const u8 *const b = &vram[size_t(block) * 256];
        if (!how[block] || how[block] == order)
            return b;
        orders().turn(b, how[block], order, room);
        return room;
    }
    float q_latch = 1.0f;
    u32 path_now = 0;

    /* the vertex queue: the numbers of the last vertices in vb, with their values (the mapped memory is not read back) */
    Vtx vq[3];
    u32 vqi[3], vql[3];            /* its number among the vertices written (~0: none yet), and the digits it was written with (stq_loss) */
    int vqn = 0;

    State cur;
    bool have = false, dirty = true, tex_dirty = true;
    bool by_colour = false;          /* the state depends on the primitive's own colour: built again for each */
    int32_t cur_tex = -1;

    /* ---- uploads ---- */
    struct { bool on = false; u32 bp, bw, psm, x0, y0, w, h, x, y; std::vector<u8> part; } xf;

    void xfer_start()
    {
        const u64 bb = reg[0x50], pos = reg[0x51], rr = reg[0x52];
        xf.on = false;
        if ((reg[0x53] & 3) == 1)
        {
            const ReadReq r = {u32(bb & 0xFFFF), u32((bb >> 16) & 0x3F), u32((bb >> 24) & 0x3F), u32(pos & 0x7FF), u32((pos >> 16) & 0x7FF), u32(rr & 0xFFF), u32((rr >> 32) & 0xFFF)};
            if (on_read)
                on_read(user, r);
            else
                unsup[U_READ]++;
        }
        if ((reg[0x53] & 3) != 0)
            return;
        xf.bp = u32((bb >> 32) & 0xFFFF);   /* 16 bits: the expansion's larger memory */
        xf.bw = u32((bb >> 48) & 0x3F);
        xf.psm = u32((bb >> 56) & 0x3F);
        xf.x0 = u32((pos >> 32) & 0x7FF);
        xf.y0 = u32((pos >> 48) & 0x7FF);
        xf.w = u32(rr & 0xFFF);
        xf.h = u32((rr >> 32) & 0xFFF);
        xf.y = 0;
        xf.part.clear();
        Fmt f;
        if (!fmt_of(xf.psm, f) || xf.psm == 1)
        {
            unsup[U_UPPSM]++;
            return;
        }
        xf.on = xf.w && xf.h;
        gen_now++;
        if (second)
            return;
        if (sums)
            ups.push_back({(bb >> 32) | (pos >> 32) << 32, rr, 0});
        n_uploads++;
    }

    /* What the step's uploads wrote over, a block an entry: the upload, and that block's entry before this one (their numbers from 1). */
    struct Old { u32 block, gen, before; u8 how; };
    std::vector<Old> olds;
    std::vector<u8> old_bytes;
    std::vector<u32> old_last;       /* each block's last entry; 0: none */
    void keep_old(u32 b)
    {
        old_last.resize(gen.size());
        olds.push_back({b, gen_now, old_last[b], how[b]});
        old_last[b] = u32(olds.size());
        old_bytes.insert(old_bytes.end(), &vram[size_t(b) * 256], &vram[size_t(b) * 256] + 256);
    }
    void forget_old()
    {
        for (const Old &o : olds)
            old_last[o.block] = 0;
        olds.clear();
        old_bytes.clear();
    }
    /* was the block written by an upload after `a` and not after `b`? */
    bool written(u32 block, u32 a, u32 b) const
    {
        if (gen[block] <= a)
            return false;
        if (gen[block] <= b)
            return true;
        u32 i = old_last.empty() ? 0 : old_last[block];
        while (i && olds[i - 1].gen > b)
            i = olds[i - 1].before;
        return i && olds[i - 1].gen > a;
    }
    /* the blocks as they were after the upload `at` change places with what is in the memory; once more puts them back */
    bool swap_old(const std::vector<u32> &blocks, u32 at)
    {
        bool any = false;
        for (const u32 b : blocks)
        {
            u32 i = old_last.empty() ? 0 : old_last[b], was = 0;
            for (; i && olds[i - 1].gen > at; i = olds[i - 1].before)
                was = i;
            if (was)
                std::swap(how[b], olds[was - 1].how);
            if (was)
                std::swap_ranges(&vram[size_t(b) * 256], &vram[size_t(b) * 256] + 256, &old_bytes[size_t(was - 1) * 256]);
            any = any || was;
        }
        return any;
    }

    static const u32 FRAMES_END = 0x150 * 32;   /* the two frames and the depth: 512 x 448 of 32 bits each */
    static bool some(const u8 *p, size_t n)
    {
        for (size_t i = 0; i < n; i++)
            if (p[i])
                return true;
        return false;
    }
    void put_row(const Fmt &f, u32 y, const u8 *src)
    {
        const u32 rowbytes = 256 / f.bh;
        u32 x = xf.x0, left = xf.w;
        if (f.bits == 4 && (x & 1))
            return;
        while (left)
        {
            const u32 in = x % f.bw, n = left < f.bw - in ? left : f.bw - in;
            const u32 b = block_of(xf.psm, f, xf.bp, xf.bw, x, y) & vmask;
            if (keeps && gen[b] != gen_now)
                keep_old(b);
            gen[b] = pgen[b >> 5] = gen_now;
            const u8 order = Orders::of(f);
            if (how[b] != order)
            {
                const u32 top = y / f.bh * f.bh;
                if (how[b] && !(n == f.bw && top >= xf.y0 && top + f.bh <= xf.y0 + xf.h))      /* written over in part: the rest stays what it is */
                {
                    u8 room[256];
                    orders().turn(&vram[size_t(b) * 256], how[b], order, room);
                    memcpy(&vram[size_t(b) * 256], room, 256);
                }
                how[b] = order;
            }
            if (b < FRAMES_END && some(src, (n * f.bits + 7) / 8))
                unsup[U_FRAMEUP]++;      /* the boot's clear of the whole memory writes noughts there; nothing else was ever seen to */
            memcpy(&vram[size_t(b) * 256 + (y % f.bh) * rowbytes + in * f.bits / 8], src, (n * f.bits + 7) / 8);
            src += n * f.bits / 8;
            x += n;
            left -= n;
        }
    }

    void image(const u8 *d, size_t n)
    {
        if (!xf.on)
            return;
        tex_dirty = dirty = true;
        if (second)
            return;
        if (sums && !ups.empty())
            ups.back().hash = hash64(d, n, ups.back().hash);
        upload_bytes += n;
        Fmt f;
        fmt_of(xf.psm, f);
        const size_t row = size_t(xf.w) * f.bits / 8;
        if (!row)
            return;
        while (n && xf.y < xf.h)
        {
            if (xf.part.empty() && n >= row)
            {
                put_row(f, xf.y0 + xf.y, d);
                d += row;
                n -= row;
                xf.y++;
                continue;
            }
            size_t take = row - xf.part.size();
            if (take > n)
                take = n;
            xf.part.insert(xf.part.end(), d, d + take);
            d += take;
            n -= take;
            if (xf.part.size() == row)
            {
                put_row(f, xf.y0 + xf.y, xf.part.data());
                xf.part.clear();
                xf.y++;
            }
        }
    }

    /* ---- palettes ---- */
    u32 clut[256] = {};              /* as the texture in hand sees it */
    u16 palette[512] = {};           /* the GS's own palette memory, for a save state: an entry of 32 bits has its upper half 256 further on */
    u64 clut_hash = 0;
    u64 clut_src = ~0ull;            /* what the palette was read from, and when */
    u32 clut_gen = 0;
    bool clut_here = false;          /* second, by the registers: the palette is still the one of the step's start, and is here */

    void clut_load(u64 tex0)
    {
        if (from)
        {
            bool pal16;
            const u64 src = clut_from(tex0, pal16);
            if (src != NO_CLUT && (src != clut_src || gen_now > clut_gen))
            {
                clut_src = src;
                clut_gen = gen_now;
                clut_here = false;
                tex_dirty = dirty = true;
            }
            return;
        }
        if (second)
        {
            if (clut_next < clut_order.size() && clut_order[clut_next++])
                tex_dirty = dirty = true;
            return;
        }
        clut_order.push_back(clut_read(tex0));
        if (clut_order.back())
            tex_dirty = dirty = true;
    }
    static const u64 NO_CLUT = ~0ull - 1;
    /* what a write of TEX0 loads the palette from; NO_CLUT: it loads none */
    u64 clut_from(u64 tex0, bool &pal16)
    {
        const u32 psm = u32((tex0 >> 20) & 0x3F), cbp = u32((tex0 >> 37) & 0x3FFF) | (u32((reg[0x14] >> 52) & 15) << 14), cpsm = u32((tex0 >> 51) & 15);
        const u32 csm = u32((tex0 >> 55) & 1), csa = u32((tex0 >> 56) & 31), cld = u32((tex0 >> 61) & 7);
        pal16 = cpsm == 2 || cpsm == 10;
        if ((psm != 0x13 && psm != 0x14) || !cld)
            return NO_CLUT;
        if ((cpsm != 0 && !pal16) || csm)
        {
            unsup[U_CPSM]++;
            return NO_CLUT;
        }
        return u64(cbp) | (u64(cpsm) << 20) | (u64(psm) << 24) | (u64(csa) << 32) | (pal16 ? (reg[0x3B] & 0xFF) << 40 | ((reg[0x3B] >> 32) & 0xFF) << 48 | ((reg[0x3B] >> 15) & 1) << 56 : 0);
    }
    bool clut_read(u64 tex0)
    {
        bool pal16;
        const u64 src = clut_from(tex0, pal16);
        return src != NO_CLUT && clut_take(src, pal16);
    }
    /* the palette's blocks: four of 8 x 8 for 256 entries of 32 bits, one otherwise */
    static u32 clut_blocks(u64 src, bool pal16)
    {
        const u32 psm = u32(src >> 24) & 0x3F;
        return psm == 0x13 && !pal16 ? 4 : psm == 0x13 ? 2 : 1;
    }
    u32 clut_newest(u64 src, bool pal16) const
    {
        u32 newest = 0;
        for (u32 i = 0; i < clut_blocks(src, pal16); i++)
            newest = std::max(newest, gen[(u32(src & 0x3FFFF) + i) & vmask]);
        return newest;
    }
    bool clut_take(u64 src, bool pal16)
    {
        const u32 psm = u32(src >> 24) & 0x3F, cbp = u32(src & 0x3FFFF), cpsm = u32(src >> 20) & 15, csa = u32(src >> 32) & 31;
        if (src == clut_src && clut_newest(src, pal16) <= clut_gen)
            return false;
        clut_src = src;
        clut_gen = gen_now;
        const u32 n = psm == 0x13 ? 256 : 16;
        Fmt f;
        fmt_of(pal16 ? cpsm : 0, f);
        for (u32 i = 0; i < n; i++)
        {
            const u32 at = pal16 && psm == 0x14 ? i : (csa * 16 + i) & 255;
            const u32 sw = (at & 0xE7) | ((at & 8) << 1) | ((at & 16) >> 1);   /* CSM1: bits 3 and 4 of the index change places in the 16 x 16 layout */
            const u32 x = sw & 15, y = sw >> 4;
            u8 room[256];
            const u8 *b = in_order(block_of(pal16 ? cpsm : 0, f, cbp, 1, x, y) & vmask, Orders::of(f), room);
            if (pal16)
            {
                u16 v;
                memcpy(&v, b + (y % f.bh) * 32 + (x % f.bw) * 2, 2);
                clut[i] = widen16(v);
                palette[(csa * 16 + i) & 511] = v;
            }
            else
            {
                memcpy(&clut[i], b + (y & 7) * 32 + (x & 7) * 4, 4);
                const u32 to = (csa * 16 + i) & 255;
                palette[to] = u16(clut[i]);
                palette[to + 256] = u16(clut[i] >> 16);
            }
        }
        clut_hash = hash64(clut, n * 4, 0x1234567);
        return true;
    }
    void clut_of_palette()       /* the texture's palette out of the palette memory, as TEX0 stands */
    {
        const u32 psm = u32(reg[6] >> 20) & 0x3F, cpsm = u32(reg[6] >> 51) & 15, csa = u32(reg[6] >> 56) & 31, n = psm == 0x14 ? 16 : 256;
        const bool pal16 = cpsm == 2 || cpsm == 10;
        for (u32 i = 0; i < n; i++)
        {
            const u32 at = csa * 16 + i;
            clut[i] = pal16 ? widen16(palette[at & 511]) : palette[at & 255] | u32(palette[(at & 255) + 256]) << 16;
        }
        clut_hash = hash64(clut, n * 4, 0x1234567);
    }
    u32 widen16(u32 v) const
    {
        const u64 texa = reg[0x3B];
        const u32 a = ((texa >> 15) & 1) && !v ? 0 : (v >> 15) ? u32((texa >> 32) & 255) : u32(texa & 255);
        return ((v & 31) << 3) | (((v >> 5) & 31) << 11) | (((v >> 10) & 31) << 19) | (a << 24);
    }

    /* ---- textures ---- */
    struct Seen { u32 gen; int32_t id; };
    std::unordered_map<u64, Seen> seen;          /* by registers and palette: valid while no upload has touched its blocks */
    std::unordered_map<u64, int32_t> by_key;     /* by content */

    int32_t texture()
    {
        if (no_textures)
            return -1;
        if (from)
            return texture_by_key();
        if (second)
            return tex_next < tex_order.size() ? tex_order[tex_next++] : -1;
        const int32_t id = texture_now();
        tex_order.push_back(id);
        looks.push_back({tex_key(), gen_now, clut_gen, id});
        return id;
    }
    /* What says which texture a draw means, but for what is in the memory. */
    u64 tex_key() const
    {
        const u64 tex0 = reg[0x06] & 0x3FFFFFFFFull;       /* TBP0, TBW, PSM, TW, TH */
        const u32 psm = u32((tex0 >> 20) & 0x3F);
        const u64 k[2] = {tex0 | ((reg[0x14] >> 48) & 15) << 34, psm == 0x13 || psm == 0x14 ? clut_src : psm == 0 ? 0 : (reg[0x3B] & 0xFF000080FFull)};
        return hash64(k, 16, 0x7E57ull);
    }
    int32_t texture_by_key()
    {
        const u64 key = tex_key();
        const std::vector<Look> &l = from->looks;
        const Look *best = nullptr;
        for (auto it = std::lower_bound(l.begin(), l.end(), key, [](const Look &a, u64 k) { return a.key < k; }); it != l.end() && it->key == key && it->gen <= gen_now; ++it)
            best = &*it;             /* the last one not younger */
        if (best && from->still(*best, *this))
        {
            n_by_key++;
            return best->id;
        }
        n_by_memory++;
        const std::lock_guard<std::mutex> one(from->makes);
        return from->texture_then(*this);
    }
    /* the blocks of the texture that these registers mean, each once */
    bool tex_blocks(const Decoder &o, std::vector<u32> &out) const
    {
        const u64 tex0 = o.reg[0x06];
        const u32 bp = u32(tex0 & 0x3FFF) | (u32((o.reg[0x14] >> 48) & 15) << 14), bw = u32((tex0 >> 14) & 0x3F), psm = u32((tex0 >> 20) & 0x3F);
        const u32 lw = u32((tex0 >> 26) & 15), lh = u32((tex0 >> 30) & 15);
        Fmt f;
        out.clear();
        if (!fmt_of(psm, f) || lw > 11 || lh > 11)
            return false;
        for (u32 y = 0; y < 1u << lh; y += f.bh)
            for (u32 x = 0; x < 1u << lw; x += f.bw)
                out.push_back(block_of(psm, f, bp, bw, x, y) & vmask);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return true;
    }
    static bool with_clut(const Decoder &o) { const u32 psm = u32((o.reg[0x06] >> 20) & 0x3F); return psm == 0x13 || psm == 0x14; }
    static bool clut_16(u64 src) { const u32 cpsm = u32(src >> 20) & 15; return cpsm == 2 || cpsm == 10; }
    /* Is what that lookup found still what these registers mean where the other reading stands: were neither its texels nor its palette written in between? */
    bool still(const Look &l, const Decoder &o) const
    {
        if (with_clut(o) && l.clut_gen != o.clut_gen && o.clut_src < NO_CLUT)
            for (u32 i = 0; i < clut_blocks(o.clut_src, clut_16(o.clut_src)); i++)
                if (written((u32(o.clut_src & 0x3FFFF) + i) & vmask, std::min(l.clut_gen, o.clut_gen), std::max(l.clut_gen, o.clut_gen)))
                    return false;
        if (l.gen == o.gen_now)
            return true;
        std::vector<u32> b;
        tex_blocks(o, b);
        for (const u32 x : b)
            if (written(x, l.gen, o.gen_now))
                return false;
        return true;
    }
    /* A texture by the registers of another reading of the step, from the memory as it was there: what the step has written over since changes places with it meanwhile. */
    int32_t texture_then(Decoder &o)
    {
        const u64 r6 = reg[0x06], r14 = reg[0x14], r3b = reg[0x3B], ch = clut_hash, cs = clut_src;
        const u32 cg = clut_gen;
        u32 kept[256];
        memcpy(kept, clut, sizeof(kept));
        reg[0x06] = o.reg[0x06];
        reg[0x14] = o.reg[0x14];
        reg[0x3B] = o.reg[0x3B];
        std::vector<u32> b;
        bool old = false;
        if (with_clut(o) && o.clut_here)
        {
            memcpy(clut, o.clut, sizeof(clut));
            clut_hash = o.clut_hash;
        }
        else if (with_clut(o) && o.clut_src < NO_CLUT)
        {
            for (u32 i = 0; i < clut_blocks(o.clut_src, clut_16(o.clut_src)); i++)
                b.push_back((u32(o.clut_src & 0x3FFFF) + i) & vmask);
            old = swap_old(b, o.clut_gen);
            clut_src = ~0ull;
            u16 was[512];
            memcpy(was, palette, sizeof(was));
            clut_take(o.clut_src, clut_16(o.clut_src));
            memcpy(palette, was, sizeof(was));
            swap_old(b, o.clut_gen);
        }
        tex_blocks(o, b);
        old = swap_old(b, o.gen_now) || old;
        const int32_t id = texture_now(true);
        swap_old(b, o.gen_now);
        o.n_by_old += old;
        reg[0x06] = r6;
        reg[0x14] = r14;
        reg[0x3B] = r3b;
        memcpy(clut, kept, sizeof(kept));
        clut_hash = ch;
        clut_src = cs;
        clut_gen = cg;
        return id;
    }
    int32_t texture_now(bool then = false)     /* then: the memory is another moment's, and nothing is noted down of it */
    {
        const u64 tex0 = reg[0x06], tex1 = reg[0x14];
        const u32 bp = u32(tex0 & 0x3FFF) | (u32((tex1 >> 48) & 15) << 14), bw = u32((tex0 >> 14) & 0x3F), psm = u32((tex0 >> 20) & 0x3F);
        const u32 lw = u32((tex0 >> 26) & 15), lh = u32((tex0 >> 30) & 15), w = 1u << lw, h = 1u << lh;
        Fmt f;
        if (!fmt_of(psm, f) || lw > 11 || lh > 11)
        {
            unsup[U_TEXPSM]++;
            return -1;
        }
        const bool pal = psm == 0x13 || psm == 0x14;
        const u64 extra = pal ? clut_hash : psm == 0 ? 0 : (reg[0x3B] & 0xFF000080FFull);
        const u64 k = hash64(&extra, 8, (u64(bp) | (u64(bw) << 20) | (u64(psm) << 28) | (u64(lw) << 36) | (u64(lh) << 40)) * 0x9E3779B97F4A7C15ull);
        auto it = seen.find(k);
        if (it != seen.end() && !then)
        {
            /* no upload since: the pages first, then the blocks */
            const u32 row = f.pw == 128 ? (bw >> 1 ? bw >> 1 : 1) : (bw ? bw : 1);
            const u32 span = ((h - 1) / f.ph) * row + (w - 1) / f.pw + 1 + ((bp & 31) != 0);
            u32 np = 0;
            for (u32 i = 0; i < span; i++)
            {
                const u32 g = pgen[(((bp >> 5) + i) & (vmask >> 5))];
                np = g > np ? g : np;
            }
            if (it->second.gen >= np)
                return it->second.id;
        }
        const u32 nx = (w + f.bw - 1) / f.bw, ny = (h + f.bh - 1) / f.bh;
        u32 newest = 0;
        for (u32 by = 0; by < ny; by++)
            for (u32 bx = 0; bx < nx; bx++)
            {
                const u32 g = gen[block_of(psm, f, bp, bw, bx * f.bw, by * f.bh) & vmask];
                newest = g > newest ? g : newest;
            }
        if (it != seen.end() && !then && it->second.gen >= newest)
        {
            it->second.gen = gen_now;
            return it->second.id;
        }
        u64 c = extra ^ (u64(psm) << 56) ^ (u64(lw) << 48) ^ (u64(lh) << 40);
        for (u32 by = 0; by < ny; by++)
            for (u32 bx = 0; bx < nx; bx++)
                c = hash64(&vram[size_t(block_of(psm, f, bp, bw, bx * f.bw, by * f.bh) & vmask) * 256], 256, c);
        n_tex_hash++;
        int32_t id;
        auto kt = by_key.find(c);
        if (kt != by_key.end())
            id = kt->second;
        else
        {
            if (texs.full())
                return -1;
            id = int32_t(texs.size());
            TexInfo &x = texs.next();
            x.w = w;
            x.h = h;
            x.key = c;
            by_key[c] = id;
            new_tex.push_back({u32(id), new_texels.size()});
            decode(psm, f, bp, bw, w, h);
            x.look(&new_texels[new_tex.back().at]);
            if (on_fresh && fresh(u32(id), psm, f, bp, bw, w, h))
            {
                x.a0 = 0;
                x.a1 = 255;
                x.part.clear();
            }
            texs.add();
            n_tex_decode++;
        }
        if (!then)
            seen[k] = {gen_now, id};
        return id;
    }
    bool fresh(u32 id, u32 psm, const Fmt &f, u32 bp, u32 bw, u32 w, u32 h)
    {
        raw.resize(size_t(w) * h);
        const u32 rowbytes = 256 / f.bh;
        u8 room[256];
        for (u32 y = 0; y < h; y++)
            for (u32 bx = 0; bx < w; bx += f.bw)
            {
                const u8 *r = in_order(block_of(psm, f, bp, bw, bx, y / f.bh * f.bh) & vmask, Orders::of(f), room) + y % f.bh * rowbytes;
                u32 *o = &raw[size_t(y) * w + bx];
                for (u32 x = 0; x < f.bw && bx + x < w; x++)
                {
                    u16 v16;
                    switch (psm)
                    {
                    case 0x13: o[x] = r[x]; break;
                    case 0x14: o[x] = (r[x >> 1] >> ((x & 1) * 4)) & 15; break;
                    case 0x00: memcpy(&o[x], r + x * 4, 4); break;
                    case 0x01: memcpy(&o[x], r + x * 4, 4); o[x] &= 0xFFFFFF; break;
                    default: memcpy(&v16, r + x * 2, 2); o[x] = v16; break;
                    }
                }
            }
        const u64 ta = reg[0x3B];
        const bool pal = psm == 0x13 || psm == 0x14;
        const u32 texa = pal || psm == 0 ? 0 : u32(ta >> 15 & 1) | u32(ta & 255) << 8 | u32(ta >> 32 & 255) << 16;
        const Fresh n = {id, psm, w, h, texa, &raw, clut, psm == 0x13 ? 256u : pal ? 16u : 0u, &new_texels[new_tex.back().at]};
        return on_fresh(user, n);
    }
    void decode(u32 psm, const Fmt &f, u32 bp, u32 bw, u32 w, u32 h)
    {
        const size_t at = new_texels.size();
        new_texels.resize(at + size_t(w) * h);
        u32 *out = &new_texels[at];
        const u32 rowbytes = 256 / f.bh;
        for (u32 by = 0; by < h; by += f.bh)
            for (u32 bx = 0; bx < w; bx += f.bw)
            {
                u8 room[256];
                const u8 *b = in_order(block_of(psm, f, bp, bw, bx, by) & vmask, Orders::of(f), room);
                for (u32 y = 0; y < f.bh && by + y < h; y++)
                {
                    const u8 *r = b + y * rowbytes;
                    u32 *o = out + size_t(by + y) * w + bx;
                    const u32 n = f.bw < w - bx ? f.bw : w - bx;
                    for (u32 x = 0; x < n; x++)
                        switch (psm)
                        {
                        case 0x13: o[x] = clut[r[x]]; break;
                        case 0x14: o[x] = clut[(r[x >> 1] >> ((x & 1) * 4)) & 15]; break;
                        case 0x00: memcpy(&o[x], r + x * 4, 4); break;
                        case 0x01: memcpy(&o[x], r + x * 4, 4); o[x] = (o[x] & 0xFFFFFF) | (u32(reg[0x3B] & 0xFF) << 24); break;
                        default: { u16 v; memcpy(&v, r + x * 2, 2); o[x] = widen16(v); break; }
                        }
                }
            }
    }

    /* ---- the draw state ---- */
    void state_build()
    {
        State s;
        memset(&s, 0, sizeof(s));
        by_colour = false;
        const u32 prim = u32(reg[0]);
        if (prim & 0x200)
            unsup[U_CTX2]++;
        if (prim & 0x80)
            unsup[U_AA1]++;
        const u64 frame = reg[0x4C], zb = reg[0x4E], test = reg[0x47], alpha = reg[0x42], tex0 = reg[0x06], tex1 = reg[0x14], sc = reg[0x40], ofs = reg[0x18];
        const u32 fbp = u32(frame & 0x1FF);
        if (fbp != 0 && fbp != 0x70)
            unsup[U_FBP]++;
        s.target = fbp == 0x70;
        if ((zb & 0x1FF) != 0xE0)
            unsup[U_ZBP]++;
        s.sprite = (prim & 7) == 6;
        s.cwrite = u32(frame >> 32) != 0xFFFFFFFFu;
        s.zwrite = !((zb >> 32) & 1);
        s.ztst = (test >> 16) & 1 ? u8((test >> 17) & 3) : 1;
        if (!((test >> 16) & 1))
            s.zwrite = 0;
        if (test & 1)
        {
            const u32 atst = u32((test >> 1) & 7), afail = u32((test >> 12) & 3);
            s.aref = u8((test >> 4) & 0xFF);
            if (atst == 0)          /* never: the failing pixel's rule holds for all */
            {
                if (afail == 2)
                    s.cwrite = 0;
                else if (afail == 1 || afail == 3)
                    s.zwrite = 0;
                else
                    s.cwrite = s.zwrite = 0;
            }
            else if (atst != 1 && afail == 2 && !(prim & 0x10))
            {
                /* the game's clear of the depth alone: an untextured sprite whose own alpha fails the test, and a failing pixel writes its depth. One colour,
                 * one answer for the whole of it, asked again for each primitive */
                const u32 al = u32(reg[1] >> 24) & 255, ref = s.aref;
                const bool pass = atst == 2 ? al < ref : atst == 3 ? al <= ref : atst == 4 ? al == ref : atst == 5 ? al >= ref : atst == 6 ? al > ref : al != ref;
                if (!pass)
                    s.cwrite = 0;
                by_colour = true;
            }
            else if (atst != 1)
            {
                s.atst = atst == 6 ? A_GREATER : atst == 7 ? A_NOTEQUAL : atst == 5 ? A_GEQUAL : A_NONE;
                if (s.atst == A_NONE || (afail != 0 && !(afail == 1 && !s.zwrite)))
                    unsup[U_ATEST]++;
            }
        }
        if ((test >> 14) & 1)
            unsup[U_DATE]++;
        s.ofx = u16(ofs);
        s.ofy = u16(ofs >> 32);
        s.sx0 = u16(sc & 0x7FF);
        s.sx1 = u16((sc >> 16) & 0x7FF);
        s.sy0 = u16((sc >> 32) & 0x7FF);
        s.sy1 = u16((sc >> 48) & 0x7FF);
        if (prim & 0x20)
        {
            s.fog = 1;
            s.fogcol = u32(reg[0x3D] & 0xFFFFFF);
        }
        if (prim & 0x40)
        {
            /* (A - B) C / 128 + D: A, B and D are the source's colour (0), the frame's (1) or nought (2, and 3, which is no value of the GS's), C the source's alpha (0), the frame's (1) or a
             * fixed one (2). All 81 are here (mh2hw_compare steps, equations). */
            u32 abcd = u32(alpha & 0xFF);
            for (int i = 0; i < 8; i += 2)
                if ((abcd >> i & 3) == 3)
                    abcd ^= 1u << i;
            if (abcd == wrong_eq)
                abcd = (abcd & ~0x0Cu) | ((abcd >> 2 & 3) + 1) % 3 << 2;      /* B is the next of the three */
            const u32 a = abcd & 3, b = (abcd >> 2) & 3, c = (abcd >> 4) & 3, d = (abcd >> 6) & 3;
            const bool wraps = !(reg[0x46] & 1), by_sign = reg[0x49] & 1;
            const bool past = c != 2 || u8(alpha >> 32) > 128;      /* C can be over 128: a card's blender takes the frame more than once then, and NVIDIA's is over a step off in the reversed blend */
            s.cfix = c == 2;
            s.fix = c == 2 ? u8(alpha >> 32) : 0;
            if (by_sign) s.blend = B_READ;
            else if (a == b)                         /* D alone */
            {
                s.dark = d == 2;
                s.blend = d == 1 ? B_OVER : B_OPAQUE;
                if (d == 1) { s.cfix = 1; s.fix = 0; }       /* the frame keeps its colour and takes the alpha */
            }
            else if (wraps || c == 1) s.blend = B_READ;
            else if (a == 0 && b == 1 && d == 1) s.blend = B_OVER;
            else if (a == 0 && b == 2 && d == 1) s.blend = B_ADD;
            else if (a == 1 && b == 0 && d == 2 && !past) s.blend = B_REVSUB;
            else if (a == 0 && b == 2 && d == 2) s.blend = B_SRC;
            else if (a == 2 && b == 0 && d == 1) s.blend = B_SUB;
            else if (a == 2 && b == 1 && d == 1) { s.blend = B_OVER; s.dark = 1; }         /* a light that darkens: Cd (128 - C) / 128 */
            else if (a == 1 && b == 2 && d == 2 && !past) { s.blend = B_REVSUB; s.dark = 1; }       /* Cd C / 128 */
            else if (a == 2 && d == 2) { s.blend = B_OPAQUE; s.dark = 1; }                 /* never over nought */
            else s.blend = B_READ;
            if (s.blend == B_READ)
            {
                s.eq = u16(abcd | (wraps ? EQ_WRAPS : 0) | (by_sign ? EQ_BY_SIGN : 0));
                read_eq[s.eq]++;
            }
            if (s.blend == B_OVER && s.cfix && s.fix == 0x80) { s.blend = B_OPAQUE; s.cfix = 0; s.fix = 0; }
        }
        s.texid = -1;
        if (prim & 0x10)
        {
            const u32 tfx = u32((tex0 >> 35) & 3);
            s.tex = tfx == 1 ? 2 : 1;
            if (tfx > 1)
                unsup[U_TFX]++;
            s.tcc = u8((tex0 >> 34) & 1);
            s.lin = u8((tex1 >> 5) & 1);
            if (reg[0x08] & 0xF)
                unsup[U_CLAMP]++;
            if ((tex1 >> 2) & 7)
                unsup[U_MXL]++;
            if (tex_dirty)
            {
                cur_tex = texture();
                tex_dirty = false;
            }
            s.texid = cur_tex;
            if (cur_tex < 0)
                s.tex = 0;
        }
        dirty = false;
        if (have && s == cur)
            return;
        cur = s;
        have = true;
        last_target = s.target;
        Draw d;
        d.st = s;
        d.first = s.sprite ? ns : ni;
        d.count = 0;
        if (!draws.empty() && !draws.back().count)
            draws.back() = d;
        else
            draws.push_back(d);
    }

    /* Whether every pixel of a primitive has the alpha 128: its corners' colours have it (`alpha`), and so has every texel its coordinates and the filter can reach. */
    bool prim_whole(const Vtx *v, int n, bool alpha) const
    {
        const State &s = cur;
        if (s.blend != B_OVER || s.cfix)
            return false;
        if (!s.tex || !s.tcc)
            return alpha;
        if ((s.tex == 1 && !alpha) || size_t(s.texid) >= look->size())
            return false;
        const TexInfo &t = (*look)[size_t(s.texid)];
        if (t.a0 == 128 && t.a1 == 128)
            return true;
        if (t.part.empty())
            return false;
        float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
        const bool texels = s.sprite && (reg[0] >> 8 & 1);
        for (int i = 0; i < n; i++)
        {
            if (!(v[i].q > 0))
                return false;
            const float x = texels ? v[i].s : v[i].s / v[i].q * float(t.w), y = texels ? v[i].t : v[i].t / v[i].q * float(t.h);
            lo[0] = std::min(lo[0], x); lo[1] = std::min(lo[1], y);
            hi[0] = std::max(hi[0], x); hi[1] = std::max(hi[1], y);
        }
        if (!(lo[0] > -1e6f && lo[1] > -1e6f && hi[0] < 1e6f && hi[1] < 1e6f))
            return false;
        return t.whole(int(floorf(lo[0])) - 1, int(floorf(lo[1])) - 1, int(floorf(hi[0])) + 1, int(floorf(hi[1])) + 1);
    }
    /* the draw this primitive goes into: a new one of the same state where its class is another; and the tiles it may touch, for the draws that need them */
    void place(const Vtx *v, int n, bool alpha)
    {
        const bool w = runs && prim_whole(v, n, alpha);
        if (!draws.back().count)
            draws.back().whole = w;
        else if (draws.back().whole != w || (cur.blend == B_READ && cur.cwrite && meets(draws.back(), v, n)))
        {
            Draw d;
            d.st = cur;
            d.first = cur.sprite ? ns : ni;
            d.count = 0;
            d.whole = w;
            draws.push_back(d);
        }
        Draw &d = draws.back();
        /* from the frame's corner, in sixteenths */
        int x[4], y[4], x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
        for (int i = 0; i < n; i++)
        {
            x[i] = int(v[i].x) - cur.ofx;
            y[i] = int(v[i].y) - cur.ofy;
            x0 = std::min(x0, x[i]); y0 = std::min(y0, y[i]);
            x1 = std::max(x1, x[i]); y1 = std::max(y1, y[i]);
        }
        x0 = std::max(x0, cur.sx0 * 16); y0 = std::max(y0, cur.sy0 * 16);
        x1 = std::min(x1, std::min<int>(cur.sx1 + 1, Tiles::W * 16) * 16); y1 = std::min(y1, std::min<int>(cur.sy1 + 1, Tiles::H * 16) * 16);
        const bool reads = !w && cur.blend != B_OPAQUE && cur.blend != B_SRC && cur.cwrite;
        if (reads && d.tiles < 0)
        {
            d.tiles = int32_t(tiles.size());
            tiles.emplace_back();
        }
        if (x0 > x1 || y0 > y1)
            return;
        d.area += float(x1 - x0) * float(y1 - y0) / 256.0f;
        if (!reads)
            return;
        Tiles &t = tiles[size_t(d.tiles)];
        /* a pixel to spare on every side */
        const int tx0 = std::max(x0 - 16, 0) >> 8, ty0 = std::max(y0 - 16, 0) >> 8, tx1 = std::min((x1 + 16) >> 8, Tiles::W - 1), ty1 = std::min((y1 + 16) >> 8, Tiles::H - 1);
        const bool each = n == 3 && (tx1 - tx0 > 1 || ty1 - ty0 > 1);
        for (int ty = ty0; ty <= ty1; ty++)
        {
            if (!each)
            {
                t.row[ty] |= (tx1 == 31 ? ~0u : (2u << tx1) - 1) & ~((1u << tx0) - 1);
                continue;
            }
            for (int tx = tx0; tx <= tx1; tx++)
            {
                /* outside when all of the tile, a pixel wider, lies beyond one side of the triangle */
                const int64_t l = tx * 256 - 16, r = tx * 256 + 272, o = ty * 256 - 16, u = ty * 256 + 272;
                const int64_t turn = int64_t(x[1] - x[0]) * (y[2] - y[0]) - int64_t(x[2] - x[0]) * (y[1] - y[0]);
                bool out = false;
                for (int i = 0; i < 3 && !out; i++)
                {
                    const int k = i == 2 ? 0 : i + 1;
                    int64_t ex = x[k] - x[i], ey = y[k] - y[i];
                    if (turn < 0) { ex = -ex; ey = -ey; }
                    /* ex (py - yi) - ey (px - xi), at the corner where it is the largest */
                    out = ex * ((ex > 0 ? u : o) - y[i]) - ey * ((ey > 0 ? l : r) - x[i]) < 0;
                }
                if (!out)
                    t.row[ty] |= 1u << tx;
            }
        }
    }

    /* Whether the primitive may touch a pixel the draw has touched, by their boxes: such a one reads the frame as the draw has left it (B_READ). */
    static bool meets(const Draw &d, const Vtx *v, int n)
    {
        int x0 = 0xFFFF, y0 = 0xFFFF, x1 = 0, y1 = 0;
        for (int i = 0; i < n; i++)
        {
            x0 = std::min<int>(x0, v[i].x); y0 = std::min<int>(y0, v[i].y);
            x1 = std::max<int>(x1, v[i].x); y1 = std::max<int>(y1, v[i].y);
        }
        return x0 <= d.x1 + 16 && x1 + 16 >= d.x0 && y0 <= d.y1 + 16 && y1 + 16 >= d.y0;
    }
    void grow(const Vtx &v)
    {
        Draw &d = draws.back();
        d.x0 = std::min(d.x0, v.x); d.y0 = std::min(d.y0, v.y);
        d.x1 = std::max(d.x1, v.x); d.y1 = std::max(d.y1, v.y);
        d.a0 = std::min(d.a0, u8(v.rgba >> 24));
        d.a1 = std::max(d.a1, u8(v.rgba >> 24));
    }
    void put_index(u32 a, u32 b, u32 c)
    {
        if (ni + 3 > cap_i)
        {
            unsup[U_FULL]++;
            return;
        }
        ib[ni] = a;
        ib[ni + 1] = b;
        ib[ni + 2] = c;
        ni += 3;
        draws.back().count += 3;
    }
    u32 put_vertex(const Vtx &v)
    {
        if (nv >= cap_v)
        {
            unsup[U_FULL]++;
            return 0;
        }
        vb[nv] = v;
        return nv++;
    }

    void line(const Vtx &a, const Vtx &b)   /* a parallelogram one pixel wide along the line's shorter axis */
    {
        const int dx = abs(int(b.x) - int(a.x)), dy = abs(int(b.y) - int(a.y));
        Vtx p[4] = {a, a, b, b};
        if (!((reg[0] >> 3) & 1))
            p[0].rgba = p[1].rgba = b.rgba;
        for (int i = 0; i < 4; i++)
        {
            const int o = (i & 1) ? 8 : -8;
            if (dx >= dy) p[i].y = u16(p[i].y + o);
            else p[i].x = u16(p[i].x + o);
        }
        const u32 at = nv;
        place(p, 4, p[0].rgba >> 24 == 128 && p[2].rgba >> 24 == 128);
        for (int i = 0; i < 4; i++)
        {
            put_vertex(p[i]);
            grow(p[i]);
        }
        put_index(at, at + 1, at + 2);
        put_index(at + 2, at + 1, at + 3);
    }

    void sprite(const Vtx &a, const Vtx &b)
    {
        if (ns >= cap_s)
        {
            unsup[U_FULL]++;
            return;
        }
        Spr s;
        s.x0 = a.x; s.y0 = a.y; s.x1 = b.x; s.y1 = b.y;
        s.z = b.z;
        s.rgba = b.rgba;
        s.fog = b.fog;
        if ((reg[0] >> 8) & 1)
        {
            s.u0 = a.s; s.v0 = a.t; s.u1 = b.s; s.v1 = b.t;   /* already in texels: see kick */
        }
        else
        {
            const float w = float(1u << ((reg[0x06] >> 26) & 15)), h = float(1u << ((reg[0x06] >> 30) & 15));
            s.u0 = a.s / a.q * w; s.v0 = a.t / a.q * h; s.u1 = b.s / b.q * w; s.v1 = b.t / b.q * h;
        }
        const Vtx two[2] = {a, b};
        place(two, 2, b.rgba >> 24 == 128);
        sb[ns++] = s;
        grow(a);
        grow(b);
        draws.back().count++;
    }

    /* The binary digits a primitive's texture coordinates keep, found on made-up triangles against the standard renderer (mh2hw_compare steps,
     * coordinate): Q has 16; S has 15 less the binary places its greatest corner lies below the greatest Q (never more), each corner so many digits of its own, cut towards nought; and T
     * the same by itself. It decides which sixteenth of a texel a pixel takes where the coordinate lies at a border, and with the alpha test whether a leaf's pixel is there at all.
     * The answer: how many of a float's 24 digits are taken off S and T. */
    static u32 bits_of(float f) { u32 b; memcpy(&b, &f, 4); return b; }
    static u32 stq_loss(const Vtx *v, int n)
    {
        int es = 0, et = 0, eq = 0;
        for (int i = 0; i < n; i++)
        {
            es = std::max(es, int(bits_of(v[i].s) >> 23 & 255));
            et = std::max(et, int(bits_of(v[i].t) >> 23 & 255));
            eq = std::max(eq, int(bits_of(v[i].q) >> 23 & 255));
        }
        return u32(std::min(24, 9 + std::max(0, eq - es))) | u32(std::min(24, 9 + std::max(0, eq - et))) << 8;
    }
    static Vtx cut_stq(Vtx v, u32 loss)
    {
        u32 b[3];
        memcpy(b, &v.s, 12);
        b[0] = (loss & 255) >= 24 ? 0 : b[0] >> (loss & 255) << (loss & 255);
        b[1] = loss >> 8 >= 24 ? 0 : b[1] >> (loss >> 8) << (loss >> 8);
        b[2] &= 0xFFFFFF00u;
        memcpy(&v.s, b, 12);
        return v;
    }
    /* a corner in hand as the triangles take it: written when one does, and again where another cuts it otherwise */
    u32 corner(int i, u32 loss)
    {
        if (vqi[i] == ~0u || vql[i] != loss)
        {
            vqi[i] = put_vertex(cut_stq(vq[i], loss));
            vql[i] = loss;
        }
        return vqi[i];
    }
    void kick(u32 x, u32 y, u32 z, u32 fog, bool draw)
    {
        const u32 prim = u32(reg[0]), type = prim & 7;
        Vtx v;
        v.x = u16(x);
        v.y = u16(y);
        v.z = z;
        v.rgba = u32(reg[1]);
        v.fog = fog;
        if ((prim >> 8) & 1)
        {
            v.s = float(reg[3] & 0x3FFF) / 16.0f;
            v.t = float((reg[3] >> 16) & 0x3FFF) / 16.0f;
            v.q = 1.0f;
            if (type != 6)   /* triangles take normalised coordinates */
            {
                v.s /= float(1u << ((reg[0x06] >> 26) & 15));
                v.t /= float(1u << ((reg[0x06] >> 30) & 15));
            }
        }
        else
        {
            v.s = asf(u32(reg[2]));
            v.t = asf(u32(reg[2] >> 32));
            v.q = asf(u32(reg[1] >> 32));
        }
        push(v, type, draw);
    }

    inline void push(const Vtx &v, u32 type, bool draw)
    {
        n_vertices++;
        if (on_full && (nv + 8 > cap_v || ni + 8 > cap_i || ns + 1 > cap_s))
            on_full(user);
        if (vqn == 3)
        {
            if (type != 5) { vq[0] = vq[1]; vqi[0] = vqi[1]; vql[0] = vql[1]; }
            vq[1] = vq[2];
            vqi[1] = vqi[2];
            vql[1] = vql[2];
            vqn = 2;
        }
        vq[vqn] = v;
        vqi[vqn] = ~0u;
        vqn++;
        if (draw && (dirty || by_colour))
            state_build();
        if (draw && ++n_drawing == mark)
        {
            mark_state = cur;
            mark_prim = u32(reg[0]);
            mark_path = path_now;
            mark_lin = u32(reg[0x14] >> 5) & 1;
        }
        switch (type)
        {
        case 3: case 4: case 5:
            if (vqn == 3)
            {
                if (draw)
                {
                    n_kicks++;
                    drew = true;
                    place(vq, 3, v.rgba >> 24 == 128 && (!((reg[0] >> 3) & 1) || (vq[0].rgba >> 24 == 128 && vq[1].rgba >> 24 == 128)));
                    for (const Vtx &q : vq)
                        grow(q);
                    const u32 loss = stq_loss(vq, 3);
                    if (std::max(vq[0].z, std::max(vq[1].z, v.z)) >= Z_TOP && (vq[0].z != v.z || vq[1].z != v.z))
                        unsup[U_DEPTH]++;
                    if (!((reg[0] >> 3) & 1) && (vq[0].rgba != v.rgba || vq[1].rgba != v.rgba))   /* flat: the last vertex's colour */
                    {
                        Vtx a = cut_stq(vq[0], loss), b = cut_stq(vq[1], loss);
                        a.rgba = b.rgba = v.rgba;
                        const u32 ia = put_vertex(a), ibb = put_vertex(b);
                        put_index(ia, ibb, corner(2, loss));
                    }
                    else
                    {
                        const u32 ia = corner(0, loss), ibb = corner(1, loss);
                        put_index(ia, ibb, corner(2, loss));
                    }
                }
                if (type == 3)
                    vqn = 0;
            }
            break;
        case 6:
            if (vqn == 2)
            {
                if (draw)
                {
                    n_kicks++;
                    drew = true;
                    const u32 loss = (reg[0] >> 8) & 1 ? 0 : stq_loss(vq, 2);
                    sprite(loss ? cut_stq(vq[0], loss) : vq[0], loss ? cut_stq(vq[1], loss) : vq[1]);
                }
                vqn = 0;
            }
            break;
        case 1: case 2:
            if (vqn == 2)
            {
                if (draw)
                {
                    n_kicks++;
                    drew = true;
                    line(vq[0], vq[1]);
                }
                if (type == 2) { vq[0] = vq[1]; vqn = 1; }
                else vqn = 0;
            }
            break;
        default:
            if (draw)
                unsup[U_POINT]++;
            vqn = 0;
            break;
        }
    }

    /* n loops of ST, RGBAQ, XYZF2: the 3D's vertices */
    void run_stq(const u8 *d, u32 n)
    {
        const u32 type = u32(reg[0]) & 7;
        for (u32 i = 0; i < n; i++, d += 48)
        {
            Vtx v;
            memcpy(&v.s, d, 12);                         /* S, T, Q */
            u32 c[4];
            memcpy(c, d + 16, 16);
            v.rgba = (c[0] & 255) | ((c[1] & 255) << 8) | ((c[2] & 255) << 16) | (c[3] << 24);
            u32 w[4];
            memcpy(w, d + 32, 16);
            v.x = u16(w[0]);
            v.y = u16(w[1]);
            v.z = (w[2] >> 4) & 0xFFFFFF;
            v.fog = (w[3] >> 4) & 255;
            const float q = v.q;
            push(v, type, !((w[3] >> 15) & 1));
            if (i + 1 == n)
            {
                u32 qb;
                memcpy(&qb, &q, 4);
                q_latch = q;
                reg[1] = v.rgba | (u64(qb) << 32);
                memcpy(&reg[2], d, 8);
                reg[0x0A] = u64(v.fog) << 56;
            }
        }
    }

    void packed(u32 r, u64 lo, u64 hi)
    {
        switch (r)
        {
        case 0x0: write_reg(0x00, lo & 0x7FF); break;
        case 0x1:
        {
            u32 qb;
            memcpy(&qb, &q_latch, 4);
            reg[1] = (lo & 0xFF) | (((lo >> 32) & 0xFF) << 8) | ((hi & 0xFF) << 16) | (((hi >> 32) & 0xFF) << 24) | (u64(qb) << 32);
            break;
        }
        case 0x2:
            reg[2] = lo;
            q_latch = asf(u32(hi));
            break;
        case 0x3: reg[3] = (lo & 0x3FFF) | (((lo >> 32) & 0x3FFF) << 16); break;
        case 0x4: case 0xC:
        {
            const u32 f = u32((hi >> 36) & 0xFF);
            reg[0x0A] = u64(f) << 56;
            kick(u32(lo & 0xFFFF), u32((lo >> 32) & 0xFFFF), u32((hi >> 4) & 0xFFFFFF), f, r == 4 && !((hi >> 47) & 1));
            break;
        }
        case 0x5: case 0xD: kick(u32(lo & 0xFFFF), u32((lo >> 32) & 0xFFFF), u32(hi), u32(reg[0x0A] >> 56), r == 5 && !((hi >> 47) & 1)); break;
        case 0xA: reg[0x0A] = ((hi >> 36) & 0xFF) << 56; break;
        case 0xE: write_reg(u32(hi & 0xFF), lo); break;
        case 0xF: break;
        default: write_reg(r, lo); break;
        }
    }

    void write_reg(u32 a, u64 v)
    {
        a &= 0x7F;
        switch (a)
        {
        case 0x00:
            v &= 0x7FF;
            vqn = 0;
            if (reg[0] != v) { reg[0] = v; dirty = true; }
            return;
        case 0x01: case 0x02: case 0x03: case 0x0A: reg[a] = v; return;
        case 0x04: case 0x0C:
            reg[0x0A] = v & 0xFF00000000000000ull;
            kick(u32(v & 0xFFFF), u32((v >> 16) & 0xFFFF), u32((v >> 32) & 0xFFFFFF), u32(v >> 56), a == 4);
            return;
        case 0x05: case 0x0D: kick(u32(v & 0xFFFF), u32((v >> 16) & 0xFFFF), u32(v >> 32), u32(reg[0x0A] >> 56), a == 5); return;
        case 0x14: case 0x15:   /* TEX1 carries the expansion's bank; a write with bit 56 keeps the bank it replaces (the port's patch 0006) */
            if ((v >> 56) & 1) v = (v & ~(0x1FFull << 48)) | (reg[a] & (0xFFull << 48));
            if (reg[a] != v) { if ((reg[a] ^ v) >> 48) tex_dirty = true; reg[a] = v; dirty = true; }
            return;
        case 0x06:
            if (reg[a] != v) { reg[a] = v; dirty = tex_dirty = true; }
            clut_load(v);
            return;
        case 0x16:
        {
            const u64 m = (0x3FULL << 20) | (0xFFFFFFE0ULL << 32), t = (reg[6] & ~m) | (v & m);
            if (reg[6] != t) { reg[6] = t; dirty = tex_dirty = true; }
            clut_load(t);
            return;
        }
        case 0x3B: if (reg[a] != v) { reg[a] = v; dirty = tex_dirty = true; } return;
        case 0x53: reg[a] = v; xfer_start(); return;
        default:
            if (reg[a] != v) { reg[a] = v; dirty = true; }
            return;
        }
    }
};

/* ---- the recorder's file (MH2_REC_GS, "MH2GSREC1") ---------------------------------------------------------- */
struct RecFile
{
    FILE *f = nullptr;
    u64 from = 0, to = 0, state = 0;
    u32 head[4];
    std::vector<u8> buf;
    bool open(const char *path)
    {
        f = strcmp(path, "-") ? fopen(path, "rb") : stdin;
        if (!f)
            return false;
        u8 magic[16];
        u64 w[3];
        if (fread(magic, 1, 16, f) != 16 || memcmp(magic, "MH2GSREC1", 9) != 0 || fread(w, 8, 3, f) != 3)
            return false;
        from = w[0];
        to = w[1];
        state = w[2];
        return true;
    }
    bool next()
    {
        if (fread(head, 4, 4, f) != 4)
            return false;
        buf.resize(head[1]);
        return !head[1] || fread(buf.data(), 1, head[1], f) == head[1];
    }
    void close() { if (f && f != stdin) fclose(f); f = nullptr; }
};
}

#endif
