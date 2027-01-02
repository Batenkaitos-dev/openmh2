/* The name a graphics card has in mh2.ini (graphics_card) and in the launcher, made of the names Vulkan gives, in Vulkan's order. The launcher (pc/host/gpu.c), today's
 * renderer and the new one read a name by these two functions, so that all three mean the same card. C and C++; no Vulkan here.
 *
 * A second card of one name is "NAME (2)". '#' and ';' would begin a comment in mh2.ini: they are spaces in the name. */
#ifndef MH2GS_CARD_H
#define MH2GS_CARD_H

#include <stdio.h>
#include <string.h>

#define MH2GS_CARD_NAME 264   /* Vulkan's 256 and the number */
#define MH2GS_NO_CARD (-7)    /* mh2gs_init: the card its config names is not in this computer */

/* Card I of NAMES as the settings name it. */
static inline void mh2gs_card_name(char out[MH2GS_CARD_NAME], const char *const *names, int i)
{
    int nth = 1;
    for (int k = 0; k < i; k++)
        nth += !strcmp(names[k], names[i]);
    if (nth > 1)
        snprintf(out, MH2GS_CARD_NAME, "%.255s (%d)", names[i], nth);
    else
        snprintf(out, MH2GS_CARD_NAME, "%.255s", names[i]);
    for (char *p = out; *p; p++)
        if (*p == '#' || *p == ';')
            *p = ' ';
}

/* The card of NAMES that the settings name WANT; -1: none. */
static inline int mh2gs_card_find(const char *const *names, int n, const char *want)
{
    char name[MH2GS_CARD_NAME];
    for (int i = 0; i < n; i++) {
        mh2gs_card_name(name, names, i);
        if (!strcmp(name, want))
            return i;
    }
    return -1;
}

#endif
