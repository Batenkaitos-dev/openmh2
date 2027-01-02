/*
 * The graphics cards' names (pc/gs/mh2gs_card.h, pc/host/gpu.c).
 *   host_gpu_test           a second card of one name, a name mh2.ini could not hold, a card that is not there
 *   host_gpu_test control   the second of two equal cards asked for by the plain name: must fail
 *   host_gpu_test list      this computer's cards as the launcher lists them (by hand)
 */
#include <stdio.h>
#include <string.h>

#include "gpu.h"
#include "mh2host.h"

static int bad;

static void expect(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: %d, expected %d\n", what, got, want);
        bad++;
    }
}

static void named(const char *const *cards, int i, const char *want)
{
    char name[MH2GS_CARD_NAME];
    mh2gs_card_name(name, cards, i);
    if (strcmp(name, want)) {
        printf("FAIL card %d is \"%s\", expected \"%s\"\n", i, name, want);
        bad++;
    }
}

int main(int argc, char **argv)
{
    static const char *const cards[] = {"Radeon 890M", "GeForce RTX 5070", "GeForce RTX 5070", "Card #4; new", "GeForce RTX 5070"};
    enum { CARDS = sizeof(cards) / sizeof(cards[0]) };
    if (argc > 1 && !strcmp(argv[1], "list")) {
        GpuList g;
        while (!gpu_cards(&g))
            SDL_Delay(5);
        gpu_cards_end();
        for (int i = 0; i < g.n; i++)
            printf("%d: %s\n", i, g.name[i]);
        printf("%d cards\n", g.n);
        return 0;
    }
    named(cards, 1, "GeForce RTX 5070");
    named(cards, 2, "GeForce RTX 5070 (2)");
    named(cards, 3, "Card  4  new");
    named(cards, 4, "GeForce RTX 5070 (3)");
    for (int i = 0; i < CARDS; i++) {   /* each card is found by the name it is given */
        char name[MH2GS_CARD_NAME];
        mh2gs_card_name(name, cards, i);
        if (argc > 1 && !strcmp(argv[1], "control") && i == 2)
            snprintf(name, sizeof(name), "%s", cards[i]);
        expect(name, mh2gs_card_find(cards, CARDS, name), i);
    }
    expect("a card that is gone", mh2gs_card_find(cards, CARDS, "GeForce GTX 1060"), -1);
    expect("no card at all", mh2gs_card_find(NULL, 0, "Radeon 890M"), -1);
    printf(bad ? "%d faults\n" : "OK\n", bad);
    return bad != 0;
}
