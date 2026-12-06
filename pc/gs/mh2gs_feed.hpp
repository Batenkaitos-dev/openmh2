/* Which stream an in-between picture of a step is drawn from (vsync_rf in mh2gs.cpp). Part of the port (CC0 1.0).
 *
 * The choice is made the same way in a release and in a development build: a picture whose moment of the pass was taken by the
 * wait by picture is drawn from that moment; a picture whose moment was decided before is drawn from it; any other is the second
 * renderer's plan (its vertices made by the vertex worker, which is waited for). Only the development test MH2GS_SPECSKIP=2
 * (the real chain drawn again) is left out of a release.
 *
 * A release that took the moment by the wait and still drew the plan's buffer drew a buffer the worker had not made for this
 * step (a plan cut leaves the buffer of an earlier step; at 120 and 144 frames a second the worker may be rewriting it): the
 * pictures were wrong, and a step longer than that buffer read past its end. Keep the choice here, outside any guard of the
 * caller, so that tests/mh2gs_feed_test.cpp sees it in both builds. */
#ifndef MH2GS_FEED_HPP
#define MH2GS_FEED_HPP

enum class Mh2Feed
{
    REAL,     /* (development) the real chain drawn again */
    WAITED,   /* the moment the wait by picture took */
    MOMENT,   /* the moment decided before the pictures */
    PLAN      /* the second renderer's plan: the vertex worker's buffer */
};

/* specskip: MH2GS_SPECSKIP's value (development builds; 0 in a release); waited: the wait by picture took this picture's moment;
 * moment: the moment decided before the pictures, -1 for none */
static inline Mh2Feed mh2gs_feed(int specskip, bool waited, int moment)
{
    (void)specskip;
    if (waited)
        return Mh2Feed::WAITED;
    if (moment >= 0)
        return Mh2Feed::MOMENT;
    return Mh2Feed::PLAN;
}

#endif
