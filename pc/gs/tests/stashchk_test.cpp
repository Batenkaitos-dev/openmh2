/* The comparison of MH2GS_STASHCHK (stashchk.hpp), without a renderer: a stash equal to what the real draw left is clean; a page of the set that differs (and one that holds the page as
 * it was before the chain), a page outside the set the real draw changed, a CLUT that differs and a size that does not fit are each found and counted. Built with STASHCHK_CONTROL
 * the stash is made to differ from the real draw, and the check that it is clean must fail: the control. The tail's choice (stashchk_step) has its own, STASHCHK_STEP_CONTROL,
 * which asks for the first form's placement (the check where the stash is put back). */
#include <cstdio>
#include "stashchk.hpp"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("stashchk_test: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main()
{
    const uint32_t pps = 64;   /* pages in a slice */
    const uint32_t slices = 3;
    std::vector<uint64_t> pre(pps * slices), post, stash;
    for (size_t i = 0; i < pre.size(); i++)
        pre[i] = 1000 + i;
    std::vector<uint32_t> bits(pps / 32, 0);
    bits[0] = 0x0000000Fu;   /* pages 0 to 3 */
    bits[1] = 0x00000001u;   /* page 32 */
    uint8_t clut_a[1024] = {}, clut_b[1024] = {};
    post = pre;
    for (uint32_t s = 0; s < slices; s++)
        for (uint32_t p : { 0u, 1u, 32u })
            post[s * pps + p] += 7;   /* the real draw wrote pages 0, 1 and 32; pages 2 and 3 are in the set and stay as they were */
    stash = post;
    {
        StashChkResult r = stashchk_compare(pre, post, stash, bits, pps, clut_a, clut_b, sizeof clut_a);
        CHECK(r.valid && !r.bad());
        CHECK(r.slices == slices && r.set_pages == 5 && r.set_eq == 5 * slices && r.set_ne == 0 && r.out_changed == 0);
        CHECK(r.set_unchanged == 2 * slices);
    }
#ifdef STASHCHK_CONTROL
    stash[pps + 1] ^= 1;   /* the control: a page of the stash differs, and the line below says it is clean */
    CHECK(!stashchk_compare(pre, post, stash, bits, pps, clut_a, clut_b, sizeof clut_a).bad());
#else
    {
        std::vector<uint64_t> st = post;
        st[pps + 1] ^= 1;   /* slice 1, page 1: differs from both */
        st[2 * pps + 32] = pre[2 * pps + 32];   /* slice 2, page 32: the speculation left it as it was */
        StashChkResult r = stashchk_compare(pre, post, st, bits, pps, clut_a, clut_b, sizeof clut_a);
        CHECK(r.valid && r.bad() && r.set_ne == 2 && r.set_ne_pre == 1 && r.first_ne == int64_t(pps + 1));
    }
    {
        std::vector<uint64_t> po = post;
        po[pps + 40] += 1;   /* a page outside the set the real draw changed */
        StashChkResult r = stashchk_compare(pre, po, stash, bits, pps, clut_a, clut_b, sizeof clut_a);
        CHECK(r.bad() && r.out_changed == 1 && r.first_out == int64_t(pps + 40) && r.set_ne == 0);
    }
    {
        clut_b[17] = 5;
        StashChkResult r = stashchk_compare(pre, post, stash, bits, pps, clut_a, clut_b, sizeof clut_a);
        CHECK(r.valid && r.bad() && !r.clut_equal && r.set_ne == 0 && r.out_changed == 0);
        clut_b[17] = 0;
    }
    {
        std::vector<uint64_t> shorter(stash.begin(), stash.end() - 1);
        CHECK(!stashchk_compare(pre, post, shorter, bits, pps, clut_a, clut_b, sizeof clut_a).valid);
        CHECK(!stashchk_compare(pre, post, stash, bits, 0, clut_a, clut_b, sizeof clut_a).valid);
        CHECK(stashchk_compare(pre, post, shorter, bits, pps, clut_a, clut_b, sizeof clut_a).bad());   /* a result that is not valid is never clean */
    }
#endif
    /* the tail's choice: with MH2GS_STASH the stash is put back, with MH2GS_STASHCHK alone it is checked and the chain is drawn for good, a step without a stash draws */
#ifdef STASHCHK_STEP_CONTROL
    CHECK(stashchk_step(false, true, true) == STASH_COMMIT);   /* the first form's placement: the check where the stash is put back */
#else
    CHECK(stashchk_step(false, true, true) == STASH_CHECK);
    CHECK(stashchk_step(true, false, true) == STASH_COMMIT);
    CHECK(stashchk_step(true, true, true) == STASH_COMMIT);   /* both set: STASH wins (the port keeps chk off then) */
    CHECK(stashchk_step(false, true, false) == STASH_DRAW);
    CHECK(stashchk_step(true, false, false) == STASH_DRAW);
    CHECK(stashchk_step(false, false, true) == STASH_DRAW);
#endif
    if (failures)
        return 1;
    printf("stashchk_test: ok\n");
    return 0;
}
