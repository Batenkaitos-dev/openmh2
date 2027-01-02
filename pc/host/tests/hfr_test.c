/* The timing of the frame rates above 60 (hfr.c): the alphas of a game frame, the clock, the divider and the step down. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hfr.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("hfr_test: line %d: %s\n", __LINE__, #c); failures++; } } while (0)

/* A card that takes MS milliseconds for each picture, behind the host's schedule at 60 (hf_poll and hf_wait_old in gs.c, with the rules of hfr.c):
 * a game frame asks for its real and its in-between picture, the library's ring keeps 16 copies and waits for the oldest before its place is used
 * again, and the copies are looked at every millisecond between two frames. STEADY: the game keeps real time by its own clock (the old step down
 * may count). From DEAD_AT on (0: never) the card finishes nothing. For SECONDS after the start: the longest time the window was given nothing, the
 * pictures given, the first step down (0: none), and the game frames of the last ten seconds. */
typedef struct Sim {
    double gap, down;
    int given, lost, frames;
} Sim;
static Sim sim_card(double ms, double seconds, int hiccup_at, int dead_at)
{
    enum { RING = 16 };
    struct { double tau, begun, done; int id, slow; } pend[RING + 4];
    double ring[RING] = {0}, now = 0, card = 0, last = 0, given_tau = 0, due = 0;
    int np = 0, id = 0, stuck = 0;
    Sim r = {0, 0, 0, 0, 0};
    HfrSlow s = {0, 0, 0};
    hfr_slow_hold(&s);
    while (now < seconds * 1000) {
        int look = now < due ? 1 : 2;   /* 1: a look between two frames; 2: the next frame is due */
        for (;;) {
            double newer = given_tau;
            int keep = 0;
            for (int i = 0; i < np; i++)
                if (id - pend[i].id < RING && pend[i].done <= now && pend[i].tau > newer)
                    newer = pend[i].tau;
            for (int i = 0; i < np; i++) {
                const int gone = id - pend[i].id >= RING, done = !gone && pend[i].done <= now;
                if (!gone && !done && !hfr_overdue_drop(now * 1e6, pend[i].tau * 1e6, newer * 1e6)) {
                    if ((now - pend[i].begun) * 1e6 >= HFR_SLOW_NS)
                        pend[i].slow = 1;
                    pend[keep++] = pend[i];
                    continue;
                }
                if (done) {
                    stuck = 0;
                    if (now - last > r.gap)
                        r.gap = now - last;
                    last = now;
                    r.given++;
                    if (pend[i].tau > given_tau)
                        given_tau = pend[i].tau;
                } else
                    r.lost++;
                if (hfr_slow_pic(&s, !done || pend[i].slow, 60) && r.down == 0)
                    r.down = now;
            }
            np = keep;
            if (look == 1 || !np || !hfr_wait_due(now * 1e6, pend[0].begun * 1e6, stuck))
                break;
            if (pend[0].done > now + HFR_WAIT_MAX_NS / 1e6) {   /* hf_wait_old: waited for in vain */
                now += HFR_WAIT_MAX_NS / 1e6;
                stuck = 1;
                break;
            }
            now = pend[0].done > now ? pend[0].done : now + 0.5;
        }
        if (look == 1) {
            now += 1;
            continue;
        }
        for (int k = 0; k < 2; k++) {
            const double cost = hiccup_at && now >= hiccup_at && now < hiccup_at + 40 ? 300 : ms;
            id++;
            if (ring[id % RING] > now && ring[id % RING] < 1e29)   /* (a wait on a lost card returns at once) */
                now = ring[id % RING];   /* the ring waits for its oldest copy */
            card = dead_at && now >= dead_at ? 1e30 : (card > now ? card : now) + cost;
            ring[id % RING] = card;
            if (np < RING + 4) {
                pend[np].tau = now + 16.7 * (k + 1);
                pend[np].begun = now;
                pend[np].done = card;
                pend[np].id = id;
                pend[np].slow = 0;
                np++;
            }
        }
        r.frames += now >= (seconds - 10) * 1000;
        due = due + 33.37 > now ? due + 33.37 : now;
        now += 0.1;
    }
    if (now - last > r.gap)
        r.gap = now - last;
    return r;
}

/* The plan's refreshes against the presenter's when a frame every refresh becomes a frame every second one, from either refresh: the largest distance in ns. */
static double beat_apart(int follow)
{
    const double rd = 1e9 / 165.0;
    double worst = 0;
    for (int odd = 0; odd < 2; odd++) {
        double next = 1e9, ref = 0;
        for (int i = 0; i < 40 + odd; i++)   /* every refresh: a present waits for each */
            hfr_beat(next, 1, rd, follow, &next, &ref);
        ref = follow ? ref : 1e9;            /* (the last one that waited can be any refresh: here an even one) */
        for (int i = 0; i < 400; i++) {      /* every second refresh: none waits, each returns half a millisecond after its call */
            hfr_beat(next - 1.9e6, 0, 2 * rd, follow, &next, &ref);
            const double d = fabs(remainder(next - ref, 2 * rd));
            worst = d > worst ? d : worst;
        }
    }
    return worst;
}

/* A renderer that takes MS milliseconds of the card for one drawing of a step's stream (on_vsync and hf_left_out in gs.c, with hfr_behind and hfr_behind_step): a step with in-between
 * frames is drawn once for each and twice for the real one, a step without them once; the library waits for the oldest of its 16 copies before it begins another, and the game waits when
 * ten steps lie in the ring. From the rate 144 (a display of 165 Hz) down, as the rule says, for a minute: how long after the game's VSync a real frame was finished at worst, for how long in
 * all it was more than 100 ms, the rate at the end and the steps down. HITCH (0: none): a stop of the renderer of that many milliseconds in the tenth second. */
typedef struct Behind {
    double worst, late_ms;
    int rate, downs, left;
} Behind;
static Behind sim_behind(double ms, double hitch)
{
    enum { RING = 16 };
    double ring[RING] = {0}, begun[RING] = {0}, now = 0, card = 0, shift = 0, took[2000] = {0};
    int id = 0;
    Behind r = {0, 0, 144, 0, 0};
    HfrBehind b = {0, 0, 0};
    hfr_behind_hold(&b);
    for (int k = 0; k < 1800; k++) {
        const double period = 2 * HFR_VBLANK_NS / 1e6;
        if (k >= 10 && took[k - 10] > k * period + shift)   /* the ring is full: the game stands until a step is taken from it */
            shift = took[k - 10] - k * period;
        const double t = k * period + shift;
        double age = 0;
        if (now < t)
            now = t;
        took[k] = now;
        if (hitch > 0 && k == 300)
            now += hitch;
        for (int i = id < RING ? 1 : id - RING + 1; i <= id; i++)
            if (ring[i % RING] > now) {   /* the oldest copy the card has not finished */
                age = now - begun[i % RING];
                break;
            }
        const int left = r.rate > 30 && hfr_behind((now - t) * 1e6, age * 1e6);
        const int down = r.rate > 30 ? hfr_behind_step(&b, left) : 0;
        const int mids = left || r.rate <= 30 ? 0 : r.rate <= 60 ? 1 : (int)(165.0 / hfr_divider(165, r.rate) / 30 - 0.5);
        r.left += left;
        for (int p = 0; p <= mids; p++) {
            id++;
            if (ring[id % RING] > now)
                now = ring[id % RING];
            card = (card > now ? card : now) + ms;
            ring[id % RING] = card;
            begun[id % RING] = now;
            now += 0.5;
            if (!p) {
                const double d = card - t;
                r.worst = d > r.worst ? d : r.worst;
                r.late_ms += d > 100 ? period : 0;
            }
        }
        if (mids)
            card += ms;   /* the real stream once more, for good */
        if (down) {
            r.rate = down == 2 ? 30 : hfr_step_down(r.rate, 165);
            r.downs++;
        }
    }
    return r;
}

/* The timed presenter (hf_pick and hf_presented in present.c) for ten seconds at a display of 165 Hz, a new frame every DIVIDER-th refresh, the window asked to paint itself again every ASK_MS
 * (0: never): the other frames it showed in a second. A present is shown at the next free refresh, and the next one waits until it is. AT_ONCE: the rule before, a repaint drawn when it is asked for. */
static double sim_repaint(int divider, double ask_ms, int at_once)
{
    const double rd = 1e9 / 165.0, R = rd * divider, margin = 2.5e6 < 0.4 * R ? 2.5e6 : 0.4 * R;
    double now = 0, next = R, pick = R - margin, shown = 0, ask = 0;
    long have = 0, other = 0;
    int asked = 0;
    while (now < 10e9) {
        if (ask_ms > 0 && now >= ask) {
            asked = 1;
            ask = now + ask_ms * 1e6;
        }
        const int early = now < pick && !hfr_look(now, pick, 2.3e6);
        if (early && !(at_once && asked)) {
            now += 0.25e6;
            continue;
        }
        if (!early) {
            now = now < pick ? pick : now;
            const long frame = (long)floor((next + R / 2) / R);   /* the newest one whose time has come */
            if (frame == have && !asked) {
                next += R;
                pick = next - margin;
                continue;
            }
            other += frame != have;
            have = frame;
        }
        const double t0 = now;
        now = (shown > now ? shown : now) + 0.2e6;   /* the one before is on the display now */
        shown = (floor((now > shown ? now : shown) / rd) + 1) * rd;
        const int waited = now - t0 > 0.25 * R;
        next = (waited ? now : next) + R;
        if (next + R / 2 < now)
            next = now + R;
        pick = next - margin;
        asked = 0;
    }
    return (double)other / 10;
}

/* What hf_poll does with what is due (gs.c), at POLLS looks behind each other with nothing new found due: the steps down, and the rate they lead to from *RATE. */
static int polls_down(HfrDue *d, int *rate, int polls)
{
    int downs = 0;
    for (int i = 0; i < polls; i++) {
        const int due = *rate > 30 ? hfr_due_take(d) : 0;   /* (at 30 there are no copies to look at: hf_poll does nothing) */
        if (!due)
            continue;
        *rate = due == HFR_DUE_TO30 ? 30 : hfr_step_down(*rate, 165);
        hfr_due_clear(d);
        downs++;
    }
    return downs;
}

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0] == 'b') {   /* "beat": the control, the rule that does not follow: must fail */
        CHECK(beat_apart(0) < 1e5);
        printf(failures ? "hfr_test beat control: %d FAILED\n" : "hfr_test beat control: all passed\n", failures);
        return failures ? 1 : 0;
    }
    CHECK(beat_apart(1) < 1e5);
    {   /* no refresh seen yet stays so; a late present begins the beat anew, and the plan with it */
        double next = 5e6, ref = 0;
        hfr_beat(4e6, 0, 6e6, 1, &next, &ref);
        CHECK(ref == 0 && next == 11e6);
        ref = 5e6;
        hfr_beat(40e6, 0, 6e6, 1, &next, &ref);
        CHECK(next == 46e6 && ref == next);
    }
    uint16_t a[HFR_MAX];
    double tau[HFR_MAX];

    if (argc > 1 && argv[1][0] == 'r') {   /* "repaint": the control, a repaint drawn at once: must fail */
        CHECK(sim_repaint(2, 6.5, 1) > 75);
        printf(failures ? "hfr_test repaint control: %d FAILED\n" : "hfr_test repaint control: all passed\n", failures);
        return failures ? 1 : 0;
    }
    for (int d = 1; d <= 2; d++) {   /* a window that is asked to paint itself all the time shows as many frames as one that is not */
        const double calm = sim_repaint(d, 0, 0), busy = sim_repaint(d, 6.5, 0);
        printf("a frame every %d refresh(es): %.1f other frames a second, %.1f with repaints all the time; drawn at once: %.1f\n", d, calm, busy, sim_repaint(d, 6.5, 1));
        CHECK(calm > 160.0 / d && busy > 160.0 / d);
    }

    /* the rate a setting gives, and the in-between pictures' ring: made at 60 and above, never at 30. "control": the same checks with the
     * ring asked of 30, which must fail (the test is registered WILL_FAIL) */
    if (argc > 1 && argv[1][0] == 'c') {
        CHECK(!hfr_pass_ring(hfr_rate_rule(60, 24)));
        CHECK(hfr_pass_ring(hfr_rate_rule(30, 24)));
        printf(failures ? "hfr_test control: %d FAILED\n" : "hfr_test control: all passed\n", failures);
        return failures ? 1 : 0;
    }
    CHECK(hfr_rate_rule(0, 24) == 30 && hfr_rate_rule(30, 24) == 30 && hfr_rate_rule(30, 2) == 30);
    CHECK(hfr_rate_rule(60, 24) == 60 && hfr_rate_rule(60, 2) == 60);
    CHECK(hfr_rate_rule(120, 8) == 120 && hfr_rate_rule(144, 8) == 144 && hfr_rate_rule(144, 24) == 144);
    CHECK(hfr_rate_rule(120, 7) == 60 && hfr_rate_rule(144, 7) == 60 && hfr_rate_rule(144, 4) == 60);
    CHECK(!hfr_pass_ring(hfr_rate_rule(0, 24)) && !hfr_pass_ring(hfr_rate_rule(30, 24)));
    CHECK(hfr_pass_ring(hfr_rate_rule(60, 24)) && hfr_pass_ring(hfr_rate_rule(120, 24)) && hfr_pass_ring(hfr_rate_rule(144, 24)));
    CHECK(hfr_pass_ring(hfr_rate_rule(144, 4)));

    /* 120 Hz with the grid on the real picture: alphas 1/4, 2/4, 3/4 */
    int n = hfr_plan(1e9, 1e9, 1e9 / 120.0, 1, a, tau, HFR_MAX);
    CHECK(n == 3 && a[0] == 64 && a[1] == 128 && a[2] == 192);
    CHECK(fabs(tau[1] - (1e9 + 2e9 / 120.0)) < 1.0);

    /* 144 Hz at every phase: four or five refreshes a game frame (one of them the real picture when its alpha is small), steps of R / P */
    int minn = 99, maxn = 0;
    for (int ph = 0; ph < 100; ph++) {
        double ref = 5e8 + ph * (1e9 / 144.0) / 100.0;
        n = hfr_plan(1e9, ref, 1e9 / 144.0, 1, a, tau, HFR_MAX);
        if (n < minn) minn = n;
        if (n > maxn) maxn = n;
        for (int i = 1; i < n; i++)
            CHECK(abs((int)a[i] - (int)a[i - 1] - 53) <= 1);   /* 0.2083 * 256 = 53.3 */
        for (int i = 0; i < n; i++)
            CHECK(a[i] >= 8 && a[i] <= 255 && tau[i] >= 1e9);
    }
    CHECK(minn == 4 && maxn == 5);

    /* a 60 Hz display with 144 chosen: the grid is the display's (divider 1): two pictures a game frame, 0.5 of a frame apart */
    n = hfr_plan(1e9, 1e9 + 3e6, HFR_VBLANK_NS, 1, a, tau, HFR_MAX);
    CHECK(n == 2 && a[0] == 23 && a[1] == 151);

    /* a 240 Hz display with 144 chosen: every second refresh: 120 pictures a second */
    CHECK(hfr_divider(240, 144) == 2 && hfr_divider(240, 120) == 2);
    n = hfr_plan(1e9, 1e9, 1e9 / 240.0, 2, a, tau, HFR_MAX);
    CHECK(n == 3);
    CHECK(hfr_divider(144, 120) == 1 && hfr_divider(60, 144) == 1 && hfr_divider(165, 144) == 1 && hfr_divider(360, 144) == 3);

    /* the clock: a steady arrival with jitter, a late record, a jump */
    HfrClock c = {0};
    double t = 1e9, e = 0;
    for (int i = 1; i <= 200; i++) {
        t += HFR_VBLANK_NS;
        double jitter = (i % 7 == 0 ? 3e6 : (i % 3) * 2e5);
        e = hfr_clock(&c, t + jitter, (uint64_t)i);
    }
    CHECK(fabs(e - t) < 1.5e6);
    double e2 = hfr_clock(&c, t + HFR_VBLANK_NS + 5e5, 201);
    CHECK(fabs(e2 - (t + HFR_VBLANK_NS)) < 1e6);
    double e3 = hfr_clock(&c, t + 5e8, 202);   /* half a second later: a pause */
    CHECK(e3 == t + 5e8);

    /* the core's timeline (the stamps of the second pass): a game frame that ends late and its VBlank right after it (the pairs of a heavy step: 15 ms and 1 ms after
     * their VBlanks) is not a jump on the timeline, and is one by the rule with no timeline; a break of the timeline is a jump at once */
    {
        HfrClock a1 = {0}, a0 = {0};
        int resets1 = 0, resets0 = 0, r;
        double ta = 5e9, ea = 0;
        for (int i = 1; i <= 400; i++) {
            ta += HFR_VBLANK_NS;
            double late = (i & 1) ? 15e6 : 1e6;   /* the frame's own VBlank ends 15 ms after its due time, the next one 1 ms after */
            ea = hfr_clock_timeline(&a1, ta + late, (uint64_t)i, 1, &r);
            resets1 += r && i > 1;
            hfr_clock_timeline(&a0, ta + late, (uint64_t)i, 0, &r);
            resets0 += r && i > 1;
        }
        CHECK(resets1 == 0);                     /* on the timeline: no jump */
        CHECK(resets0 > 100);                    /* the control: the same arrivals with no timeline reset again and again */
        CHECK(fabs(ea - ta - 8e6) < 2.5e6);      /* and the estimate sits among the arrivals (their mean is 8 ms late) */
        double eb = hfr_clock_timeline(&a1, ta + HFR_VBLANK_NS + 5e5, 401, 2, &r);   /* the timeline broke: the arrival */
        CHECK(r == 1 && eb == ta + HFR_VBLANK_NS + 5e5);
        double ec = hfr_clock_timeline(&a1, ta + 4 * HFR_VBLANK_NS, 404, 1, &r);   /* a gap of a few VBlanks on the timeline is no jump */
        CHECK(r == 0 && fabs(ec - (ta + 4 * HFR_VBLANK_NS)) < 2e6);
        double ed = hfr_clock_timeline(&a1, ta + 20 * HFR_VBLANK_NS, 424, 1, &r);   /* a gap of over 8 VBlanks is */
        CHECK(r == 1 && ed == ta + 20 * HFR_VBLANK_NS);
    }

    /* 60: the one picture at half a step, at b + a VBlank */
    n = hfr_plan_half(1e9, a, tau);
    CHECK(n == 1 && a[0] == 128 && fabs(tau[0] - (1e9 + HFR_VBLANK_NS)) < 1.0);
    /* the step down (hfr_step_down): above 60, the display's next rate that takes a third of the pictures away or more, as long as it is more
     * than 60 a second; else 60; from 60, 30. The way up (hfr_step_up) is the way down, a step at a time. Built with HFR_DOWN_OLD (the rule
     * before: 144, 120, 60, 30, and straight back to the rate asked) the checks of the rates between fail. */
    CHECK(hfr_step_down(144, 165.0) == 83 && hfr_step_down(120, 165.0) == 83 && hfr_divider(165.0, 83) == 2);
    CHECK(hfr_step_down(83, 165.0) == 60 && hfr_step_down(60, 165.0) == 30);
    CHECK(hfr_step_down(144, 144.0) == 72 && hfr_step_down(120, 144.0) == 72 && hfr_divider(144.0, 72) == 2 && hfr_step_down(72, 144.0) == 60);
    CHECK(hfr_step_down(144, 240.0) == 80 && hfr_step_down(120, 240.0) == 80 && hfr_divider(240.0, 80) == 3 && hfr_step_down(80, 240.0) == 60);
    CHECK(hfr_step_down(144, 60.0) == 60 && hfr_step_down(144, 75.0) == 60 && hfr_step_down(144, 120.0) == 60 && hfr_step_down(120, 120.0) == 60);
    CHECK(hfr_step_down(144, 180.0) == 90 && hfr_divider(180.0, 90) == hfr_divider(180.0, 120) && hfr_step_down(90, 180.0) == 60);
    CHECK(hfr_step_down(60, 60.0) == 30 && hfr_step_down(144, 0.0) == 60 && hfr_step_down(30, 165.0) == 30);
    CHECK(hfr_step_up(60, 144, 165.0) == 83 && hfr_step_up(83, 144, 165.0) == 144 && hfr_step_up(30, 144, 165.0) == 60);
    CHECK(hfr_step_up(60, 144, 60.0) == 144 && hfr_step_up(60, 120, 120.0) == 120 && hfr_step_up(144, 144, 165.0) == 144);
    CHECK(hfr_step_up(60, 144, 240.0) == 80 && hfr_step_up(80, 144, 240.0) == 144);
    {
        /* every display from 50 to 500 Hz at both settings: each step is lower; a step between two rates above 60 leaves two thirds of the
         * pictures at the most and more than 60 a second, on the display's own grid; the way ends at 30 in 6 steps at the most, and
         * hfr_step_up from each rate gives the rate before */
        int hz, s, between = 0;
        for (hz = 50; hz <= 500; hz++)
            for (s = 0; s < 2; s++) {
                const int asked = s ? 144 : 120;
                int r = asked, steps = 0;
                while (r > 30 && steps < 8) {
                    const int nx = hfr_step_down(r, (double)hz);
                    CHECK(nx < r && (r <= 60 || nx >= 60));
                    if (nx > 60) {
                        const double before = (double)hz / hfr_divider((double)hz, r), after = (double)hz / hfr_divider((double)hz, nx);
                        CHECK(after <= before * 2.0 / 3.0 + 1e-9 && after > 60.0 && fabs(after - (double)nx) <= 0.5);
                        between++;
                    }
                    CHECK(hfr_step_up(nx, asked, (double)hz) == r);
                    r = nx;
                    steps++;
                }
                CHECK(r == 30 && steps <= 6);
            }
        CHECK(between > 300);   /* (most displays above 120 Hz have a rate between) */
    }

    /* the step back up (hfr_back_down, hfr_back_window): at 60 after a step down from 144, HFR_UP_WINDOWS windows in a row with fewer than 4
     * late take the rate back to 144; a window of 4 or more starts the count again; each step down that comes again doubles the windows asked,
     * up to HFR_UP_DOUBLINGS times; below 60, at the rate asked or before any step down, nothing. Built with HFR_BACK_OLD (the rule before: a step
     * down is for the rest of the run) the first two fail. */
    {
        HfrBack bk;
        int w, up;
        memset(&bk, 0, sizeof(bk));
        CHECK(hfr_back_window(&bk, 60, 144, 0) == 0);   /* no step down yet */
        hfr_back_down(&bk);
        for (w = 1, up = 0; w < HFR_UP_WINDOWS; w++)
            up |= hfr_back_window(&bk, 60, 144, 3);
        CHECK(up == 0 && hfr_back_window(&bk, 60, 144, 0) == 144);   /* the 20th window, not before */
        hfr_back_down(&bk);   /* the second step down: 40 windows */
        for (w = 1, up = 0; w < 2 * HFR_UP_WINDOWS; w++)
            up |= hfr_back_window(&bk, 60, 144, 0);
        up |= hfr_back_window(&bk, 60, 144, 4);   /* a window of 4 late: the count starts again */
        for (w = 1; w < 2 * HFR_UP_WINDOWS; w++)
            up |= hfr_back_window(&bk, 60, 144, 1);
        CHECK(up == 0 && hfr_back_window(&bk, 60, 144, 2) == 144);
        CHECK(bk.need == 2u * HFR_UP_WINDOWS);
        for (w = 3; w <= 8; w++)
            hfr_back_down(&bk);
        CHECK(bk.downs == 8 && bk.need == (uint32_t)HFR_UP_WINDOWS << HFR_UP_DOUBLINGS);   /* the wait stops doubling */
        for (w = 0, up = 0; w < 2000; w++)
            up |= hfr_back_window(&bk, 30, 60, 0) | hfr_back_window(&bk, 144, 144, 0) | hfr_back_window(&bk, 120, 120, 0);
        CHECK(up == 0);   /* below 60, or at the rate asked: never */
    }

    /* the presenter's look at the display's rate (hfr_refresh_due): due with no rate read yet and at t_check, as before; at once when the
     * window's display changed (fails when built with HFR_REFRESH_OLD, the 2 s look alone); not while the display stays the same. */
    CHECK(hfr_refresh_due(1e9, 3e9, 0.0, 1, 1));   /* no rate read yet */
    CHECK(hfr_refresh_due(3e9, 3e9, 1e9 / 60.0, 1, 1) && hfr_refresh_due(4e9, 3e9, 1e9 / 60.0, 2, 2));   /* at t_check and after it */
    CHECK(!hfr_refresh_due(2e9, 3e9, 1e9 / 60.0, 1, 1) && !hfr_refresh_due(2.999e9, 3e9, 1e9 / 165.0, 7, 7));   /* the same display: not before t_check */
    CHECK(hfr_refresh_due(2e9, 3e9, 1e9 / 165.0, 2, 1) && hfr_refresh_due(2e9, 3e9, 1e9 / 60.0, 1, 2));   /* the display changed: at once */

    /* the way back from 30 (hfr_back30_fall, hfr_back30_vsync): after a fall to 30, a window each HFR_BACK30_RECORDS VSync records and 60 at
     * the end of the HFR_UP_WINDOWS-th window, not before; nothing before any fall or with 30 asked; the second fall waits twice the first, the
     * doubling stops after HFR_UP_DOUBLINGS; step downs at higher rates (HfrBack) leave the first fall's wait at HFR_UP_WINDOWS. Built with
     * HFR_BACK30_OLD (the rule before: a fall to 30 is for the rest of the run) the checks of 60 fail. */
    {
        HfrBack30 b3;
        HfrBack bk;
        uint32_t r, first = 0, second = 0;
        int up = 0, f;
        memset(&b3, 0, sizeof(b3));
        memset(&bk, 0, sizeof(bk));
        for (r = 0; r < 100000; r++)
            up |= hfr_back30_vsync(&b3, 144);
        CHECK(up == 0);   /* no fall yet */
        hfr_back_down(&bk);   /* step downs at 144 and 120 before the first fall: not the falls' count */
        hfr_back_down(&bk);
        hfr_back_down(&bk);
        hfr_back30_fall(&b3);
        CHECK(b3.need == HFR_UP_WINDOWS);
        for (r = 1; r <= 100000 && !first; r++)
            if (hfr_back30_vsync(&b3, 144) == 60)
                first = r;
        CHECK(first == (uint32_t)HFR_UP_WINDOWS * HFR_BACK30_RECORDS);   /* 60 at the end of the 20th window, not before */
        for (r = 0, up = 0; r < 100000; r++)
            up |= hfr_back30_vsync(&b3, 144);
        CHECK(up == 0);   /* once back, nothing until the next fall */
        hfr_back30_fall(&b3);
        for (r = 1; r <= 100000 && !second; r++)
            if (hfr_back30_vsync(&b3, 60) == 60)
                second = r;
        CHECK(second == 2u * HFR_UP_WINDOWS * HFR_BACK30_RECORDS && second == 2 * first);   /* the second fall waits twice the first */
        for (f = 3; f <= 9; f++)
            hfr_back30_fall(&b3);
        CHECK(b3.falls == 9 && b3.need == (uint32_t)HFR_UP_WINDOWS << HFR_UP_DOUBLINGS);   /* the wait stops doubling */
        memset(&b3, 0, sizeof(b3));
        hfr_back30_fall(&b3);
        for (r = 0, up = 0; r < 100000; r++)
            up |= hfr_back30_vsync(&b3, 30);
        CHECK(up == 0);   /* 30 asked: never */
    }


    /* the live alphas: the plan predicted at an anchor against the plan of the next one (hfr_predict, hfr_match) */
    {
        const double R = 1e9 / 144.0, B0 = 2e9, REF = 1.3e9;
        HfrPlan pr, ac;
        HfrMatch mt;
        /* a steady clock: the next anchor's b is b + P exactly: every refresh takes the predicted moment of its own time */
        int np = hfr_predict(B0, REF, R, 1, 0, &pr);
        CHECK(np >= 4 && np <= 5 && fabs(pr.b - (B0 + 2 * HFR_VBLANK_NS)) < 1.0);
        ac.b = B0 + 2 * HFR_VBLANK_NS;
        ac.n = hfr_plan(ac.b, REF, R, 1, ac.alpha, ac.tau, HFR_MAX);
        hfr_match(&pr, &ac, R, HFR_LIVE_STEP_NS, &mt);
        CHECK(!mt.stale && mt.matched == ac.n && mt.bs == 0);
        for (int i = 0; i < ac.n; i++)
            CHECK(mt.use[i] == i);
        /* every phase of the display against the step: all matched when the clock is steady */
        for (int ph = 0; ph < 50; ph++) {
            double ref = 1.3e9 + ph * R / 50.0;
            hfr_predict(B0, ref, R, 1, 0, &pr);
            ac.b = B0 + 2 * HFR_VBLANK_NS;
            ac.n = hfr_plan(ac.b, ref, R, 1, ac.alpha, ac.tau, HFR_MAX);
            hfr_match(&pr, &ac, R, HFR_LIVE_STEP_NS, &mt);
            CHECK(!mt.stale && mt.matched == ac.n);
        }
        /* a clock 0.5 ms off: the step keeps its moments, each refresh its own (the grid is the display's, so the times agree), the alpha it gets is the predicted one */
        ac.b = B0 + 2 * HFR_VBLANK_NS + 5e5;
        ac.n = hfr_plan(ac.b, REF, R, 1, ac.alpha, ac.tau, HFR_MAX);
        hfr_match(&pr, &ac, R, HFR_LIVE_STEP_NS, &mt);
        CHECK(!mt.stale && mt.matched >= ac.n - 1);
        /* 1.5 ms off: the whole step is B's; its control (a tolerance of a second) keeps the moments, so the test sees the rule at work */
        ac.b = B0 + 2 * HFR_VBLANK_NS + 1.5e6;
        ac.n = hfr_plan(ac.b, REF, R, 1, ac.alpha, ac.tau, HFR_MAX);
        hfr_match(&pr, &ac, R, HFR_LIVE_STEP_NS, &mt);
        CHECK(mt.stale && mt.matched == 0 && mt.bs == ac.n);
        for (int i = 0; i < ac.n; i++)
            CHECK(mt.use[i] == -1);
        hfr_match(&pr, &ac, R, 1e9, &mt);
        CHECK(!mt.stale && mt.matched >= ac.n - 1);   /* the control: with no tolerance rule the step is not B's */
        /* the edge refresh: b moved 0.9 ms later, so the refresh at the end of the window leaves the actual plan or the one at its start comes in: it has no moment and is B's, the others match */
        int edge_seen = 0;
        for (int ph = 0; ph < 200 && !edge_seen; ph++) {
            double ref = 1.3e9 + ph * R / 200.0;
            hfr_predict(B0, ref, R, 1, 0, &pr);
            ac.b = B0 + 2 * HFR_VBLANK_NS + 9e5;
            ac.n = hfr_plan(ac.b, ref, R, 1, ac.alpha, ac.tau, HFR_MAX);
            hfr_match(&pr, &ac, R, HFR_LIVE_STEP_NS, &mt);
            if (mt.bs == 1 && !mt.stale) {
                edge_seen = 1;
                CHECK(mt.matched == ac.n - 1);
                int k = 0;
                for (int i = 0; i < ac.n; i++)
                    k += mt.use[i] < 0;
                CHECK(k == 1);
            }
        }
        CHECK(edge_seen);
        /* 60: the one moment at 128; a steady clock matches it, a late b is B's */
        hfr_predict(B0, 0, 0, 1, 1, &pr);
        ac.b = B0 + 2 * HFR_VBLANK_NS;
        ac.n = hfr_plan_half(ac.b, ac.alpha, ac.tau);
        hfr_match(&pr, &ac, HFR_VBLANK_NS * 2, HFR_LIVE_STEP_NS, &mt);
        CHECK(pr.n == 1 && pr.alpha[0] == 128 && !mt.stale && mt.matched == 1 && mt.use[0] == 0);
        ac.b += 2e6;
        ac.n = hfr_plan_half(ac.b, ac.alpha, ac.tau);
        hfr_match(&pr, &ac, HFR_VBLANK_NS * 2, HFR_LIVE_STEP_NS, &mt);
        CHECK(mt.stale && mt.bs == 1);
    }

    {   /* the presenter's choice (hfr_pick, hfr_queue_take): a picture is never shown after a later one. At 60: the real picture of a step at
         * b, its in-between picture at b + 1 VBlank, the next real picture at b + 2 VBlanks. Built with HFR_PICK_OLD (the rule before) these
         * checks fail: host_hfr_pick_control. */
        const uint64_t b = 1000000000ull, vb = (uint64_t)HFR_VBLANK_NS;
        uint64_t qt[4] = {0};
        int qu[4] = {0}, older = -1;
        uint32_t drop = 99;
        /* in order: the in-between picture is chosen at its refresh, the real one before it dropped as older than the chosen */
        qt[0] = b; qu[0] = 1; qt[1] = b + vb; qu[1] = 1;
        int c = hfr_pick(qt, qu, 4, (double)(b + vb) + vb / 2.0, b - 2 * vb, &drop, &older);
        CHECK(c == 1 && drop == 1u && older == 0);
        /* the next real picture was shown (b + 2 VBlanks); then the in-between picture's copy finishes late: the queue refuses it */
        CHECK(hfr_queue_take(b + vb, b + 2 * vb) == -1);
        CHECK(hfr_queue_take(b + 2 * vb, b + 2 * vb) == 0 && hfr_queue_take(b + 3 * vb, b + 2 * vb) == 1);
        /* and the choice, had it reached the queue: not shown, dropped, counted; the shown picture stays (-1) */
        memset(qu, 0, sizeof(qu));
        qt[2] = b + vb; qu[2] = 1;
        c = hfr_pick(qt, qu, 4, (double)(b + 3 * vb), b + 2 * vb, &drop, &older);
        CHECK(c == -1 && drop == 4u && older == 1);
        /* beside a later in-between picture of the next step: that one is chosen, the late one dropped as older than the shown */
        qt[3] = b + 3 * vb; qu[3] = 1;
        c = hfr_pick(qt, qu, 4, (double)(b + 3 * vb) + vb / 2.0, b + 2 * vb, &drop, &older);
        CHECK(c == 3 && drop == 4u && older == 1);
        /* the picture shown queued again (the same time): nothing new, dropped, not counted as older */
        memset(qu, 0, sizeof(qu));
        qt[0] = b + 2 * vb; qu[0] = 1;
        c = hfr_pick(qt, qu, 4, (double)(b + 3 * vb), b + 2 * vb, &drop, &older);
        CHECK(c == -1 && drop == 1u && older == 0);
        /* a picture whose time is not yet: kept for a later refresh */
        memset(qu, 0, sizeof(qu));
        qt[1] = b + 4 * vb; qu[1] = 1;
        c = hfr_pick(qt, qu, 4, (double)(b + 3 * vb), b + 2 * vb, &drop, &older);
        CHECK(c == -1 && drop == 0u && older == 0);
    }

    {   /* a card too slow for the setting (sim_card). The window is given a picture at least every quarter of a second, and at 60 the step down comes
         * with the 180th picture (HFR_SLOW_HOLD and a window; 3.3 s on a card of 18.5 ms a picture); built with HFR_LATE_OLD the window stands still, with HFR_SLOW_OLD no step down comes (their checks fail). A card that
         * keeps up loses nothing and never steps down here, nor does one with a single hiccup of 0.6 s. */
        const double slow[] = {18.5, 22, 30, 45, 60, 100};
        for (size_t i = 0; i < sizeof(slow) / sizeof(slow[0]); i++) {
            const Sim r = sim_card(slow[i], 60, 0, 0);
            printf("a card of %.1f ms a picture: longest gap %.0f ms, %d given, %d lost, step down at %.0f ms\n", slow[i], r.gap, r.given, r.lost, r.down);
            CHECK(r.gap <= 250);
            CHECK(r.down > 0 && r.down <= (HFR_SLOW_HOLD + 60 + 10) * slow[i]);
        }
        const Sim good = sim_card(6, 60, 0, 0), once = sim_card(6, 60, 20000, 0), dead = sim_card(6, 60, 0, 20000);
        CHECK(good.lost == 0 && good.down == 0 && good.gap < 50 && good.given > 3500);
        printf("a card of 6 ms with one hiccup: longest gap %.0f ms, %d lost, step down at %.0f ms\n", once.gap, once.lost, once.down);
        CHECK(once.down == 0 && once.gap < 700);
        printf("a card that dies: %d game frames in the last ten seconds (%d with a good card)\n", dead.frames, good.frames);
        CHECK(good.frames > 290 && dead.frames > 290);   /* the game goes on behind a dead card; built with HFR_STUCK_OLD it crawls */
        HfrSlow s = {0, 0, 0};
        int down = 0;
        for (int i = 0; i < 6000; i++) {   /* the pause, a fast-forward or a loading screen every half a second: never */
            if (i % 30 == 0)
                hfr_slow_skip(&s);
            down |= hfr_slow_pic(&s, 1, 60);
        }
        CHECK(down == 0);
        hfr_slow_hold(&s);   /* after a load: the first HFR_SLOW_HOLD pictures are left out, then a window of the rate */
        int first = 0;
        for (int i = 1; i <= 400 && !first; i++)
            if (hfr_slow_pic(&s, 1, 60))
                first = i;
        CHECK(first == HFR_SLOW_HOLD + 60);
    }

    {   /* a renderer that falls behind (sim_behind): a real frame comes more than a tenth of a second after the game for two seconds in all at the most, and the rate at the
         * end is one the card holds. Built with HFR_BEHIND_OLD everything comes late for the whole minute. */
        const double ms[] = {3, 5, 6.5, 8, 10, 12, 16, 22};
        for (size_t i = 0; i < sizeof(ms) / sizeof(ms[0]); i++) {
            const Behind r = sim_behind(ms[i], 0);
            printf("a step's stream drawn in %.1f ms, from 144: at worst %.0f ms after the game, %.0f ms in all over 100 ms; %d steps down, %d at the end, %d steps without in-between frames\n",
                   ms[i], r.worst, r.late_ms, r.downs, r.rate, r.left);
            CHECK(r.worst <= 300 && r.late_ms <= 2100);
            CHECK(ms[i] > 4 || (r.downs == 0 && r.left == 0));
        }
        const Behind h = sim_behind(3, 400);
        printf("one hitch of 400 ms: %d steps down, %d steps without in-between frames\n", h.downs, h.left);
        CHECK(h.downs == 0 && h.left > 0);
    }

    {   /* what is due is done once, and an old note is no reason later. Built with HFR_DUE_OLD one cause is two steps down, and the way back from 30 ends at the first look. */
        HfrDue d = {0, 0};
        int rate = 144;
        CHECK(polls_down(&d, &rate, 10) == 0 && rate == 144);
        d.behind = 1;
        CHECK(polls_down(&d, &rate, 10) == 1 && rate == hfr_step_down(144, 165));
        rate = 144;
        d.behind = 2;
        CHECK(polls_down(&d, &rate, 10) == 1 && rate == 30);
        rate = 144;
        d.slow = 1;
        CHECK(polls_down(&d, &rate, 10) == 1 && rate == hfr_step_down(144, 165));
        rate = 144;
        d.slow = 1;   /* both in one step */
        d.behind = 1;
        const int both = polls_down(&d, &rate, 10);
        printf("both rules at one step, from 144: %d steps down, to %d\n", both, rate);
        CHECK(both == 1 && rate == hfr_step_down(144, 165));
        d.slow = 0;
        d.behind = 0;
        rate = 60;
        d.slow = 1;   /* both at 60: down to 30; then the first try of 60 (hf_back_from_30) */
        d.behind = 1;
        CHECK(polls_down(&d, &rate, 10) == 1 && rate == 30);
        rate = 60;
        hfr_due_clear(&d);
        const int back = polls_down(&d, &rate, 10);
        printf("the first try back from 30 with nothing new due: %d steps down, at %d\n", back, rate);
        CHECK(back == 0 && rate == 60);
        d.slow = 1;   /* a loaded state (hf_before_vsync) */
        d.behind = 1;
        hfr_due_clear(&d);
        CHECK(polls_down(&d, &rate, 10) == 0 && rate == 60);
    }

    printf(failures ? "hfr_test: %d FAILED\n" : "hfr_test: all passed\n", failures);
    return failures ? 1 : 0;
}
