#ifndef CONTENT_SKILL_H
#define CONTENT_SKILL_H

/* The skills of a hunter who wears armour of a content pack: the calls of the content core, and the lines of a hunter's skill list as the game's own files walk them. */
#include "common.h"

#define SKILL_TREES_DOS 82       /* the game's skill trees are 1 to 81 */
#define SKILL_LINES_DOS 5        /* PL_SKILL_SLOTS */





































#define SKILL_LINES_MOST SKILL_LINES_DOS
#define SKILL_LINES(pl) SKILL_LINES_DOS
#define SKILL_LINE_GROUP(pl, i) ((pl)->skillGroups[i])
#define SKILL_LINE_SKILL(pl, i) ((pl)->skills[i])
#define SKILL_TREES SKILL_TREES_DOS
#define SKILL_TREE_NAME(tree) (gSkillNames[tree])



#endif /* CONTENT_SKILL_H */
