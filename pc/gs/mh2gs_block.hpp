/* The renderer's block of a save state (mh2gs.h, mh2gs_state_get), byte by byte, for a renderer that does not have
 * paraLLEl-GS's structures: our own renderer writes and reads the same block, so a state of the one is a state of
 * the other. mh2gs.cpp lays the block down with the library's own structures; mh2gs_state_test.cpp holds the numbers here
 * against them when it is compiled. Whoever changes the block, on either side, raises MH2GS_STATE_VERSION (mh2gs.h).
 * Part of the port (CC0 1.0).
 *
 *   0       the header (Header)
 *   REGS    the general registers, 64 bits each, in the order of `regs`; then the internal Q (a float) and the two
 *           palette addresses that TEX0's CLD 4 and 5 compare with
 *   PRIV    the privileged registers, each at its address: the display's in the first half, CSR and its neighbours in the second
 *   PATHS   the four GIF paths: the tag being read (128 bits), the place in its register list, the loops done
 *   CLUT    the palette memory: 512 halfwords. An entry of 32 bits has its upper half 256 further on
 *   TEX     (flag 1) the texture packs' part: for each 8 KB page of the memory how it was written last (PAGE_*), and the
 *           palette memory as uploads filled it, with a byte for each halfword that says so
 *   META    the local memory, in the GS's own order */
#ifndef MH2GS_BLOCK_HPP
#define MH2GS_BLOCK_HPP

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mh2gs.h"

namespace mh2gs_block
{
struct Header
{
    char magic[8];
    uint32_t version, abi;
    uint32_t vram_size, flags;
    uint32_t regs_size, priv_size, path_size, clut_size, tex_size;
    uint32_t total;          /* META + vram_size */
    uint64_t hash;           /* of the bytes after the header */
    uint8_t pad[72];
};
struct Reg { uint8_t number; uint16_t at; };     /* a register's number, and its place in the section */
struct Path { uint64_t tag, regs; uint32_t reg, loop; };

static const char MAGIC[9] = "MH2GSST1";
enum : uint32_t
{
    FLAG_TEXTURES = 1,
    REGS_BYTES = 352, PRIV_BYTES = 8192, PATH_BYTES = 24, CLUT_BYTES = 1024,
    REGS = 128, PRIV = 480, PATHS = 8672, CLUT = 8768, TEX = 9792, META = 16384,
    AT_Q = 336, AT_CBP = 340,                    /* in the registers' section */
    PAGE_BYTES = 8192, PAGE_NEVER = 0, PAGE_UPLOADED = 1, PAGE_DRAWN = 2,
    DRAWN_PAGES = 3 * 112,                       /* the two frames and the depth, 512 x 448 words each */
    CLUT_HALVES = 512, CLUT_UPPER = 256
};
static constexpr Reg regs[] = {
    /* context 1, context 2 */
    {0x06, 0}, {0x14, 8}, {0x08, 16}, {0x18, 24}, {0x34, 32}, {0x36, 40}, {0x40, 48}, {0x42, 56}, {0x47, 64}, {0x4A, 72}, {0x4C, 80}, {0x4E, 88},
    {0x07, 96}, {0x15, 104}, {0x09, 112}, {0x19, 120}, {0x35, 128}, {0x37, 136}, {0x41, 144}, {0x43, 152}, {0x48, 160}, {0x4B, 168}, {0x4D, 176}, {0x4F, 184},
    /* PRIM, RGBAQ, ST, UV, FOG, PRMODECONT, TEXCLUT, TEXA, FOGCOL, DIMX, DTHE, COLCLAMP, PABE */
    {0x00, 192}, {0x01, 200}, {0x02, 208}, {0x03, 216}, {0x0A, 224}, {0x1A, 232}, {0x1C, 240}, {0x3B, 248}, {0x3D, 256}, {0x44, 264}, {0x45, 272}, {0x46, 280}, {0x49, 288},
    /* BITBLTBUF, TRXPOS, TRXREG, TRXDIR, SCANMSK */
    {0x50, 296}, {0x51, 304}, {0x52, 312}, {0x53, 320}, {0x22, 328}};

static_assert(sizeof(Header) == REGS && sizeof(Path) == PATH_BYTES, "the block's own structures");
static_assert(PRIV == REGS + REGS_BYTES && PATHS == PRIV + PRIV_BYTES && CLUT >= PATHS + 4 * PATH_BYTES && TEX == CLUT + CLUT_BYTES, "the sections");

constexpr uint32_t at_of(uint32_t number)      /* a register's place in its section */
{
    for (const Reg &r : regs)
        if (r.number == number)
            return r.at;
    return ~0u;
}
inline uint32_t tex_bytes(uint32_t vram_size) { return vram_size / PAGE_BYTES + 2 * CLUT_HALVES + CLUT_HALVES; }

/* The texture packs' part for a block that has none (no packs were on, or the renderer keeps no such notes): all but the frames and the depth came from the game's uploads. */
inline void make_tex(uint8_t *tex, const uint8_t *clut, uint32_t vram_size)
{
    const uint32_t pages = vram_size / PAGE_BYTES;
    for (uint32_t p = 0; p < pages; p++)
        tex[p] = p < DRAWN_PAGES ? PAGE_DRAWN : PAGE_UPLOADED;
    memcpy(tex + pages, clut, 2 * CLUT_HALVES);
    memset(tex + pages + 2 * CLUT_HALVES, 1, CLUT_HALVES);
}

/* FNV-1a over 64-bit words (n is a multiple of 8) */
inline uint64_t hash(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i + 8 <= n; i += 8)
    {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    return h;
}

/* the header of a finished block */
inline void seal(uint8_t *out, uint32_t vram_size, uint32_t flags)
{
    Header h;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, MAGIC, 8);
    h.version = MH2GS_STATE_VERSION;
    h.abi = MH2GS_ABI_VERSION;
    h.vram_size = vram_size;
    h.flags = flags;
    h.regs_size = REGS_BYTES;
    h.priv_size = PRIV_BYTES;
    h.path_size = PATH_BYTES;
    h.clut_size = CLUT_BYTES;
    h.tex_size = flags & FLAG_TEXTURES ? tex_bytes(vram_size) : 0;
    h.total = META + vram_size;
    h.hash = hash(out + REGS, h.total - REGS);
    memcpy(out, &h, sizeof(h));
}

/* 0, or the MH2GS_STATE_* code that a block of LEN bytes is refused with by a renderer of VRAM_SIZE bytes */
inline int check(const uint8_t *in, size_t len, uint32_t vram_size)
{
    Header h;
    if (!in || len < META)
        return MH2GS_STATE_BAD;
    memcpy(&h, in, sizeof(h));
    if (memcmp(h.magic, MAGIC, 8) || h.version != MH2GS_STATE_VERSION || h.abi != MH2GS_ABI_VERSION || h.regs_size != REGS_BYTES || h.priv_size != PRIV_BYTES ||
        h.path_size != PATH_BYTES || h.clut_size != CLUT_BYTES || h.tex_size != (h.flags & FLAG_TEXTURES ? tex_bytes(h.vram_size) : 0) || h.total != len ||
        h.total != META + size_t(h.vram_size))
        return MH2GS_STATE_BAD;
    if (h.vram_size != vram_size)
        return MH2GS_STATE_MISMATCH;
    return hash(in + REGS, len - REGS) == h.hash ? 0 : MH2GS_STATE_BAD;
}
}

#endif
