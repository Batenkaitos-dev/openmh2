/*
 * The development reader's presses by the game's own VBlank (input.c, MH2_PAD_VB): which VBlanks a script's presses change the pad at, and which
 * bits are held at one. Plain functions of the presses, so that a test reads them without the host.
 */
#ifndef PADVB_H
#define PADVB_H

#include <stdint.h>

typedef struct PadVbPress {
    uint32_t bits;
    uint64_t start, frames;
} PadVbPress;

/* The VBlanks where the held bits can change, in order and each once: 0 (the idle pad before the first press), each press's start and its start + frames.
 * Returns how many are written (at most cap; a press that would not fit is a failure: -1). */
static inline int padvb_edges(const PadVbPress *p, int n, uint64_t *out, int cap)
{
    int ne = 0;
    if (cap < 1)
        return -1;
    out[ne++] = 0;
    for (int i = 0; i < n; i++) {
        const uint64_t e[2] = {p[i].start, p[i].start + p[i].frames};
        for (int k = 0; k < 2; k++) {
            int at = ne;
            while (at > 0 && out[at - 1] > e[k])
                at--;
            if (at > 0 && out[at - 1] == e[k])
                continue;
            if (ne == cap)
                return -1;
            for (int j = ne; j > at; j--)
                out[j] = out[j - 1];
            out[at] = e[k];
            ne++;
        }
    }
    return ne;
}

/* The bits held at VBlank v: a press holds its bits from its start for its frames. */
static inline uint32_t padvb_bits_at(const PadVbPress *p, int n, uint64_t v)
{
    uint32_t b = 0;
    for (int i = 0; i < n; i++)
        if (v >= p[i].start && v < p[i].start + p[i].frames)
            b |= p[i].bits;
    return b;
}

#endif
