#ifndef MH2_CONTENT_WLEVEL_H
#define MH2_CONTENT_WLEVEL_H

/*
 * The levels of a content pack's weapons: the calls of the content core. What a blade is at its level, the points it was paid by the hunts won with it, what its next level asks,
 * and from which Hunter Rank a "Premium" weapon may be had. A game file includes this after item.h.
 *
 * A weapon with levels keeps its level in the low byte of EquipItem.level, as the client does (0 reads as 1); the high byte is the number of its purse here, which only the hunter's own computer
 * reads. The game's own blades have 0 there always.
 */
#include "item.h"


































#endif
