#ifndef PAL_LOWPLAN_H
#define PAL_LOWPLAN_H
/*
 * Where an allocation of the content core's low pool lies (pal_mem.c, Pal_LowAlloc): in the pool, in the pool's overflow, or nowhere.
 * One block, the load buffers of the pack's areas, is larger than the overflow and is taken only at the first load of such an area. Its room is
 * pledged from the start (Pal_LowPledge): an allocation that would eat into it goes to the overflow. Without the pledge a quest begun in the village
 * took the monsters' data and the sound windows first, and the pool had no room for the block (2026-12-24). Where the pool has room for both,
 * everything lies where it lay without the pledge. An allocation the overflow has no room for takes the pool as before.
 * Included by pal_mem.c and by the test of the rule.
 */
enum { LOW_IN_POOL, LOW_IN_OVER, LOW_NOWHERE };

/* N, POOLFREE, OVERFREE and PLEDGE in bytes, whole pages; OVERFREE is 0 when the overflow is not mapped. */
static int LowPlan_Place(unsigned int n, unsigned int poolFree, unsigned int overFree, unsigned int pledge)
{
    if (n <= poolFree && poolFree - n >= pledge) {
        return LOW_IN_POOL;
    }
    if (n <= overFree) {
        return LOW_IN_OVER;
    }
    return n <= poolFree ? LOW_IN_POOL : LOW_NOWHERE;
}
#endif
