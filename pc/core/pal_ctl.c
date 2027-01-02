/*
 * The Frontier controls preset's translator: see pal_ctl.h.
 *
 * One call a VBlank, on the pad the game is about to be given. The state kept between calls is small: the buttons of the last
 * call, the buttons that are Dos's own until let go, how long Triangle, Circle and L1 have been down, and which of the two face
 * buttons a chord has used.
 */
#include "pal_ctl.h"
#include "host.h"
#include "player.h"

PalCtlCtx gPalCtlCtx;

static u32 sSeq;      /* the store count at the last call that saw it change */
static u64 sSeqAt;    /* the VBlank of that call */
static s32 sSeqSeen;  /* sSeq is valid */
static s32 sWasField; /* the last call was the field's play */


#define CTL_NOLOCK(c) 0

/* The rows of the client's second layout (Handheld), in Dos's weapon type order: 0 great sword, 1 heavy bowgun, 2 hammer, 3 lance, 4 sword and shield,
 * 5 light bowgun, 6 dual swords, 7 long sword, 8 hunting horn, 9 gunlance, 10 bow. Each action is the push of the right stick (or R3) that the client's reader of
 * the weapon takes for the same move as the button. What the hunter's state changes in a row is in Drawn and Away. */
#define N PAL_CTL_A_NONE
#define U PAL_CTL_A_UP
#define D PAL_CTL_A_DOWN
#define L PAL_CTL_A_LEFT
#define R PAL_CTL_A_RIGHT
#define K PAL_CTL_A_R3
#define G PAL_CTL_A_R1

static const PalCtlRow sRows[PAL_CTL_TYPES] = {
    /*            drawn: tri cir both sel | away: tri, with R1, both, both with R1 | flags */
    /* 0  GS  */ {D, L, R, K, L, D, R, G, PAL_CTL_F_TRI_STAYS | PAL_CTL_F_AWAY_BOTH_WALKING},
    /* 1  HBG */ {D, K, U, N, U, U, N, D, PAL_CTL_F_GUN},
    /* 2  HAM */ {U, D, N, N, U, U, N, G, 0},
    /* 3  LAN */ {U, D, K, N, U, U, D, G, PAL_CTL_F_AWAY_BOTH},
    /* 4  SNS */ {U, R, D, N, U, U, N, G, 0},
    /* 5  LBG */ {D, K, U, N, U, U, N, D, PAL_CTL_F_GUN},
    /* 6  DS  */ {U, R, D, N, U, U, N, G, 0},
    /* 7  LS  */ {U, K, D, N, U, U, N, G, 0},
    /* 8  HRN */ {L, D, U, N, U, U, N, G, 0},
    /* 9  GL  */ {U, K, D, N, U, U, D, G, PAL_CTL_F_AWAY_BOTH_WALKING},
    /* 10 BOW */ {D, U, K, N, D, D, N, U, PAL_CTL_F_TRI_STAYS},
};

/* The horn in a play stance: the notes (Triangle up, Circle right, both down; Square, the left note, is read apart). */
static const PalCtlRow sHornStance = {U, R, D, N, N, N, N, N, 0};

#undef N
#undef U
#undef D
#undef L
#undef R
#undef K
#undef G

/* The states of PL_GROUP_WEAPON (1) in which the horn reads its notes (HuntingHorn_PlayInput): the stances 0 to 7 (the blends and the
 * four notes) and the three that enter the down stance from a swing. */
s32 PalCtl_HornStance(u32 state)
{
    u32 s = state & 0xFF;
    if ((state >> 8) != 1) {
        return 0;
    }
    return s <= 0x07 || s == 0x16 || s == 0x24 || s == 0x27;
}

const PalCtlRow *PalCtl_StanceRow(void)
{
    return &sHornStance;
}

/* The buttons that are the translator's (the others pass through untouched). R1 is not kept for Dos when the field's play comes back: held through a change of area it runs on. */
#define TRANSLATED (PAL_CTL_TRIANGLE | PAL_CTL_CIRCLE | PAL_CTL_SELECT | PAL_CTL_R3 | PAL_CTL_L2 | PAL_CTL_SQUARE)

#define ITEM_CALLS 2   /* the item's Square and R1 are given for this many calls at least: the game reads the pad every second VBlank */
#define TAP_CALLS 2    /* and a short press that counts as it is let go (L1's camera, a bowgun's scope) for this many */
#define PUSH 37   /* Dos reads a stick as pushed from 37 (Pad_StickDirBits) */

static s32 sOn;
static u32 sAskStep;     /* the last step of the game that asked for the item button (the store's count) */
static s32 sAskBefore;   /* the step before that one asked too */
static s32 sItemFromGuard;   /* the game's part of the preset: the sword and shield's guard takes the item button (Pal_ItemFromGuard) */

static struct {
    u16 prev;        /* the physical buttons at the last call */
    u16 latch;       /* buttons held from before the context became play: Dos's own until let go */
    u16 drop;        /* buttons the preset was translating when the context went: ignored, and withheld, until let go */
    u8 press[2];     /* Triangle, Circle: B_UP to B_USED */
    u8 age[2];       /* calls since the press began (stops at 255) */
    u8 act[2];       /* the move of the press */
    u8 both;         /* both are held as one input: its move */
    u8 circle;       /* the weapon away: calls left of Dos's Circle */
    u8 selage;       /* calls Select has been held (stops at 255) */
    u8 pairDead;     /* both are no input until the two are let go */
    u8 last;         /* the move given at the last call, and for how many calls in a row (stops at 255) */
    u8 run;
    u8 idle;         /* calls since the drawn idle or walk began (stops at 255; 0 outside it) */
    u8 l1age;        /* calls L1, and R1, have been held (stop at 255) */
    u8 r1age;
    u8 r1both;       /* the long sword, the weapon away: both were down on R1 a call ago */
    u8 spirit;       /* the long sword: calls since R1 (the weapon away: both on R1) went down where it counts, 0 none */
    u8 r1own;        /* the weapon away: this press of R1 is Dos's R1 and not the run */
    u8 away;         /* a bowgun: this press of R1 puts it away */
    u8 map;          /* L2 and the D-pad's up are held as the map's button */
    u8 camera;       /* calls left of L1's camera, and of the scope's button */
    u8 scope;
    u8 sqsh;         /* the sword and shield: this Square press is the sheathe (Dos's Circle); Square withheld until let go */
    u8 sqitem;       /* the sword and shield: this Square press, made while R1 was held, is the item: the calls it has been given (stops at ITEM_CALLS) */
} st;

const PalCtlRow *PalCtl_Row(s32 type)
{
    if (type < 0 || type >= PAL_CTL_TYPES) {
        return 0;
    }
    return &sRows[type];
}

void PalCtl_Set(s32 on)
{
    sOn = on != 0;
    PalCtl_Reset();
}

s32 PalCtl_IsOn(void)
{
    return sOn;
}

void PalCtl_Start(void)
{
    sItemFromGuard = sOn;
}

s32 Pal_ItemFromGuard(void)
{
    return sItemFromGuard;
}

s32 Pal_ItemAsked(void)
{
    if (gPalCtlCtx.seq != sAskStep) {   /* (the store's count rises once a step: the guard raised in the idle's step asks in the same one) */
        sAskBefore = gPalCtlCtx.seq == sAskStep + 1;
        sAskStep = gPalCtlCtx.seq;
    }
    return sAskBefore;
}

static s32 StrEq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

s32 PalCtl_Option(s32 argc, char **argv, s32 i)
{
    if (i < argc && StrEq(argv[i], "--frontier-controls")) {
        PalCtl_Set(1);
        return 1;
    }
    return 0;
}

void PalCtl_Reset(void)
{
    sWasField = 0;
    u32 i;
    u8 *p = (u8 *)&st;
    for (i = 0; i < sizeof(st); i++) {
        p[i] = 0;
    }
}

static void Stick(PalCtlPad *pad, s32 act)
{
    switch (act) {
    case PAL_CTL_A_UP:
        pad->rx = 0x80;
        pad->ry = 0x00;
        break;
    case PAL_CTL_A_DOWN:
        pad->rx = 0x80;
        pad->ry = 0xFF;
        break;
    case PAL_CTL_A_LEFT:
        pad->rx = 0x00;
        pad->ry = 0x80;
        break;
    case PAL_CTL_A_RIGHT:
        pad->rx = 0xFF;
        pad->ry = 0x80;
        break;
    default:
        break;
    }
}

static void Give(PalCtlPad *pad, u16 bit, s32 slot)
{
    pad->buttons |= bit;
    if (slot >= 0) {
        pad->pressure[slot] = 255;
    }
}

static void Withhold(PalCtlPad *pad, u16 bit, s32 slot)
{
    pad->buttons &= (u16) ~bit;
    if (slot >= 0) {
        pad->pressure[slot] = 0;
    }
}

/* the buttons a press of which the preset translates (they are withheld from the game, apart from the latch) */
#define DROPSET (PAL_CTL_TRIANGLE | PAL_CTL_CIRCLE | PAL_CTL_SELECT | PAL_CTL_R3 | PAL_CTL_L1 | PAL_CTL_L2 | PAL_CTL_R2)

static void DropWithhold(PalCtlPad *pad)
{
    static const struct {
        u16 bit;
        s8 slot;
    } d[] = {{PAL_CTL_TRIANGLE, PAL_CTL_P_TRIANGLE}, {PAL_CTL_CIRCLE, PAL_CTL_P_CIRCLE}, {PAL_CTL_SELECT, -1}, {PAL_CTL_R3, -1}, {PAL_CTL_L1, PAL_CTL_P_L1},
             {PAL_CTL_L2, PAL_CTL_P_L2}, {PAL_CTL_R2, PAL_CTL_P_R2}, {PAL_CTL_SQUARE, PAL_CTL_P_SQUARE}};
    u32 i;
    for (i = 0; i < sizeof(d) / sizeof(d[0]); i++) {
        if (st.drop & d[i].bit) {
            Withhold(pad, d[i].bit, d[i].slot);
        }
    }
}

static s32 LeftStickLeft(const PalCtlPad *pad)
{
    s32 dx = (s32)pad->lx - 128;
    s32 dy = (s32)pad->ly - 128;
    if (dy < 0) {
        dy = -dy;
    }
    return dx <= -PUSH && -dx >= dy;
}

/* What the two buttons and both of them do now: the weapon's row, and what the hunter's state, R1 and the left stick change in it. */
typedef struct Now {
    u8 act[3];     /* Triangle, Circle, both */
    u8 pair;       /* both are an input of their own here: a lone press waits for the other button */
    u8 one;        /* where they are not: whose move both are (0 Triangle, 1 Circle) */
} Now;

static void Drawn(const PalCtlRow *row, const PalCtlCtx *ctx, s32 r1, s32 leftPushedLeft, Now *n)
{
    u32 group = ctx->state >> 8, s = ctx->state & 0xFF;
    s32 attack = group == 1, guard = group == 2;

    n->act[0] = row->tri;
    n->act[1] = row->cir;
    n->act[2] = row->both;
    n->pair = row->both != PAL_CTL_A_NONE;
    n->one = 0;
    switch (ctx->type) {
    case WEAPON_SWORD_SHIELD:
        /* in the guard, and in the two attacks out of it, Circle is the guard slash and Triangle the shield bash */
        if (r1 && (guard || (attack && (s == SNS_GUARD_SLASH || s == SNS_SHIELD_BASH)))) {
            n->act[1] = PAL_CTL_A_UP;
        }
        if (r1 && (!attack || s == SNS_SHIELD_BASH)) {
            n->act[0] = PAL_CTL_A_R3;
        }
        n->pair = !(attack && s == SNS_GUARD_SLASH);
        break;
    case WEAPON_DUAL_SWORDS:
        if (leftPushedLeft) {
            n->act[1] = PAL_CTL_A_LEFT;
        }
        /* in the slashes' windows both are Triangle's next slash */
        n->pair = !(attack && (s == DSWORDS_COMBO_1 || s == DSWORDS_COMBO_2 || s == DSWORDS_COMBO_3 || s == DSWORDS_COMBO_1_LINKED || s == DSWORDS_JUMP_SLASH || s == DSWORDS_DRAW_JUMP_SLASH ||
                               s == DSWORDS_RISING_SLASH || s == DSWORDS_EVADE_RISING_SLASH));
        break;
    case WEAPON_HUNTING_HORN:
        if (leftPushedLeft || (attack && (s == HORN_SWING_LEFT || s == HORN_SWING_LEFT_SLOW))) {
            n->act[0] = PAL_CTL_A_RIGHT;   /* the right swing: with the left stick to the left, and after the left swing */
        }
        break;
    case WEAPON_GUNLANCE:
        if (r1 && guard) {
            n->act[1] = PAL_CTL_A_DOWN;   /* the reload out of the guard */
        }
        if (r1 && (guard || attack)) {
            n->act[2] = PAL_CTL_A_R3;     /* the wyvern's fire */
        }
        break;
    case WEAPON_BOW:
        if (attack && (s == BOW_FIRE || s == BOW_FIRE_QUICK || s == BOW_STAB || s == BOW_DRAW_STAB)) {
            n->pair = 0;
            n->one = s == BOW_STAB || s == BOW_DRAW_STAB;
        }
        break;
    default:
        break;
    }
}

static void Away(const PalCtlRow *row, const PalCtlCtx *ctx, s32 r1, Now *n)
{
    s32 walks = ctx->state != PAL_CTL_IDLE;

    n->act[0] = r1 ? row->awayTriR1 : row->awayTri;
    n->act[1] = PAL_CTL_A_CIRCLE;
    n->act[2] = r1 ? row->awayPair : row->awayBoth;
    n->pair = r1 || (row->flags & PAL_CTL_F_AWAY_BOTH) || ((row->flags & PAL_CTL_F_AWAY_BOTH_WALKING) && walks);
    n->one = 1;   /* (not asked: Circle is a button of its own in Dos) */
}

/* One press of Triangle or Circle: what the translator remembers of it */
enum {
    B_UP = 0,
    B_WAITS,    /* down alone, for as long as the other button may still come */
    B_FIRED,    /* its own move is given */
    B_USED      /* it took part in both, or another press came after its move: nothing more until it is let go */
};

/* The attack of this call. Frontier's rule: where both buttons are an input of their own, one that goes down alone waits a short time for the other. The second button makes
 * both up to then; later each counts alone, and both are no input again until the two are let go. A press that is let go while it waits is given then. */
static s32 Attack(const Now *n, s32 tri, s32 cir, u8 flags)
{
    s32 down[2], i, act = PAL_CTL_A_NONE;

    down[0] = tri;
    down[1] = cir;
    if (!tri && !cir) {
        st.pairDead = 0;
    }
    for (i = 0; i < 2; i++) {
        if (down[i]) {
            if (st.press[i] == B_UP) {
                st.press[i] = B_WAITS;
                st.age[i] = 0;
                st.act[i] = n->act[i];
            }
            if (st.age[i] < 255) {
                st.age[i]++;
            }
        } else {
            if (st.press[i] == B_WAITS) {   /* let go while it waited: its move, now */
                if (st.act[i] == PAL_CTL_A_CIRCLE) {
                    st.circle = TAP_CALLS;
                } else {
                    act = st.act[i];
                }
            }
            st.press[i] = B_UP;
        }
    }
    if (st.both) {
        if (tri && cir) {
            return st.both;
        }
        st.both = PAL_CTL_A_NONE;
        st.pairDead = 1;
        return act;
    }
    if (st.press[0] == B_WAITS && st.press[1] == B_WAITS) {
        if (n->pair && !st.pairDead) {
            st.press[0] = st.press[1] = B_USED;
            st.both = n->act[2];
            if (st.both == PAL_CTL_A_NONE) {
                st.pairDead = 1;
            }
            return st.both;
        }
        if (n->act[1] != PAL_CTL_A_CIRCLE) {
            st.press[n->one ? 0 : 1] = B_USED;
        }   /* the weapon away: each counts, as in the client. Dos asks its Circle first too, and draws if there is nothing to do with it */
    }
    for (i = 0; i < 2; i++) {
        if (st.press[i] == B_WAITS && (!n->pair || st.pairDead || st.age[i] > PAL_CTL_PAIR_WAIT)) {
            if (n->pair) {
                st.pairDead = 1;
            }
            if (i == 1 && st.press[0] == B_FIRED && (flags & PAL_CTL_F_TRI_STAYS)) {
                st.press[1] = B_USED;   /* the charge goes on */
                continue;
            }
            st.press[i] = B_FIRED;
            st.act[i] = n->act[i];
            if (st.act[i] == PAL_CTL_A_CIRCLE) {
                st.circle = TAP_CALLS;
            } else if (st.press[1 - i] == B_FIRED && st.act[1 - i] != PAL_CTL_A_CIRCLE) {
                st.press[1 - i] = B_USED;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        if (st.press[i] == B_FIRED && st.act[i] != PAL_CTL_A_CIRCLE) {
            act = st.act[i];
        }
    }
    return act;
}

/* The great sword's Triangle is asked for as a button that is down, not as a press: held from before the drawn idle (the draw, an attack) it starts the charge there. Dos wants
 * a fresh push of the stick, so the stick is let go for two calls as the idle begins and then pushed. */
static s32 ChargeHeld(s32 act)
{
    if (st.idle == 0 || st.press[0] == B_WAITS || st.age[0] <= st.idle) {
        return act;      /* not in the idle, or pressed in it: a push of its own */
    }
    return st.idle <= 2 ? PAL_CTL_A_NONE : PAL_CTL_A_DOWN;
}

/* A move given for one call alone would be seen on half of the frames: the game reads the pad once a frame, every second VBlank. It is given for two. */
static s32 AtLeastTwo(s32 act)
{
    if (act != PAL_CTL_A_NONE) {
        if (act == st.last) {
            if (st.run < 255) {
                st.run++;
            }
        } else {
            st.last = (u8)act;
            st.run = 1;
        }
        return act;
    }
    if (st.run == 1 && st.last != PAL_CTL_A_NONE) {
        st.run = 2;
        return st.last;
    }
    st.last = PAL_CTL_A_NONE;
    st.run = 0;
    return PAL_CTL_A_NONE;
}

/* The long sword's spirit slash. The client starts it as its button is let go, or by itself once it was held for PAL_CTL_SPIRIT_HOLD (with enough of the gauge its
 * hold is a move of its own there, which Dos has not). `counts`: the hunter stands, walks or runs; an attack begun inside the hold ends the count, and R1 is then
 * nothing until it is pressed again. Returns 1 in the call it is given. */
static s32 Spirit(s32 down, s32 pressed, s32 counts)
{
    if (pressed || !counts) {
        st.spirit = pressed && counts ? 1 : 0;
        return 0;
    }
    if (st.spirit == 0) {
        return 0;
    }
    if (!down || st.spirit >= PAL_CTL_SPIRIT_HOLD) {
        st.spirit = 0;
        return 1;
    }
    st.spirit++;
    return 0;
}

static void RunInner(const PalCtlCtx *ctx, u64 now, PalCtlPad *pad)
{
    const PalCtlRow *row;
    u16 held = pad->buttons;
    u16 newly;
    s32 play, drawn, stance, sns, gun, left;
    s32 tri, cir, sel, l1, l2, r1, r2, sq, act;
    Now n;

    if (!sOn) {
        return;
    }
    play = ctx != 0 && ctx->set && (ctx->locked == 0 || ctx->locked == PAL_CTL_TOWN || CTL_NOLOCK(ctx)) && ctx->type < PAL_CTL_TYPES && now >= sSeqAt && now - sSeqAt <= PAL_CTL_STALE;
    if (!play) {
        /* what is held now is Dos's own until it is let go, except a press the preset was translating a call ago: the game saw that button withheld, so it would see
         * a fresh press of it (it could confirm a window that the press opened) */
        u16 drop = (u16)(st.drop & held);
        if (sWasField) {
            drop |= (u16)(held & st.prev & ~st.latch & DROPSET);
            /* the sword and shield's sheathe on Square: withheld until let go too (the sheathe locks the hunter) */
            if (st.sqsh) {
                drop |= (u16)(held & PAL_CTL_SQUARE);
            }
        }
        PalCtl_Reset();
        sWasField = 0;
        st.drop = drop;
        st.latch = (u16)(held & TRANSLATED & ~drop);
        st.prev = held;
        DropWithhold(pad);
        return;
    }
    if (ctx->locked == PAL_CTL_TOWN) {
        sWasField = 0;
        /* the village and the town: Triangle is the chat and every other button is Dos's own; the run is on R1 as in the field */
        st.latch &= held;
        if ((held & PAL_CTL_R1) && !(st.latch & PAL_CTL_R1) && ctx->drawn == 0) {
            Withhold(pad, PAL_CTL_R1, PAL_CTL_P_R1);
            Give(pad, PAL_CTL_R2, PAL_CTL_P_R2);
        }
        st.prev = held;
        return;
    }
    sWasField = 1;
    st.drop &= held;
    held &= (u16)~st.drop;   /* a press the preset was translating when the context went: ignored until let go */
    row = &sRows[ctx->type];
    drawn = ctx->drawn != 0;
    gun = drawn && (row->flags & PAL_CTL_F_GUN);
    stance = ctx->type == WEAPON_HUNTING_HORN && drawn && PalCtl_HornStance(ctx->state);   /* the horn reads its notes: the stance's row */
    if (stance) {
        row = &sHornStance;
    }
    sns = ctx->type == WEAPON_SWORD_SHIELD && drawn;
    st.latch &= held;
    newly = (u16)(held & ~st.prev);
    if ((newly & PAL_CTL_SQUARE) && !stance) {
        st.latch |= PAL_CTL_SQUARE;   /* Dos's own Square: not a note when a stance comes while it is held */
    }
#define DOWN(b) ((held & (b)) && !(st.latch & (b)))
    tri = DOWN(PAL_CTL_TRIANGLE);
    cir = DOWN(PAL_CTL_CIRCLE);
    sel = DOWN(PAL_CTL_SELECT);
    l1 = DOWN(PAL_CTL_L1);
    l2 = DOWN(PAL_CTL_L2);
    r1 = DOWN(PAL_CTL_R1);
    r2 = DOWN(PAL_CTL_R2);
    sq = stance && DOWN(PAL_CTL_SQUARE);
#undef DOWN
    left = LeftStickLeft(pad);

    /* The sword and shield drawn: Dos sheathes it on Circle and uses an item on a new Square press in its drawn idle (Player_IdleActions, not in the
     * guard); the client puts the weapon away on Square. Square alone (R1 not held) is given as Dos's Circle (the sheathe), and Square stays withheld
     * until it is let go, even after the weapon is away (the drawn flag drops on the sheathe's first step: a held Square must not reach the
     * weapon-away idle as an item use). R1 is Dos's R1 (the guard) at once. Square pressed while R1 is held is the item: both are given as they are, for
     * ITEM_CALLS calls at least, and with the preset on the game's guard takes that press in its step (Pal_ItemFromGuard). Nothing is kept for later. */
    if (!(held & PAL_CTL_SQUARE)) {
        st.sqsh = 0;
    }
    if (st.sqitem > 0 && st.sqitem < ITEM_CALLS) {
        st.sqitem++;
    } else if (sns && (held & PAL_CTL_R1) && (newly & PAL_CTL_SQUARE)) {
        st.sqitem = 1;
    } else {
        st.sqitem = 0;
        if (sns && (newly & PAL_CTL_SQUARE)) {
            st.sqsh = 1;
        }
    }

    /* the attacks */
    if (drawn) {
        Drawn(row, ctx, r1, left && !stance, &n);   /* the notes ask nothing of the left stick */
    } else {
        Away(row, ctx, r1, &n);
    }
    act = Attack(&n, tri, cir, drawn ? row->flags : 0);
    if (!drawn || (ctx->state != PAL_CTL_IDLE && ctx->state != PAL_CTL_WALK_DRAWN)) {
        st.idle = 0;
    } else if (st.idle < 255) {
        st.idle++;
    }
    if (ctx->type == WEAPON_GREAT_SWORD && drawn && tri && !cir) {
        act = ChargeHeld(act);
    }
    if (act == PAL_CTL_A_NONE && sq) {
        act = PAL_CTL_A_LEFT;        /* the horn's left note */
    }
    /* Select (the weapon away: the kick) waits as long as a lone Triangle: another input of the client's holds it */
    if (sel) {
        if (st.selage < 255) {
            st.selage++;
        }
    }
    if (act == PAL_CTL_A_NONE && (sel ? st.selage > PAL_CTL_PAIR_WAIT : st.selage > 0 && st.selage <= PAL_CTL_PAIR_WAIT)) {
        act = drawn ? row->sel : PAL_CTL_A_R3;
    }
    if (!sel) {
        st.selage = 0;
    }
    act = AtLeastTwo(act);

    /* the output: the right stick is the camera's, so the game is given it at rest or as the attack's push */
    pad->rx = 0x80;
    pad->ry = 0x80;
    if (act >= PAL_CTL_A_UP && act <= PAL_CTL_A_RIGHT) {
        Stick(pad, act);
    }
#define TAKE(b, slot)                    \
    if (!(st.latch & (b))) {             \
        Withhold(pad, (b), (slot));      \
    }
    TAKE(PAL_CTL_TRIANGLE, PAL_CTL_P_TRIANGLE);
    TAKE(PAL_CTL_CIRCLE, PAL_CTL_P_CIRCLE);
    TAKE(PAL_CTL_SELECT, -1);
    TAKE(PAL_CTL_R3, -1);
    TAKE(PAL_CTL_L1, PAL_CTL_P_L1);
    TAKE(PAL_CTL_L2, PAL_CTL_P_L2);
    TAKE(PAL_CTL_R2, PAL_CTL_P_R2);
    if (stance) {
        TAKE(PAL_CTL_SQUARE, PAL_CTL_P_SQUARE);
    }
#undef TAKE
    if (act == PAL_CTL_A_R3) {
        Give(pad, PAL_CTL_R3, -1);
    }
    if (!drawn && (st.circle > 0 || (st.press[1] == B_FIRED && st.act[1] == PAL_CTL_A_CIRCLE))) {
        Give(pad, PAL_CTL_CIRCLE, PAL_CTL_P_CIRCLE);
    }
    if (st.circle > 0) {
        st.circle--;
    }

    /* L2 alone is nothing. With it held the D-pad's up is the map (Dos's Select); with R2, whichever comes second, it is the chat (Dos's Triangle) */
    if (l2 && (newly & PAL_CTL_UP)) {
        st.map = 1;
    } else if (!(held & PAL_CTL_UP)) {
        st.map = 0;
    }
    if (st.map) {
        Withhold(pad, PAL_CTL_UP, PAL_CTL_P_UP);
        Give(pad, PAL_CTL_SELECT, -1);
    }
    if (l2 && r2) {
        Give(pad, PAL_CTL_TRIANGLE, PAL_CTL_P_TRIANGLE);
    }

    /* L1 held is the item bar (Dos's L2). Its camera is taken by a short press as it is let go, and as the bar opens, and not at the press */
    if (l1) {
        if (st.l1age < 255) {
            st.l1age++;
        }
        if (st.l1age == PAL_CTL_LONG_HOLD + 1) {
            st.camera = TAP_CALLS;
        }
        if (st.l1age > PAL_CTL_LONG_HOLD) {
            Give(pad, PAL_CTL_L2, PAL_CTL_P_L2);
        }
    } else {
        if (st.l1age > 0 && st.l1age <= PAL_CTL_LONG_HOLD) {
            st.camera = TAP_CALLS;
        }
        st.l1age = 0;
    }
    if (st.camera > 0) {
        st.camera--;
        Give(pad, PAL_CTL_L1, PAL_CTL_P_L1);
    }

    if (st.sqsh) {
        Withhold(pad, PAL_CTL_SQUARE, PAL_CTL_P_SQUARE);
        if (drawn) {
            Give(pad, PAL_CTL_CIRCLE, PAL_CTL_P_CIRCLE);   /* the sword and shield's sheathe */
        }
    }
    if (st.sqitem && drawn) {
        Give(pad, PAL_CTL_SQUARE, PAL_CTL_P_SQUARE);   /* the sword and shield's item out of the guard */
        Give(pad, PAL_CTL_R1, PAL_CTL_P_R1);
    }

    /* R1. The weapon away: the run (Dos's R2), and with both buttons Dos's R1, which draws into the guard, the charge, the play or the spirit slash, until it is let go.
     * A drawn bowgun: the scope (Dos's R1) as a short press is let go, the aim (Dos's L1) while it is held, and on the walk the press puts the gun away. Else Dos's R1 */
    if (ctx->type == WEAPON_LONG_SWORD) {
        if (drawn) {
            s32 counts = ctx->state == PAL_CTL_IDLE || ctx->state == PAL_CTL_WALK_DRAWN;
            s32 pressed = r1 && (newly & PAL_CTL_R1);

            if (!(st.latch & PAL_CTL_R1)) {
                Withhold(pad, PAL_CTL_R1, PAL_CTL_P_R1);
            }
            /* in an attack the press itself is asked, in its window, as in Dos: one made before the window is lost, held or not */
            if (Spirit(r1, pressed, counts) || (pressed && (ctx->state >> 8) == 1)) {
                st.scope = TAP_CALLS;
            }
        } else if (Spirit(act == PAL_CTL_A_R1, act == PAL_CTL_A_R1 && !st.r1both, 1) && r1) {
            st.r1own = 1;   /* drawn into the spirit slash */
        }
        st.r1both = !drawn && act == PAL_CTL_A_R1;
    } else if (act == PAL_CTL_A_R1) {
        st.r1own = 1;
    }
    if (!r1) {
        if (gun && st.r1age > 0 && st.r1age <= PAL_CTL_LONG_HOLD && !st.away) {
            st.scope = TAP_CALLS;
        }
        st.r1own = 0;
        st.r1age = 0;
        st.away = 0;
    } else {
        if (st.r1age < 255) {
            st.r1age++;
        }
        if (!drawn) {
            if (!st.r1own) {
                Withhold(pad, PAL_CTL_R1, PAL_CTL_P_R1);
                Give(pad, PAL_CTL_R2, PAL_CTL_P_R2);
            }
        } else if (gun) {
            Withhold(pad, PAL_CTL_R1, PAL_CTL_P_R1);
            if (st.r1age == 1 && ctx->state == PAL_CTL_WALK_DRAWN) {
                st.away = 1;
            }
            if (st.away) {
                Give(pad, PAL_CTL_R2, PAL_CTL_P_R2);
            } else if (st.r1age > PAL_CTL_LONG_HOLD) {
                Give(pad, PAL_CTL_L1, PAL_CTL_P_L1);
            }
        }
    }
    if (st.scope > 0) {
        st.scope--;
        Give(pad, PAL_CTL_R1, PAL_CTL_P_R1);
    }
    DropWithhold(pad);
    st.prev = held;
}
















void PalCtl_Run(const PalCtlCtx *ctx, u64 now, PalCtlPad *pad)
{
    if (ctx != 0 && (!sSeqSeen || ctx->seq != sSeq)) {
        sSeq = ctx->seq;
        sSeqAt = now;
        sSeqSeen = 1;
    }
    RunInner(ctx, now, pad);
}
