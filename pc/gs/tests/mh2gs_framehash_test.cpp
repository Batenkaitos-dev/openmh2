/* The FRAME hash's word order (mh2gs_framehash.h): where the GS keeps the words of a 32-bit frame, and that the hash of the memory equals the hash of the
 * same words in row order. No graphics card needed. Part of the port (CC0 1.0).
 *   mh2gs_framehash_test           the checks
 *   mh2gs_framehash_test control   the control: one word of the memory changed before its hash is compared with the rows' (the test must fail) */
#include <cstdio>
#include <cstring>
#include <vector>

#include "../mh2gs_framehash.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(int argc, char **argv)
{
    const bool control = argc > 1 && !strcmp(argv[1], "control");
    const uint32_t fbp = 5, fbw = 8, W = 512, H = 448;

    /* places the GS's own tables give (block 1 is 8 words on, block 2 two block rows down, block 4 the fifth of the first row, a column 16 words) */
    CHECK(mh2gs_ct32_index(0, 8, 0, 0) == 0);
    CHECK(mh2gs_ct32_index(0, 8, 1, 0) == 1);
    CHECK(mh2gs_ct32_index(0, 8, 0, 1) == 2);
    CHECK(mh2gs_ct32_index(0, 8, 2, 0) == 4);
    CHECK(mh2gs_ct32_index(0, 8, 7, 1) == 15);
    CHECK(mh2gs_ct32_index(0, 8, 0, 2) == 16);
    CHECK(mh2gs_ct32_index(0, 8, 0, 6) == 48);
    CHECK(mh2gs_ct32_index(0, 8, 8, 0) == 64);
    CHECK(mh2gs_ct32_index(0, 8, 0, 8) == 128);
    CHECK(mh2gs_ct32_index(0, 8, 16, 0) == 256);
    CHECK(mh2gs_ct32_index(0, 8, 32, 0) == 16 * 64);
    CHECK(mh2gs_ct32_index(0, 8, 0, 16) == 8 * 64);
    CHECK(mh2gs_ct32_index(0, 8, 56, 24) == 31 * 64);
    CHECK(mh2gs_ct32_index(0, 8, 64, 0) == 2048);
    CHECK(mh2gs_ct32_index(0, 8, 0, 32) == 8 * 2048);
    CHECK(mh2gs_ct32_index(fbp, fbw, 0, 0) == size_t(fbp) * 2048);

    /* every word of the frame has a place of its own, and the frame fills its pages exactly */
    std::vector<uint8_t> seen(size_t(112) * 2048, 0);
    size_t lo = size_t(-1), hi = 0;
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++)
        {
            size_t i = mh2gs_ct32_index(fbp, fbw, x, y);
            if (i < lo) lo = i;
            if (i > hi) hi = i;
            if (i >= size_t(fbp) * 2048 && i < size_t(fbp + 112) * 2048)
                seen[i - size_t(fbp) * 2048]++;
        }
    size_t holes = 0, twice = 0;
    for (uint8_t v : seen)
    {
        holes += v == 0;
        twice += v > 1;
    }
    CHECK(lo == size_t(fbp) * 2048 && hi == size_t(fbp + 112) * 2048 - 1);
    CHECK(holes == 0 && twice == 0);

    /* the memory made from rows, hashed in memory order of the frame, equals the rows' hash */
    std::vector<uint32_t> rows(size_t(W) * H), mem(size_t(fbp + 112) * 2048, 0xDEADBEEFu);
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++)
            rows[size_t(y) * W + x] = (y * 7919u + x * 104729u) ^ 0xA5A5A5A5u;
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++)
            mem[mh2gs_ct32_index(fbp, fbw, x, y)] = rows[size_t(y) * W + x];
    if (control)
        mem[mh2gs_ct32_index(fbp, fbw, 300, 200)] ^= 1;   /* the control: one word differs */
    uint64_t hr = mh2gs_frame_hash_rows(rows.data(), W, H), hm = mh2gs_frame_hash_ct32(mem.data(), fbp, fbw, W, H);
    printf("rows %016llx memory %016llx\n", (unsigned long long)hr, (unsigned long long)hm);
    CHECK(hr == hm);

    /* one byte of the first word through the hash: FNV-1a of the four bytes, least significant first */
    uint64_t h = 1469598103934665603ull;
    const unsigned char b[4] = {0x78, 0x56, 0x34, 0x12};
    for (int k = 0; k < 4; k++)
        h = (h ^ b[k]) * 1099511628211ull;
    CHECK(mh2gs_fnv_word(1469598103934665603ull, 0x12345678u) == h);

    printf(failures ? "framehash: %d failure(s)\n" : "framehash: all checks passed\n", failures);
    return failures ? 1 : 0;
}
