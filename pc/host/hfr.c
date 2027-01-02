/* The timing of the frame rates above 60: see hfr.h. */
#include <math.h>

#include "hfr.h"

double hfr_clock_timeline(HfrClock *c, double arrival_ns, uint64_t vblank, unsigned state, int *reset)
{
    if (c->have && vblank > c->vblank && vblank - c->vblank <= 8 && state != 2) {
        double pred = c->est + (double)(vblank - c->vblank) * HFR_VBLANK_NS;
        double err = arrival_ns - pred;
        if (state == 1 || fabs(err) <= 8e6) {
            if (err > 8e6)   /* on the core's timeline a late step is not a jump (the game's frame takes what it takes): the estimate moves by at most what a jump of 8 ms would give it */
                err = 8e6;
            else if (err < -8e6)
                err = -8e6;
            c->est = pred + err / 8.0;
            c->vblank = vblank;
            c->steady++;
            if (reset)
                *reset = 0;
            return c->est;
        }
    }
    if (reset)
        *reset = 1;
    c->est = arrival_ns;
    c->vblank = vblank;
    c->steady = 0;
    c->have = 1;
    return c->est;
}

double hfr_clock(HfrClock *c, double arrival_ns, uint64_t vblank)
{
    return hfr_clock_timeline(c, arrival_ns, vblank, 0, 0);
}

int hfr_divider(double refresh_hz, int rate)
{
    if (refresh_hz <= 0 || rate <= 0)
        return 1;
    int d = (int)floor(refresh_hz / (double)rate + 0.5);
    return d < 1 ? 1 : d;
}

int hfr_plan(double b_ns, double ref_ns, double refresh_ns, int divider, uint16_t *alpha, double *tau, int max)
{
    const double R = refresh_ns * (divider < 1 ? 1 : divider);
    const double P = 2.0 * HFR_VBLANK_NS;
    if (R <= 0)
        return 0;
    int n = 0;
    double k = ceil((b_ns - R / 2.0 - ref_ns) / R);
    for (;; k += 1.0) {
        double t = ref_ns + k * R;
        if (t >= b_ns + P - R / 2.0 || n >= max)
            break;
        double a = (t - b_ns) / P;
        if (a < 1.0 / 32.0)
            continue;   /* the real picture */
        int q = (int)floor(a * 256.0 + 0.5);
        alpha[n] = (uint16_t)(q > 255 ? 255 : q < 1 ? 1 : q);
        tau[n] = t;
        n++;
    }
    return n;
}

int hfr_plan_half(double b_ns, uint16_t *alpha, double *tau)
{
    alpha[0] = 128;
    tau[0] = b_ns + HFR_VBLANK_NS;
    return 1;
}

int hfr_step_down(int rate, double refresh_hz)
{
#ifdef HFR_DOWN_OLD
    if (rate >= 144) {   /* (the unit test's control) the rule before: 144, 120, 60, 30 */
        if (hfr_divider(refresh_hz, 120) == hfr_divider(refresh_hz, 144))
            return 60;
        return 120;
    }
    return rate > 60 ? 60 : 30;
#else
    if (rate <= 60)
        return 30;
    if (refresh_hz > 0) {
        /* one picture every N refreshes, N the smallest that leaves HFR_DOWN_NUM / HFR_DOWN_DEN of the pictures at the most */
        const int d = hfr_divider(refresh_hz, rate);
        const int n = (HFR_DOWN_DEN * d + HFR_DOWN_NUM - 1) / HFR_DOWN_NUM;
        const int nr = (int)floor(refresh_hz / (double)n + 0.5);
        if (nr > 60 && nr < rate)
            return nr;
    }
    return 60;
#endif
}

int hfr_step_up(int rate, int asked, double refresh_hz)
{
#ifdef HFR_DOWN_OLD
    (void)rate;   /* (the unit test's control) the rule before: straight to the rate asked */
    (void)refresh_hz;
    return asked;
#else
    int r = asked;
    for (int i = 0; i < 16 && r > rate; i++) {
        const int nx = hfr_step_down(r, refresh_hz);
        if (nx <= rate)
            break;
        r = nx;
    }
    return r;
#endif
}

void hfr_back_down(HfrBack *b)
{
    int d = b->downs < HFR_UP_DOUBLINGS ? b->downs : HFR_UP_DOUBLINGS;
    b->downs++;
    b->clean = 0;
    b->need = (uint32_t)HFR_UP_WINDOWS << d;
}

int hfr_back_window(HfrBack *b, int rate, int asked, int nl)
{
#ifdef HFR_BACK_OLD
    (void)b;   /* the rule before: a step down is for the rest of the run */
    (void)rate;
    (void)asked;
    (void)nl;
    return 0;
#else
    if (!b->need || rate < 60 || rate >= asked)
        return 0;
    if (nl >= 4) {
        b->clean = 0;
        return 0;
    }
    if (++b->clean < b->need)
        return 0;
    b->clean = 0;
    return asked;
#endif
}

void hfr_back30_fall(HfrBack30 *b)
{
    int d = b->falls < HFR_UP_DOUBLINGS ? b->falls : HFR_UP_DOUBLINGS;
    b->falls++;
    b->records = 0;
    b->windows = 0;
    b->need = (uint32_t)HFR_UP_WINDOWS << d;
}

int hfr_back30_vsync(HfrBack30 *b, int asked)
{
#ifdef HFR_BACK30_OLD
    (void)b;   /* the rule before: a fall to 30 is for the rest of the run */
    (void)asked;
    return 0;
#else
    if (!b->need || asked < 60)
        return 0;
    if (++b->records < HFR_BACK30_RECORDS)
        return 0;
    b->records = 0;
    if (++b->windows < b->need)
        return 0;
    b->windows = 0;
    b->need = 0;   /* the next fall asks again */
    return 60;
#endif
}

int hfr_refresh_due(double now_ns, double t_check_ns, double refresh_ns, uint32_t disp, uint32_t disp_last)
{
    if (refresh_ns <= 0 || now_ns >= t_check_ns)
        return 1;
#ifdef HFR_REFRESH_OLD
    (void)disp;
    (void)disp_last;
    return 0;
#else
    return disp != disp_last;
#endif
}

int hfr_rate_rule(int fps, int cpus)
{
    if (fps < 60)
        return 30;
    return fps > 60 && cpus < HFR_MIN_CPUS ? 60 : fps;
}

int hfr_pass_ring(int rate)
{
    return rate >= 60;
}

int hfr_predict(double b_ns, double ref_ns, double refresh_ns, int divider, int half, HfrPlan *out)
{
    const double P = 2.0 * HFR_VBLANK_NS;
    out->b = b_ns + P;
    out->n = half ? hfr_plan_half(out->b, out->alpha, out->tau) : hfr_plan(out->b, ref_ns, refresh_ns, divider, out->alpha, out->tau, HFR_MAX);
    return out->n;
}

void hfr_match(const HfrPlan *pred, const HfrPlan *act, double period_ns, double step_tol_ns, HfrMatch *m)
{
    int taken[HFR_MAX] = {0};
    m->stale = fabs(act->b - pred->b) > step_tol_ns;
    m->matched = m->bs = 0;
    for (int i = 0; i < HFR_MAX; i++)
        m->use[i] = -1;
    for (int i = 0; i < act->n && i < HFR_MAX; i++) {
        int best = -1;
        double bd = period_ns / 4.0;
        if (!m->stale)
            for (int j = 0; j < pred->n && j < HFR_MAX; j++) {
                double d = fabs(pred->tau[j] - act->tau[i]);
                if (!taken[j] && d < bd) {
                    bd = d;
                    best = j;
                }
            }
        if (best >= 0) {
            taken[best] = 1;
            m->use[i] = best;
            m->matched++;
        } else
            m->bs++;
    }
}

#ifndef HFR_PICK_OLD
int hfr_pick(const uint64_t *tau, const int *used, int n, double limit_ns, uint64_t shown_tau, uint32_t *drop, int *older)
{
    int chosen = -1;
    *drop = 0;
    *older = 0;
    for (int i = 0; i < n && i < 32; i++)
        if (used[i] && tau[i] > shown_tau && (double)tau[i] <= limit_ns && (chosen < 0 || tau[i] > tau[chosen]))
            chosen = i;
    for (int i = 0; i < n && i < 32; i++) {
        if (!used[i] || i == chosen)
            continue;
        if (tau[i] <= shown_tau) {
            *drop |= 1u << i;
            *older += tau[i] < shown_tau;
        } else if (chosen >= 0 && tau[i] < tau[chosen])
            *drop |= 1u << i;
    }
    return chosen;
}

int hfr_queue_take(uint64_t tau, uint64_t shown_tau)
{
    return tau > shown_tau ? 1 : tau == shown_tau ? 0 : -1;
}
#else
/* (the unit test's control) the rule before: the latest picture not after the limit, whatever was shown */
int hfr_pick(const uint64_t *tau, const int *used, int n, double limit_ns, uint64_t shown_tau, uint32_t *drop, int *older)
{
    int chosen = -1;
    (void)shown_tau;
    *drop = 0;
    *older = 0;
    for (int i = 0; i < n && i < 32; i++)
        if (used[i] && (double)tau[i] <= limit_ns && (chosen < 0 || tau[i] > tau[chosen]))
            chosen = i;
    for (int i = 0; i < n && i < 32 && chosen >= 0; i++)
        if (used[i] && tau[i] < tau[chosen])
            *drop |= 1u << i;
    return chosen;
}

int hfr_queue_take(uint64_t tau, uint64_t shown_tau)
{
    (void)tau;
    (void)shown_tau;
    return 1;
}
#endif

int hfr_overdue_drop(double now_ns, double tau_ns, double newer_tau_ns)
{
#ifdef HFR_LATE_OLD
    (void)newer_tau_ns;
    return now_ns >= tau_ns + HFR_OVERDUE_NS;
#else
    return now_ns >= tau_ns + HFR_OVERDUE_NS && newer_tau_ns > tau_ns;
#endif
}

int hfr_wait_due(double now_ns, double begun_ns, int stuck)
{
#ifdef HFR_LATE_OLD
    (void)now_ns;
    (void)begun_ns;
    (void)stuck;
    return 0;
#else
#ifdef HFR_STUCK_OLD
    stuck = 0;   /* (the control: a dead card is waited for at every step) */
#endif
    return !stuck && now_ns - begun_ns >= HFR_WAIT_NS;
#endif
}

void hfr_slow_skip(HfrSlow *s)
{
    s->n = 0;
    s->slow = 0;
}

void hfr_slow_hold(HfrSlow *s)
{
    hfr_slow_skip(s);
    s->hold = HFR_SLOW_HOLD;
}

int hfr_behind(double lag_ns, double age_ns)
{
#ifdef HFR_BEHIND_OLD
    (void)lag_ns;   /* (the control: every step is drawn whole, whatever waits) */
    (void)age_ns;
    return 0;
#else
    return lag_ns >= HFR_BEHIND_LAG_NS || lag_ns + age_ns >= HFR_BEHIND_NS;
#endif
}

int hfr_look(double now_ns, double pick_ns, double last_ns)
{
    return pick_ns - now_ns < last_ns;
}

void hfr_behind_skip(HfrBehind *b)
{
    b->falls = 0;
    b->run = 0;
}

void hfr_behind_hold(HfrBehind *b)
{
    hfr_behind_skip(b);
    b->hold = HFR_BEHIND_HOLD;
}

int hfr_behind_step(HfrBehind *b, int left)
{
    b->run = left ? b->run + 1 : 0;
    b->falls = (b->falls << 1 | (b->run == 1 ? 1u : 0u)) & ((1ull << HFR_BEHIND_STEPS) - 1);
    if (b->hold) {
        b->falls = 0;
        b->hold--;
        return 0;
    }
    const int down = b->run >= HFR_BEHIND_RUN ? 2 : __builtin_popcountll(b->falls) >= HFR_BEHIND_FALLS;
    if (down)
        hfr_behind_skip(b);
    return down;
}

int hfr_due_take(HfrDue *d)
{
    const int what = d->slow ? HFR_DUE_SLOW : d->behind == 2 ? HFR_DUE_TO30 : d->behind ? HFR_DUE_BEHIND : 0;
#ifdef HFR_DUE_OLD
    if (d->slow)   /* (the control: the other one is done at the next look, one cause as two steps down) */
        d->slow = 0;
    else
        d->behind = 0;
#else
    d->slow = 0;
    d->behind = 0;
#endif
    return what;
}

void hfr_due_clear(HfrDue *d)
{
#ifdef HFR_DUE_OLD
    (void)d;
#else
    d->slow = 0;
    d->behind = 0;
#endif
}

int hfr_slow_pic(HfrSlow *s, int slow, int rate)
{
#ifdef HFR_SLOW_OLD
    (void)s;
    (void)slow;
    (void)rate;
    return 0;
#else
    if (s->hold) {
        s->hold--;
        return 0;
    }
    s->n++;
    s->slow += slow != 0;
    if (s->n < (uint32_t)rate)
        return 0;
    const int down = s->slow * 4 >= s->n * 3;
    hfr_slow_skip(s);
    return down;
#endif
}

void hfr_beat(double t1, int waited, double R, int follow, double *next, double *ref)
{
    if (waited)
        *ref = t1;
    *next = (waited ? t1 : *next) + R;
    if (*next + R / 2.0 < t1)
        *next = t1 + R;
    if (follow && *ref > 0)
        *ref = *next;
}
