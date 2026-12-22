/*
 * The option menu_stick (--menu-stick): the left stick gives the D-pad's four directions where the field's
 * controls are not in force. pal_menustick.h has the design; this file keeps its own copy of the staleness rule of pal_ctl.c,
 * so that the Frontier controls preset is not touched.
 */
#include "pal_menustick.h"

#define MS_P_RIGHT 0   /* the pressure slots of the four directions (libpad2's order: right, left, up, down first) */
#define MS_P_LEFT 1
#define MS_P_UP 2
#define MS_P_DOWN 3

static s32 sOn;

static struct {
    u32 seq;      /* the store's count at the last call */
    u64 seqAt;    /* the VBlank at which the count was last seen to change */
    u8 seqSeen;   /* the count has been seen once */
    u8 latch;     /* the stick was off rest in free play, or pushed when the context changed: nothing is added until it has come back to rest */
    u16 dir;      /* the direction the stick gives now: one of the four PAL_CTL_ bits, or 0 */
} st;

void PalMenuStick_Reset(void)
{
    st.seq = 0;
    st.seqAt = 0;
    st.seqSeen = 0;
    st.latch = 0;
    st.dir = 0;
}

void PalMenuStick_Set(s32 on)
{
    sOn = on != 0;
    PalMenuStick_Reset();
}

s32 PalMenuStick_IsOn(void)
{
    return sOn;
}

/* The stick as one direction at a time: the byte's distance from rest on each axis, the larger axis winning (the vertical one when the
 * two are equal, as the launcher's stick), 0x80 at rest, small values up and left. big is the larger distance; the direction is
 * returned as the D-pad bit. The byte 0 is 128 from rest and the byte 255 is 127: both are over the threshold. */
static void StickRead(const PalCtlPad *pad, s32 *big, u16 *bit)
{
    s32 dx = (s32)pad->lx - 0x80;
    s32 dy = (s32)pad->ly - 0x80;
    s32 ax = dx < 0 ? -dx : dx;
    s32 ay = dy < 0 ? -dy : dy;
    if (ax > ay) {
        *big = ax;
        *bit = dx < 0 ? PAL_CTL_LEFT : PAL_CTL_RIGHT;
    } else {
        *big = ay;
        *bit = dy < 0 ? PAL_CTL_UP : PAL_CTL_DOWN;
    }
}

static s32 SlotOf(u16 bit)
{
    return bit == PAL_CTL_LEFT ? MS_P_LEFT : bit == PAL_CTL_RIGHT ? MS_P_RIGHT : bit == PAL_CTL_UP ? MS_P_UP : MS_P_DOWN;
}

void PalMenuStick_Run(const PalCtlCtx *ctx, u64 now, PalCtlPad *pad)
{
    s32 big, free;
    u16 bit;

    if (!sOn) {
        return;
    }
    if (ctx != 0 && (!st.seqSeen || ctx->seq != st.seq)) {
        st.seq = ctx->seq;
        st.seqAt = now;
        st.seqSeen = 1;
    }
    free = ctx != 0 && ctx->set && (ctx->locked == 0 || ctx->locked == PAL_CTL_TOWN) && now >= st.seqAt &&
           now - st.seqAt <= PAL_MS_STALE;
    StickRead(pad, &big, &bit);
    if (free) {
        /* the field's and the town's free play: the pad is not touched; a stick off rest is noted */
        st.dir = 0;
        st.latch = big >= PAL_MS_OFF;
        return;
    }
    if (st.latch) {
        if (big < PAL_MS_OFF) {
            st.latch = 0;
        }
        st.dir = 0;
        return;
    }
    /* the direction held: on at PAL_MS_ON, off under PAL_MS_OFF, and changed to the other axis's only at PAL_MS_ON again */
    if (st.dir == 0) {
        if (big >= PAL_MS_ON) {
            st.dir = bit;
        }
    } else if (big < PAL_MS_OFF) {
        st.dir = 0;
    } else if (bit != st.dir && big >= PAL_MS_ON) {
        st.dir = bit;
    }
    /* the player's own D-pad wins: with any of its four bits already there nothing is added */
    if (st.dir != 0 && (pad->buttons & (PAL_CTL_UP | PAL_CTL_DOWN | PAL_CTL_LEFT | PAL_CTL_RIGHT)) == 0) {
        pad->buttons |= st.dir;
        pad->pressure[SlotOf(st.dir)] = 255;
    }
}

s32 PalMenuStick_Option(s32 argc, char **argv, s32 i)
{
    const char *a, *b = "--menu-stick";
    if (i >= argc) {
        return 0;
    }
    a = argv[i];
    while (*a && *a == *b) {
        a++;
        b++;
    }
    if (*a != *b) {
        return 0;
    }
    PalMenuStick_Set(1);
    return 1;
}
