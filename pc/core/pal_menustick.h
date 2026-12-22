#ifndef PAL_MENUSTICK_H
#define PAL_MENUSTICK_H

/*
 * The option menu_stick (--menu-stick): an enhancement, off by default.
 *
 * Dos's menus are moved by the D-pad alone, on the PS2 too: the left stick moves the hunter and nothing else. With the option on,
 * the left stick also gives the D-pad's four directions wherever the field's controls are not in force, so that a player whose
 * hands rest on the stick can move the game's menus. The game is given Dos's own pad with one D-pad bit added (and its pressure
 * at 255), exactly what a thumb on the D-pad gives; no reader of the game changes, and the stick itself is left as it is, so the
 * screens that read it (the equipment preview, the shooting gallery) still do.
 *
 * The translation runs on the pad the platform gives the game (the core's PadFromHost, after PalCtl_Run and before
 * Io_PadSetState), so the pad the game keeps and reads back is Dos's pad, and a pad that is not the host's live one is never changed.
 *
 * Where the stick acts is told by the context the game stores for pal_ctl.c (PalCtlCtx, include/pal.h): in the field's and the town's
 * free play (the store's count rising, `locked` 0 or 2) the pad is not touched, because there the D-pad means something else
 * (the camera's distance and turn) and the stick walks the hunter; where the field is locked (`locked` 1: a menu, a box, a
 * delivery) or the game stores nothing (the title, a load, the select screens: a count that has not risen for PAL_MS_STALE VBlanks)
 * the stick gives the D-pad.
 *
 * A stick that was off rest in free play, or that was pushed before the context changed, adds nothing until it has come back to
 * rest: a menu opened while running does not move its cursor at once.
 *
 * Off (the default) the output is the input to the bit.
 */
#include "common.h"
#include "pal.h"
#include "pal_ctl.h"

#define PAL_MS_ON 64      /* the stick is pushed from this far off rest (rest is 0x80: the byte's distance from it, 0 to 128) */
#define PAL_MS_OFF 40     /* and is let go under this far */
#define PAL_MS_STALE 6    /* a store count that has not risen for this many VBlanks is the context none */

/* The option on or off (off at start), and a reset of the memory (the latch, the direction held, the count's time). */
void PalMenuStick_Set(s32 on);
s32 PalMenuStick_IsOn(void);
void PalMenuStick_Reset(void);

/* The translation at one VBlank. now is the VBlank count; the context is the store's. The pad is changed in place: one D-pad
 * bit added and its pressure set to 255, nothing else. */
void PalMenuStick_Run(const PalCtlCtx *ctx, u64 now, PalCtlPad *pad);

/* main's option loop: the number of arguments taken at argv[i] (1 for --menu-stick), 0 if none. */
s32 PalMenuStick_Option(s32 argc, char **argv, s32 i);

#endif /* PAL_MENUSTICK_H */
