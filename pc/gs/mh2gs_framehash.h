/* The hash of a frame's words as the GS keeps them (development builds: --gs-hash with MH2_HASH_FRAME=1, the probe, the stand-in renderer).
 * Plain C, header only; part of the port (CC0 1.0).
 *
 * PSMCT32 frame memory: a page is 64 x 32 words (2048 words, 8 KB), a block 8 x 8 words (64), a column 8 x 2 words (16). The frame's FBP is a
 * page number and FBW its width in 64-word pages. mh2gs_ct32_index gives a word's place in the memory; the hash is the 64-bit FNV-1a of the
 * words in row order, each word as four bytes, least significant first (the host's hash of a picture, over words). */
#ifndef MH2GS_FRAMEHASH_H
#define MH2GS_FRAMEHASH_H

#include <stddef.h>
#include <stdint.h>

static inline size_t mh2gs_ct32_index(uint32_t fbp, uint32_t fbw, uint32_t x, uint32_t y)
{
    static const uint8_t blk[4][8] = { { 0, 1, 4, 5, 16, 17, 20, 21 }, { 2, 3, 6, 7, 18, 19, 22, 23 },
                                       { 8, 9, 12, 13, 24, 25, 28, 29 }, { 10, 11, 14, 15, 26, 27, 30, 31 } };
    static const uint8_t col[2][8] = { { 0, 1, 4, 5, 8, 9, 12, 13 }, { 2, 3, 6, 7, 10, 11, 14, 15 } };
    size_t page = (size_t)fbp + (size_t)(y / 32) * fbw + (x / 64);
    return page * 2048 + (size_t)blk[(y % 32) / 8][(x % 64) / 8] * 64 + (size_t)((y % 8) / 2) * 16 + col[y & 1][x & 7];
}

static inline uint64_t mh2gs_fnv_word(uint64_t h, uint32_t w)
{
    for (int k = 0; k < 4; k++)
        h = (h ^ ((w >> (8 * k)) & 0xFF)) * 1099511628211ull;
    return h;
}

/* the hash of width x height words of the frame at FBP with FBW, from the memory's words */
static inline uint64_t mh2gs_frame_hash_ct32(const uint32_t *mem, uint32_t fbp, uint32_t fbw, uint32_t width, uint32_t height)
{
    uint64_t h = 1469598103934665603ull;
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++)
            h = mh2gs_fnv_word(h, mem[mh2gs_ct32_index(fbp, fbw, x, y)]);
    return h;
}

/* the same from the words in row order (width words a row) */
static inline uint64_t mh2gs_frame_hash_rows(const uint32_t *rows, uint32_t width, uint32_t height)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < (size_t)width * height; i++)
        h = mh2gs_fnv_word(h, rows[i]);
    return h;
}

#endif
