#ifndef EM_RULES_H
#define EM_RULES_H

/*
 * The client's rules for the kinds of the pack where the game has the same command or function with another rule. Without the content core there is nothing here but EM_NEAR, which is then
 * the number it is given.
 */
#include "common.h"
#include "em.h"
































#define EM_NEAR(em, lim) (lim)
#define EM_SET_AREA(em, id) id
#define EM_ROW_AREA(em, id) id
#define EM_LIST_ROW(arr, em) EM_KIND_ROW(arr, em->type)


#endif
