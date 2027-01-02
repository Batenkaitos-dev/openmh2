/* The graphics cards of this computer, by the names the setting graphics_card takes (gpu.c). */
#ifndef MH2_GPU_H
#define MH2_GPU_H

#include "../../pc/gs/mh2gs_card.h"

#define GPU_MAX 8
typedef struct GpuList {
    int n;
    char name[GPU_MAX][MH2GS_CARD_NAME];
} GpuList;

/* The cards, for the launcher. The first call asks for them on a thread of its own (a card that sleeps takes a second to answer).
 * 1: OUT has them; 0: not yet, OUT is empty. */
int gpu_cards(GpuList *out);
void gpu_cards_end(void);   /* waits for the thread */


#endif
