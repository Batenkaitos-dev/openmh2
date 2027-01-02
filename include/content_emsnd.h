#ifndef CONTENT_EMSND_H
#define CONTENT_EMSND_H
/*
 * The monsters' own sound banks of the pack (the content core). A monster kind past Dos's (CONTENT_EM_DOS_KINDS and up) has no entry in the game's table of
 * the monsters' banks (gEmSeBankFiles, 80 entries of which the kinds 0 to 73 are the game's), so SndLoad_EmBanks asks Pal_ContentEmBankKind for the bank kind of a pack monster, and
 * Pal_ContentEmBankFile for the file it is read from (a virtual file of CONTENT_EMSND_BASE and up, served by the content core's file read). The bank is in Dos's form with its waves kept
 * beside it (emsnd.pak): at the bank's staging (Pal_ContentSndFits) its waves are read into the monsters' sound slot's window and its header's wave addresses are made to read, after the
 * merge of the staged banks, as 0x200000 plus the wave's place in the quest's waves (the window), which the sound memory's place for the slot (Pal_ContentSndPlace) then moves.
 */
#include "common.h"


































#endif
