/*
 * The development switch MH2_HFR_ALPHAS=A,B,..: the in-between pictures of every frame lie at these alphas (1/256) in place of the refreshes' own.
 * A plain function of the list, so that a test reads it without the host. gs.c applies it twice at an anchor, once after the plan and once after the
 * live match (hf_live), which can replace the plan's count and alphas: the pin is the last word.
 */
#ifndef HFPIN_H
#define HFPIN_H

#include <stdint.h>
#include <stdlib.h>

/* Writes the pinned alphas and their times (the frame's real picture shown at b, the VBlank vblank_ns long) into alpha and tau, at most max of them,
 * and returns how many. A missing list (NULL) is no pin: -1, and nothing is written. */
static inline int hfpin_apply(const char *spec, double b, double vblank_ns, uint16_t *alpha, double *tau, int max)
{
    int n = 0;
    if (!spec)
        return -1;
    for (const char *q = spec; *q && n < max;) {
        int al = atoi(q);
        alpha[n] = (uint16_t)al;
        tau[n++] = b + (double)al / 256.0 * 2.0 * vblank_ns;
        while (*q && *q != ',')
            q++;
        q += *q == ',';
    }
    return n;
}

#endif
