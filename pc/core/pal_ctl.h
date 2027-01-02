#ifndef PAL_CTL_H
#define PAL_CTL_H

/*
 * The Frontier controls preset's translator.
 *
 * The game is given Dos's own pad. With the preset on, the face buttons of the second layout (Triangle and Circle attack, Select
 * kicks, the right stick is the camera's) are turned into what Dos reads for the same move: the right stick pushed fully and
 * straight one way, or R3, with the face button itself withheld. The translation runs on the pad the platform gives the game
 * (the core's PadFromHost, before Io_PadSetState), so no reader of the game changes.
 *
 * What it needs from the game is three numbers, stored by Player_CopyPadInput under PLATFORM_PC into gPalCtlCtx and read here:
 * the hunter's weapon type, whether the weapon is drawn, and whether the field's input is locked, with a count that rises at each
 * store. A count that has not risen for PAL_CTL_STALE VBlanks is the context "none" (the village, the title, a load): the output is then the input.
 * With the preset off, or the context none or locked, the output is the input to the bit.
 */
#include "common.h"
#include "pal.h"

/* The pad as the platform layer holds it: the buttons in libpad2's bit order (active high), the sticks (0x80 at rest, small
 * values up and left) and the 12 pressures (right, left, up, down, triangle, circle, cross, square, L1, R1, L2, R2). */
typedef struct PalCtlPad {
    u16 buttons;
    u8 rx, ry, lx, ly;
    u8 pressure[12];
} PalCtlPad;

#define PAL_CTL_SELECT 0x0001
#define PAL_CTL_L3 0x0002
#define PAL_CTL_R3 0x0004
#define PAL_CTL_START 0x0008
#define PAL_CTL_UP 0x0010
#define PAL_CTL_RIGHT 0x0020
#define PAL_CTL_DOWN 0x0040
#define PAL_CTL_LEFT 0x0080
#define PAL_CTL_L2 0x0100
#define PAL_CTL_R2 0x0200
#define PAL_CTL_L1 0x0400
#define PAL_CTL_R1 0x0800
#define PAL_CTL_TRIANGLE 0x1000
#define PAL_CTL_CIRCLE 0x2000
#define PAL_CTL_CROSS 0x4000
#define PAL_CTL_SQUARE 0x8000

/* the pressure slots */
#define PAL_CTL_P_UP 2
#define PAL_CTL_P_TRIANGLE 4
#define PAL_CTL_P_CIRCLE 5
#define PAL_CTL_P_CROSS 6
#define PAL_CTL_P_SQUARE 7
#define PAL_CTL_P_L1 8
#define PAL_CTL_P_R1 9
#define PAL_CTL_P_L2 10
#define PAL_CTL_P_R2 11

/* What the game stores (Player_CopyPadInput, through PC_CTL_STORE): PalCtlCtx and gPalCtlCtx are in include/pal.h. */

#define PAL_CTL_TOWN 2           /* the locked number of the town's free input: only the run is the preset's there, every other button is Dos's own */
#define PAL_CTL_STALE 6          /* a store count that has not risen for this many VBlanks is the context none */
/* The three lengths of time the translator knows, in VBlanks (the game's step is two). They are the client's own, by the owner's word of 2027-01-01. */
#define PAL_CTL_PAIR_WAIT 4      /* Triangle or Circle alone waits this long after its first VBlank for the other button, where both are an input of their own */
#define PAL_CTL_LONG_HOLD 18     /* a button that is down this long after its first VBlank counts as held: L1 is then the item bar (Dos's L2), a bowgun's R1 the aim */
#define PAL_CTL_SPIRIT_HOLD 26   /* the long sword's R1 (the spirit slash) counts as it is let go, or by itself this long after its first VBlank */

#define PAL_CTL_IDLE 0x0000         /* the context's state (group << 8 | state) of the idle, */
#define PAL_CTL_WALK_DRAWN 0x0003   /* and of the walk with the weapon drawn */

/* What a button of the second layout does, in Dos's inputs. */
enum {
    PAL_CTL_A_NONE = 0,   /* nothing: the move is not Dos's */
    PAL_CTL_A_UP,         /* the right stick pushed fully up, while the button is held */
    PAL_CTL_A_DOWN,
    PAL_CTL_A_LEFT,
    PAL_CTL_A_RIGHT,
    PAL_CTL_A_R3,         /* Dos's R3 */
    PAL_CTL_A_CIRCLE,     /* Dos's Circle (the weapon away: gather, climb) */
    PAL_CTL_A_R1          /* Dos's R1, until R1 is let go (the weapon away: it is drawn into the guard, the charge, the play or the spirit slash) */
};

/* One weapon type's row: with the weapon drawn Triangle, Circle, both and Select; with it away Triangle, Triangle while R1 is held (the run), both, and both while R1 is held. */
typedef struct PalCtlRow {
    u8 tri, cir, both, sel;
    u8 awayTri, awayTriR1, awayBoth, awayPair;
    u8 flags;
} PalCtlRow;

#define PAL_CTL_F_TRI_STAYS 0x01          /* Triangle's push stays while it is held, whatever else is pressed (the charge of the great sword and of the bow) */
#define PAL_CTL_F_AWAY_BOTH 0x02          /* the weapon away: both are an input of their own without R1 too */
#define PAL_CTL_F_AWAY_BOTH_WALKING 0x04  /* the same, on the move alone */
#define PAL_CTL_F_GUN 0x08                /* R1 is a bowgun's: the scope, the aim */

#define PAL_CTL_TYPES 11

const PalCtlRow *PalCtl_Row(s32 type);

/* The hunting horn's play stances: the state (group in the high byte, state in the low byte, as the game stores it) is one in which the four notes
 * are read from the right stick. There Triangle, Square, Circle and both are the up, left, right and down notes. */
s32 PalCtl_HornStance(u32 state);
const PalCtlRow *PalCtl_StanceRow(void);

/* The preset on or off (off at start), and a reset of the translator's memory. */
void PalCtl_Set(s32 on);
s32 PalCtl_IsOn(void);
void PalCtl_Start(void);   /* once the options are read: the game's part of the preset (Pal_ItemFromGuard, pal.h) */
void PalCtl_Reset(void);







/* The translation at one VBlank. now is the VBlank count; the context is the store's (the count is looked at in each call). The pad is changed in place. */
void PalCtl_Run(const PalCtlCtx *ctx, u64 now, PalCtlPad *pad);

/* main's option loop: the number of arguments taken at argv[i] (1 for --frontier-controls, which turns the preset on), 0 if none. */
s32 PalCtl_Option(s32 argc, char **argv, s32 i);

#endif /* PAL_CTL_H */
