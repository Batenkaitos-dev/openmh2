#ifndef CONTENT_EMPAK_H
#define CONTENT_EMPAK_H
/*
 * The files of the pack's monster kinds (the content core). The game reads a monster kind's files by tables of 76 entries (gEmMainModelPackFiles,
 * gEmPartModelPackFiles, gEmAnimFiles, gEmSlotTexPacks, gEmSlotModelPacks: Dos has 74 kinds, 0 to 73). EM_FILE reads Dos's table only for a kind the pack does not hold, and only for a
 * kind Dos's tables fill; a pack kind gives the virtual file of the pack's em.pak (the blob of the part: CONTENT_EMPAK_BASE plus 8 for each entry and the part's number), which the file
 * read serves (ContentNpcModel_Read hands the ids on). A kind past Dos's tables that the pack does not hold gives -1 (the content core says so in its log): the table is never read there.
 *
 * The ids: CONTENT_FILE_BASE 0x20000000 (the area files), 0x28000000 (the weapon models), 0x2A000000 (the weapon sound banks), 0x2C000000 (the people's bodies), 0x2D000000 (the monsters'
 * sound banks), 0x2E000000 (this); Dos's archive numbers are below 0x20000000 (the file number is an archive index, under 0x20000).
 */
#include "common.h"
#include "content_emsnd.h"






















































































































#define EM_KIND_FLAG(arr, bit, kind) ((arr)[kind])
#define EM_FILE(table, kind, part) ((table)[kind])
#define EM_KIND_ROW(arr, kind) ((arr)[kind])
#define EM_KIND_SHARED(arr, kind, shared) ((arr)[kind])

#define EM_IS_LARGE(kind) EM_KIND_FLAG(gEmIsLarge, 0, kind)
#define EM_ON_MAP(kind) EM_KIND_FLAG(gEmShowsOnMap, 0, kind)
#define EM_BATTLE(kind) EM_KIND_FLAG(gEmStartsBattle, 1, kind)

#endif
