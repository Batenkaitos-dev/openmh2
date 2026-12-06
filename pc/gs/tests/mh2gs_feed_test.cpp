/* The choice of an in-between picture's stream (pc/gs/mh2gs_feed.hpp), without a GPU and without the game: built once
 * as a development build and once with MH2_RELEASE, the choice must be the same in both. Part of the port (CC0 1.0).
 *
 *   mh2gs_feed_test [control]
 *
 * Without an argument every case must come out right. With `control` the cases are run against the choice as the releases 1.1.0
 * to 1.1.3 made it (the moment taken by the wait by picture inside the development guard): built with MH2_RELEASE its checks must
 * then fail, which shows that the test can fail. Exit status 0 when it came out as it must. */
#include <cstdio>

#include "../mh2gs_feed.hpp"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* The old choice, kept for the control only. */
static Mh2Feed old_feed(int specskip, bool waited, int moment)
{
    (void)specskip;
    (void)waited;
    if (moment >= 0)
        return Mh2Feed::MOMENT;
    return Mh2Feed::PLAN;
}

static void cases(Mh2Feed (*feed)(int, bool, int))
{
    /* the moment taken by the wait: drawn from it, never from the plan's buffer, whatever was decided before */
    CHECK(feed(0, true, -1) == Mh2Feed::WAITED);
    CHECK(feed(0, true, 0) == Mh2Feed::WAITED);
    CHECK(feed(0, true, 3) == Mh2Feed::WAITED);
    /* a moment decided before */
    CHECK(feed(0, false, 0) == Mh2Feed::MOMENT);
    CHECK(feed(0, false, 2) == Mh2Feed::MOMENT);
    /* no moment: the plan */
    CHECK(feed(0, false, -1) == Mh2Feed::PLAN);
}

int main(int argc, char **argv)
{
    const bool control = argc > 1;
    const char *form = "release";
    cases(control ? old_feed : mh2gs_feed);
    if (control) {
        printf("mh2gs_feed_test (%s build) control: %d checks failed (must be more than 0)\n", form, failures);
        return failures > 0 ? 0 : 1;
    }
    printf("mh2gs_feed_test (%s build): %d checks failed\n", form, failures);
    return failures == 0 ? 0 : 1;
}
