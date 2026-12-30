/*
 * The development reader's presses by the game's own VBlank (padvb.h, used by input.c's MH2_PAD_VB): the VBlanks where the held bits change and the bits
 * held at each. The made script is CIRCLE@10+3 LSDOWN@12+5 (two presses that overlap at VBlank 12 and 13): the pad changes at 0, 10, 12, 13 and 17,
 * and holds CIRCLE at 10 and 11, both at 12, the stick alone at 13 to 16 and nothing at 17.
 *   host_input_sched_test            the presses at their own VBlanks
 *   host_input_sched_test control    the host's old rule (the VBlank it has seen last plus 1, three VBlanks behind): must fail
 */
#include <stdio.h>
#include <string.h>

#include "padvb.h"

#define CIRCLE 0x2000u
#define LSDOWN 0x20000u

static int bad;

static void expect(const char *what, uint64_t got, uint64_t want)
{
    if (got != want) {
        printf("FAIL %s: %llu, expected %llu\n", what, (unsigned long long)got, (unsigned long long)want);
        bad++;
    }
}

int main(int argc, char **argv)
{
    const int control = argc > 1 && !strcmp(argv[1], "control");
    const PadVbPress p[2] = {{CIRCLE, 10, 3}, {LSDOWN, 12, 5}};
    uint64_t e[16];
    const int ne = padvb_edges(p, 2, e, 16);
    const uint64_t want_e[5] = {0, 10, 12, 13, 17};
    expect("edges", (uint64_t)ne, 5);
    for (int i = 0; i < 5 && i < ne; i++)
        expect("edge", e[i], want_e[i]);
    /* the host's old rule hands the press at (the VBlank it has seen) + 1: with the host three VBlanks behind, the press reaches the game three VBlanks late */
    const uint64_t behind = control ? 3 : 0;
    expect("bits at 9", padvb_bits_at(p, 2, 9 - behind), 0);
    expect("bits at 10", padvb_bits_at(p, 2, 10 - behind), CIRCLE);
    expect("bits at 11", padvb_bits_at(p, 2, 11 - behind), CIRCLE);
    expect("bits at 12", padvb_bits_at(p, 2, 12 - behind), CIRCLE | LSDOWN);
    expect("bits at 13", padvb_bits_at(p, 2, 13 - behind), LSDOWN);
    expect("bits at 16", padvb_bits_at(p, 2, 16 - behind), LSDOWN);
    expect("bits at 17", padvb_bits_at(p, 2, 17 - behind), 0);
    /* a press at VBlank 0 does not make a second edge at 0; the capacity is a failure */
    const PadVbPress z[1] = {{CIRCLE, 0, 2}};
    expect("edges at 0", (uint64_t)padvb_edges(z, 1, e, 16), 2);
    expect("edges over the capacity", (uint64_t)(int64_t)padvb_edges(p, 2, e, 3), (uint64_t)(int64_t)-1);
    if (bad)
        return 1;
    printf("host_input_sched: ok\n");
    return 0;
}
