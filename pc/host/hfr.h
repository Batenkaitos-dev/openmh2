/*
 * The timing of the frame rates above 60 (120 and 144 frames per second): the logic with no SDL in it, so that a test can run it.
 * In short: the display follows a line from the real picture n-1 to the real picture n,
 * and each refresh shows the point of that line at its own time. gs.c asks for the in-between pictures of the refreshes of the coming frame
 * (hfr_plan), present.c shows the picture whose time it is.
 */
#ifndef MH2_HFR_H
#define MH2_HFR_H

#include <stdint.h>

#define HFR_VBLANK_NS 16683350.0   /* the core's VBlank period (pc/core/ipc/host_ipc.c VBLANK_NS) */
#define HFR_MAX 6                  /* in-between pictures to a game frame (mh2gs.h MH2GS_MAX_MIDS) */

/* The time of the VSyncs. The core waits for real time at each VBlank, so the records reach the GS thread every VBLANK_NS to within
 * the thread's own delay; the estimate moves by an eighth of the error and starts again at the arrival of a record that is more than
 * 8 ms off (a pause, a fast-forward, a load, a hitch). */
typedef struct HfrClock {
    double est;        /* the estimated time of the last VSync, ns */
    uint64_t vblank;   /* its VBlank number */
    int have;
    uint32_t steady;   /* records in a row that arrived on the estimate (a pause, a fast-forward or a hitch sets it to 0) */
} HfrClock;

/* Takes the arrival of the record of VBlank `vblank`; returns the estimate for it. */
double hfr_clock(HfrClock *c, double arrival_ns, uint64_t vblank);

/* The same with the core's timeline (the stamp of a VSync record): state 0, no timeline (the rule above); 1, the VBlank was paced on the core's own timeline: its step
 * may end late by any time without being a jump (the estimate follows by at most 1 ms a VBlank); 2, the timeline began or broke at this VBlank (a pause, a stall,
 * a change of speed): the estimate is the arrival. *reset (if not NULL) is 1 when the estimate was taken from the arrival (also the first). */
double hfr_clock_timeline(HfrClock *c, double arrival_ns, uint64_t vblank, unsigned state, int *reset);

/* How many refreshes to a picture: round(refresh rate / chosen rate), at least 1. */
int hfr_divider(double refresh_hz, int rate);

/* The in-between pictures of the game frame whose real picture is shown at b_ns (the time of its VSync plus one VBlank): for the
 * refreshes of the grid ref_ns + k * refresh_ns * divider that fall in [b - R/2, b + 2 VBlanks - R/2) (R: the period of the grid),
 * alpha = (t - b) / (2 VBlanks) in 1/256, and tau[i] = t. A refresh whose alpha is under 1/32 (a millisecond) shows the real picture and has no
 * entry. Returns the count (at most max); alphas rise. */
int hfr_plan(double b_ns, double ref_ns, double refresh_ns, int divider, uint16_t *alpha, double *tau, int max);

/* 60 a second: the one in-between picture of the game frame, at half a step (alpha 128) and at the time b + P / 2. Returns 1. */
int hfr_plan_half(double b_ns, uint16_t *alpha, double *tau);

/* The step down when the card cannot keep up. Above 60 the next rate is the display's own: one picture every N refreshes, N the smallest
 * that takes a third of the pictures away or more (HFR_DOWN_NUM / HFR_DOWN_DEN of them are left at the most), as long as that is still more
 * than 60 pictures a second: at 120 and 144 a display of 165 Hz (165 pictures a second) goes to 83 (82.5: every other refresh), one of 144 Hz
 * to 72, one of 240 Hz (120 a second) to 80. Where the display has no such rate (60, 75 and 120 Hz) the step is to 60; from 60 it is to 30.
 * The rate returned above 60 is the display's, rounded: hfr_divider gives N back from it. */
#define HFR_DOWN_NUM 2
#define HFR_DOWN_DEN 3
int hfr_step_down(int rate, double refresh_hz);

/* The step back up from RATE toward the rate asked: the lowest rate above RATE on hfr_step_down's way from the rate asked (30, 60, then the
 * display's rates in between, then the rate asked), so the way up is the way down, one step at a time. */
int hfr_step_up(int rate, int asked, double refresh_hz);

/* The step back up after a step down: at the lower rate (60 or more, below the rate asked), a window of 32 pictures with 4 or more late
 * starts the count again, and HFR_UP_WINDOWS other windows in a row take the rate one step up (hfr_step_up), where they are counted again
 * until the rate asked. Each step down that comes
 * again doubles the windows asked, up to HFR_UP_DOUBLINGS times (at 60 a window is about half a second: 20 windows about 11 s, at most
 * 640 windows, about 6 min). hfr_back_down is called at each step down; hfr_back_window at each window, and returns the rate asked
 * when the step up is due (the caller takes hfr_step_up's rate), or 0. */
#define HFR_UP_WINDOWS 20
#define HFR_UP_DOUBLINGS 5
typedef struct HfrBack {
    int downs;        /* the step downs so far */
    uint32_t clean;   /* windows in a row with fewer than 4 late since the last step down or the last window of 4 or more */
    uint32_t need;    /* the windows asked before the step back up (0: no step down yet) */
} HfrBack;
void hfr_back_down(HfrBack *b);
int hfr_back_window(HfrBack *b, int rate, int asked, int nl);

/* The way back from 30: after a fall to 30 (a step down from 60, or the renderer's give-up), and never with 30 asked, a window is counted for
 * each HFR_BACK30_RECORDS VSync records at 30, and after the wait's windows the rate goes to 60, from where hfr_back_window goes on toward the
 * rate asked. The falls to 30 are counted on their own (HfrBack counts the step downs at every rate): the first waits HFR_UP_WINDOWS windows
 * (about 11 s), each further fall twice the one before, HFR_UP_DOUBLINGS times at most. hfr_back30_fall is called at each fall to 30;
 * hfr_back30_vsync at each VSync record at 30, and returns 60 at the record that ends the wait's last window, else 0. */
#define HFR_BACK30_RECORDS 32
typedef struct HfrBack30 {
    int falls;          /* the falls to 30 so far */
    uint32_t records;   /* VSync records in the window being counted */
    uint32_t windows;   /* windows counted since the last fall */
    uint32_t need;      /* the windows asked before the way back (0: none asked) */
} HfrBack30;
void hfr_back30_fall(HfrBack30 *b);
int hfr_back30_vsync(HfrBack30 *b, int asked);

/* A card slower than the game's frames (4x on a small one). Each picture's copy is then finished long after its time, and three rules keep
 * the window alive and take the rate down:
 * - hfr_overdue_drop: a copy not finished HFR_OVERDUE_NS after its time is given up only when a newer picture was given to the window or
 *   is finished (NEWER_TAU, that picture's time). Lateness alone throws nothing away. Built with HFR_LATE_OLD (the rule before: given up at
 *   that age, always) the window stood still for good.
 * - hfr_wait_due: a copy begun HFR_WAIT_NS ago is waited for before the next step's pictures are asked for. The library's ring of copies
 *   waits for its oldest one and then uses its place again, so on a full card each copy would be finished and gone at the same moment. The
 *   wait costs nothing (the ring would wait next), and it holds what the card has before it to HFR_WAIT_NS. HFR_LATE_OLD: never. A copy that
 *   is not finished HFR_WAIT_MAX_NS later either is a card that finishes nothing (lost, or reset by the system): STUCK is set, and nothing
 *   is waited for again until some copy is finished, so that the game does not crawl behind a dead card.
 * - hfr_slow_pic: the step down that does not ask for a steady clock. The rule of 16 late in 32 counts only while the game is at real time,
 *   for a time on the game's clock means nothing after a pause, in a fast-forward or at a hitch; but a card this slow takes the game off
 *   real time for good, and no step ever came. Here a picture is slow by the card's own work: not finished HFR_SLOW_NS (a game frame)
 *   after its copy began, or gone from the ring. A window is RATE pictures (about a second); three quarters of them slow: 1, step down. A
 *   hiccup is shorter. hfr_slow_skip (the pause, a fast-forward, a loading screen) begins the window anew; hfr_slow_hold (the start, a
 *   loaded state, the way back from 30) also leaves the first HFR_SLOW_HOLD pictures out. Built with HFR_SLOW_OLD: never. */
#define HFR_OVERDUE_NS 50e6
#define HFR_WAIT_NS 100e6
#define HFR_WAIT_MAX_NS 250e6
#define HFR_SLOW_NS 33.4e6
#define HFR_SLOW_HOLD 120
int hfr_overdue_drop(double now_ns, double tau_ns, double newer_tau_ns);
int hfr_wait_due(double now_ns, double begun_ns, int stuck);
typedef struct HfrSlow {
    uint32_t n, slow;   /* the pictures of the window, and the slow ones among them */
    uint32_t hold;      /* pictures still left out */
} HfrSlow;
void hfr_slow_skip(HfrSlow *s);
void hfr_slow_hold(HfrSlow *s);
int hfr_slow_pic(HfrSlow *s, int slow, int rate);

/* Steps that begin behind (120 and 144 at 4x; 60 at 4x on a small card). The game goes on at its own pace while the renderer falls behind: what it
 * sent waits in the ring (ten frames of it), so everything on the screen came up to 0.4 s after the buttons, and the rules above took 2 to 5 s for
 * one step down: 9 windows of 32 frames, each of which may only add 2 ms to the lag it judges by. Two rules on the step itself:
 * - hfr_behind: a step whose VSync record is read LAG_NS after the game reached that VSync, while the oldest copy the card has not finished was
 *   begun AGE_NS ago (0: none), is behind when the lag alone is HFR_BEHIND_LAG_NS or more, or the two together HFR_BEHIND_NS. Such a step is
 *   drawn without its in-between frames: the real one alone costs a third of a step at 60 and a seventh at 144, so the next steps catch up.
 * - hfr_behind_step (each step; LEFT: it was left without them): 1, a step down, when it fell behind HFR_BEHIND_FALLS times within
 *   HFR_BEHIND_STEPS steps (1.5 s); 2, straight to 30, when HFR_BEHIND_RUN steps behind each other were left without them: the card does not catch up
 *   with the real frames alone. Steps behind each other are one fall, so a single hitch is no reason: 0.4 s of one leaves some ten steps to catch up.
 *   hfr_behind_hold (the start, a loaded state) leaves the first HFR_BEHIND_HOLD steps out of the count.
 * Both only while the game is at its own pace. Built with HFR_BEHIND_OLD: never. */
#define HFR_BEHIND_LAG_NS 25e6
#define HFR_BEHIND_NS 60e6
#define HFR_BEHIND_STEPS 45
#define HFR_BEHIND_FALLS 4
#define HFR_BEHIND_RUN 16
#define HFR_BEHIND_HOLD 60
typedef struct HfrBehind {
    uint64_t falls;     /* a bit for each step: it fell behind there (bit 0: the last step) */
    uint32_t run;       /* the steps left without in-between frames, behind each other up to the last one */
    uint32_t hold;      /* steps still left out of the count */
} HfrBehind;
int hfr_behind(double lag_ns, double age_ns);
void hfr_behind_hold(HfrBehind *b);
void hfr_behind_skip(HfrBehind *b);
int hfr_behind_step(HfrBehind *b, int left);

/* The steps down that the two rules above found due and that wait for a moment between two calls of the renderer. hfr_due_take gives the one to do
 * and forgets the rest: both rules see the same slow card, so one cause is one step down. hfr_due_clear forgets all of it: at every fall, when the
 * in-between frames are taken up again at 30, and after a loaded state, where what was due before says nothing. Built with HFR_DUE_OLD: only what is
 * taken is forgotten, and nothing by hfr_due_clear. */
#define HFR_DUE_SLOW 1     /* hfr_slow_pic: a step down */
#define HFR_DUE_BEHIND 2   /* hfr_behind_step's 1: a step down */
#define HFR_DUE_TO30 3     /* hfr_behind_step's 2: straight to 30 */
typedef struct HfrDue {
    int slow;       /* hfr_slow_pic said so */
    int behind;     /* what hfr_behind_step returned (0: nothing) */
} HfrDue;
int hfr_due_take(HfrDue *d);
void hfr_due_clear(HfrDue *d);

/* The presenter's look at the time (hf_pick in present.c), the next choice of a frame at pick_ns: 1 when the last stretch before it (last_ns) has begun, which is waited out; else 0, and nothing
 * is drawn. That holds for a window that was asked to paint itself again, too: it is drawn with the next choice, one period later at most. Drawn at once, such a repaint moved the next choice
 * a period on; with a frame every second refresh a window that was asked all the time (by a program that copies it) never came to a choice and showed one frame for as long as that went on. */
int hfr_look(double now_ns, double pick_ns, double last_ns);

/* The presenter's look at the display's refresh rate (present.c): due when no rate is read yet (refresh_ns 0), at t_check (a look every
 * 2 s), and at once when the window's display (disp, SDL's display id) is not the one the last look read (disp_last): a window moved to
 * a display of another rate takes that display's rate at the next picture. Built with HFR_REFRESH_OLD (the rule before: the 2 s look
 * alone) the display is not compared. */
int hfr_refresh_due(double now_ns, double t_check_ns, double refresh_ns, uint32_t disp, uint32_t disp_last);

/* The frame rate a setting gives on a machine of CPUS logical processors: under 60 (0 is not set) it is 30; 60 is 60; above 60 (120, 144)
 * needs HFR_MIN_CPUS logical processors (the measured floor: the pass's five helpers held the in-between pictures at 120 and 144 on eight),
 * and is 60 below it. */
#define HFR_MIN_CPUS 8
int hfr_rate_rule(int fps, int cpus);
/* The presenter's beat after a present that returned at t1 (ns). waited: it waited for a refresh, so t1 is one. R: the time a frame stands. next: the refresh this present was meant for, made into the next one's.
 * ref: the refresh the in-between frames are planned on (0: none seen yet). With a frame every second refresh no present waits, so ref would stay where it was, and the plan could stand on the refreshes between the
 * presenter's: follow keeps it on the presenter's own. */
void hfr_beat(double t1, int waited, double R, int follow, double *next, double *ref);

/* The in-between pictures' ring (the core's second pass): made for a rate of 60 and above, never at 30. */
int hfr_pass_ring(int rate);

/* The presenter's choice for a refresh (present.c). Of the N queued pictures (tau[i], used[i]), the one of greatest time not after limit_ns and
 * later than the picture shown (shown_tau; 0: none yet); -1: none, and the picture shown stays for this refresh. Every queued picture whose
 * time is not later than the shown one's, and every one older than the chosen one, is dropped: *drop gets their bits (bit i, N at most 32),
 * *older the count of those older than the shown one. So a picture is never shown after a later one: an in-between picture whose copy
 * finished after the next real picture was shown goes unseen. */
int hfr_pick(const uint64_t *tau, const int *used, int n, double limit_ns, uint64_t shown_tau, uint32_t *drop, int *older);

/* A finished picture of time TAU for the queue: 1 take it; 0 its time is the shown one's (nothing new); -1 it is older than the picture
 * shown and is dropped. */
int hfr_queue_take(uint64_t tau, uint64_t shown_tau);

/* The live alphas (the pass on): at each anchor the host predicts the next step's plan (b' = b + P on the same grid) and publishes it with the VBlank number the
 * step's VSync is expected to have; the core makes its moments at those alphas when it reads the plan in time (hfr_predict). At the next anchor each actual refresh takes the predicted
 * moment within a quarter of a refresh of its time, a refresh with none is B's, and when the real picture's time b has moved by more than a millisecond from the prediction the whole step is B's
 * (hfr_match). */
#define HFR_LIVE_STEP_NS 1e6      /* the most b may move from the prediction for the step to keep its moments */
typedef struct HfrPlan {
    double b;                     /* the real picture's time */
    int n;                        /* pictures between */
    uint16_t alpha[HFR_MAX];      /* in 1/256, rising */
    double tau[HFR_MAX];          /* their times */
} HfrPlan;

/* The plan predicted for the step after the one whose real picture is shown at b_ns: the plan of b_ns + P (hfr_plan; at 60, hfr_plan_half). Returns the count. */
int hfr_predict(double b_ns, double ref_ns, double refresh_ns, int divider, int half, HfrPlan *out);

typedef struct HfrMatch {
    int stale;                    /* b moved more than step_tol_ns from the prediction: the whole step is B's */
    int use[HFR_MAX];             /* the predicted moment each actual refresh takes, -1: B's picture */
    int matched, bs;              /* the counts of the two */
} HfrMatch;

/* Each actual refresh against the predicted plan. period_ns is the grid's step R (the refresh's times lie that far apart: a match is within R / 4); step_tol_ns is HFR_LIVE_STEP_NS
 * (a test's control passes a huge one). A moment is taken by one refresh only. */
void hfr_match(const HfrPlan *pred, const HfrPlan *act, double period_ns, double step_tol_ns, HfrMatch *m);

#endif
