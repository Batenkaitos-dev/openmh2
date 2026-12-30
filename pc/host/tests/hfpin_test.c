/*
 * MH2_HFR_ALPHAS's pin (hfpin.h, used by gs.c's hf_before_vsync): the list's alphas and times, and the pin as the last word after a live match that
 * made a plan of five pictures.
 *   host_hfpin_test            the pin parsed; a made live plan of 5 pictures, pinned again, is 4; no list is no pin (the plan's 5 stay)
 *   host_hfpin_test control    the pin applied once before the live match only: the plan's 5 stay and the test expects 4: must fail
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hfpin.h"

#define VBL 16683350.0

static int bad;

static void expect(const char *what, long got, long want)
{
    if (got != want) {
        printf("FAIL %s: %ld, expected %ld\n", what, got, want);
        bad++;
    }
}

int main(int argc, char **argv)
{
    const int control = argc > 1 && strcmp(argv[1], "control") == 0;
    const char *spec = "51,102,154,205";
    uint16_t alpha[6];
    double tau[6];
    const double b = 1.0e9;

    /* the list parsed: four pictures at 51, 102, 154 and 205, each at b + alpha/256 of two VBlanks */
    int n = hfpin_apply(spec, b, VBL, alpha, tau, 6);
    expect("n", n, 4);
    expect("alpha 0", alpha[0], 51);
    expect("alpha 3", alpha[3], 205);
    if (fabs(tau[1] - (b + 102.0 / 256.0 * 2.0 * VBL)) > 1e-3) {
        printf("FAIL tau 1: %.3f\n", tau[1]);
        bad++;
    }
    /* the list's length is capped at max */
    expect("capped", hfpin_apply("1,2,3,4,5,6,7", b, VBL, alpha, tau, 3), 3);

    /* the pin, then a live match that makes a plan of 5 pictures (what hf_live does at 641 to 649), then the pin again as gs.c does after it */
    uint16_t plan_alpha[6] = {43, 85, 128, 171, 213, 0};
    int hf_n = hfpin_apply(spec, b, VBL, alpha, tau, 6);
    memcpy(alpha, plan_alpha, sizeof(plan_alpha));
    hf_n = 5;
    if (!control) {
        int again = hfpin_apply(spec, b, VBL, alpha, tau, 6);
        if (again >= 0)
            hf_n = again;
    }
    expect("n after the live match and the pin", hf_n, 4);
    expect("alpha 0 after", alpha[0], 51);

    /* no list: no pin, the plan stays */
    uint16_t keep[6] = {43, 85, 128, 171, 213, 0};
    memcpy(alpha, keep, sizeof(keep));
    expect("no list", hfpin_apply(NULL, b, VBL, alpha, tau, 6), -1);
    expect("plan kept", alpha[4], 213);

    if (bad) {
        printf("host_hfpin_test: %d failures\n", bad);
        return 1;
    }
    printf("host_hfpin_test: ok\n");
    return 0;
}
