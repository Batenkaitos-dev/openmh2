#pragma once
/* MH2GS_STASHCHK (development builds): the stash put aside after the speculative draw of a step's real chain is compared with the state the real chain's draw for good left.
 * The renderer's patch (0010) hands the page hashes (every slice) of the state before the real chain (pre), after it (post) and of the stash, the stash's pages (a bit each
 * in one slice) and the two CLUT instances. This is the comparison, with no renderer in it (tests/stashchk_test.cpp).
 *   set_eq / set_ne     pages of the stash's set (every slice) where the stash equals / differs from the state after the real draw (K1, K2's pages)
 *   set_ne_pre          of those that differ: the stash holds the page as it was before the real chain (the speculation left it, the real draw wrote it)
 *   set_unchanged       pages of the set the real draw left as they were
 *   out_changed         pages outside the set the real draw changed: the stash lacks them (K1: the real draw wrote a page the speculation did not)
 *   clut_equal          the CLUT instance of the stash against the one in use after the real draw (K3) */
#include <cstdint>
#include <cstring>
#include <vector>

struct StashChkResult
{
    bool valid = false;
    uint32_t slices = 0, set_pages = 0;   /* set_pages: pages of the set in one slice */
    uint64_t set_eq = 0, set_ne = 0, set_ne_pre = 0, set_unchanged = 0, out_changed = 0;
    int64_t first_ne = -1, first_out = -1;   /* slice * pages_per_slice + page */
    bool clut_equal = false;
    bool bad() const { return !valid || set_ne || out_changed || !clut_equal; }
};

static inline StashChkResult stashchk_compare(const std::vector<uint64_t> &pre, const std::vector<uint64_t> &post, const std::vector<uint64_t> &stash,
                                              const std::vector<uint32_t> &bits, uint32_t pages_per_slice, const uint8_t *clut_live, const uint8_t *clut_stash, size_t clut_bytes)
{
    StashChkResult r;
    if (!pages_per_slice || pre.size() != post.size() || pre.size() != stash.size() || pre.empty() || pre.size() % pages_per_slice)
        return r;
    r.slices = uint32_t(pre.size() / pages_per_slice);
    for (uint32_t s = 0; s < r.slices; s++)
    {
        for (uint32_t p = 0; p < pages_per_slice; p++)
        {
            const size_t idx = size_t(s) * pages_per_slice + p;
            const bool in_set = p / 32 < bits.size() && ((bits[p / 32] >> (p % 32)) & 1);
            if (s == 0)
                r.set_pages += in_set;
            if (in_set)
            {
                if (stash[idx] == post[idx])
                    r.set_eq++;
                else
                {
                    r.set_ne++;
                    r.set_ne_pre += stash[idx] == pre[idx];
                    if (r.first_ne < 0)
                        r.first_ne = int64_t(idx);
                }
                r.set_unchanged += post[idx] == pre[idx];
            }
            else if (post[idx] != pre[idx])
            {
                r.out_changed++;
                if (r.first_out < 0)
                    r.first_out = int64_t(idx);
            }
        }
    }
    r.clut_equal = std::memcmp(clut_live, clut_stash, clut_bytes) == 0;
    r.valid = true;
    return r;
}

/* What a step does at its tail with the stash it took (or took none): MH2GS_STASH puts it back and draws nothing; MH2GS_STASHCHK checks it and draws the real chain for good as
 * always; a step without a stash draws. The first form of the tail put the check where the stash is put back (tests/stashchk_test.cpp holds the choice). */
enum StashStep { STASH_DRAW, STASH_COMMIT, STASH_CHECK };
static inline StashStep stashchk_step(bool on, bool chk, bool stashed)
{
    if (!stashed)
        return STASH_DRAW;
    if (on)
        return STASH_COMMIT;
    return chk ? STASH_CHECK : STASH_DRAW;
}
