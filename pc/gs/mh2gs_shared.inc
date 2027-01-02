/* What this renderer (mh2gs.cpp) and a development build's second one both do for the in-between pictures, once. Part of the port (CC0 1.0).
 *
 * Text, not a header: each part is taken in where it stood in mh2gs.cpp, named by a macro, so that the released library is byte for byte what it was. The names it uses are the
 * taker's:
 *   WORKER     s_look_ms (while the caller waits, the host is asked to look at finished copies this often, in ms; 0: not) and look_if_due() (asks it when it is time)
 *   REMEMBER   a struct Mid with prev, prev_idx and have_prev
 * The core's second pass:
 *   PASS_MEMBERS   inside struct Mid; mh2gs_pool.hpp and mh2gs_warm.hpp
 *   PASS_SETUP     m (a pointer to a new Mid), cfg, DEV_ENV
 *   PASS_STEP, PASS_FINISH   a struct Mid with alphas, th_assemble declared before with count = true, DEV_ENV
 *   PASS_PICTURE   inside the loop over the pictures k of a step: m, pw, pwstep, pwC, skipk, pw_st, pw_bok, pw_bok_known, pw_late_after_first, notify, PT; MH2GS_NO_SRCREC: without the
 *                  development build's recorded sources; MH2GS_PASS_ASK(): done before the plan is asked for
 *   PASS_COUNT     after that loop: m, n, pw, pwb, pw_st, pw_late_after_first, mid_log, PT; MH2GS_PASS_BUSY: is the worker at work on this step (it can rest: every, Mid::pw_calm, pw_rested)
 *   PASS_ADD, PASS_GIF, PASS_PRIV, PASS_ENTRIES, PASS_FORGET, PASS_SOURCES, PASS_WAITS   g with a mid; Mid::active */

#ifdef MH2GS_TAKE_WORKER
#undef MH2GS_TAKE_WORKER
/* The vertices of the in-between pictures of a step (design B, vsync_single). One persistent thread makes the plan of the
 * step (Mh2Interp::plan_interp) when asked to, then copies the step's data and writes the vertices at each picture's
 * alpha (Mh2Interp::apply_interp, which only reads the plan and the steps), one picture after the other, while the GS
 * thread feeds and scans the earlier ones. It touches no library object and no game memory: the buffers it writes are
 * the Mid's own, the GS thread takes a picture's buffer after wait(k) returned, and the result does not depend on
 * timing (one thread, a fixed order). */
struct VertexWorker
{
    struct Batch
    {
        const Mh2Interp::Step *base = nullptr;   /* the step being drawn (kicks and vertices) */
        const Mh2Interp::Step *prev = nullptr;   /* the step before */
        const Mh2Interp::Index *prev_idx = nullptr;
        Mh2Interp::Plan *plan = nullptr;
        const std::vector<uint8_t> *src = nullptr;   /* the step's data as the game wrote it */
        std::vector<std::vector<uint8_t>> *out = nullptr;
        Mh2Interp::Params params;
        std::vector<uint32_t> alphas;   /* in 1/256, one for each picture */
        size_t first = 0;               /* the first picture the worker makes (the GS thread made the plan and the pictures before) */
        bool make_plan = false;         /* the worker makes the plan too (and makes no picture when it is a cut) */
        uint64_t step = 0;              /* the step (Mid::nvs) the batch is for: the buffers are read for that step only (mh2gs_pic.hpp) */
    };

    ~VertexWorker()
    {
        if (th.joinable())
        {
            {
                std::lock_guard<std::mutex> lk(mu);
                quit = true;
            }
            cv.notify_all();
            th.join();
        }
    }

    void start(const Batch &b)
    {
        if (!th.joinable())
            th = std::thread([this] { run(); });
        {
            std::lock_guard<std::mutex> lk(mu);
            batch = b;
            done = b.first;
            plan_ready = !b.make_plan;
            plan_ok = !b.make_plan;
            pending = true;
        }
        cv.notify_all();
    }

    /* Waits for the plan; false: a cut (no pictures will be made). */
    bool wait_plan()
    {
        std::unique_lock<std::mutex> lk(mu);
        wait_looking(lk, [&] { return plan_ready; });
        return plan_ok;
    }

    /* Waits until picture k is made. */
    void wait(size_t k)
    {
        std::unique_lock<std::mutex> lk(mu);
        wait_looking(lk, [&] { return done > k; });
    }

    /* Is the batch the one started for STEP (mh2gs_pic.hpp)? */
    bool made_for(uint64_t step)
    {
        std::lock_guard<std::mutex> lk(mu);
        return batch.step == step;
    }

private:
    template <class P> void wait_looking(std::unique_lock<std::mutex> &lk, P pred)
    {
        if (s_look_ms <= 0)
        {
            cv.wait(lk, pred);
            return;
        }
        while (!cv.wait_for(lk, std::chrono::duration<double, std::milli>(s_look_ms), pred))
        {
            lk.unlock();
            look_if_due();
            lk.lock();
        }
    }

    void run()
    {
        std::unique_lock<std::mutex> lk(mu);
        for (;;)
        {
            cv.wait(lk, [&] { return quit || pending; });
            if (quit)
                return;
            pending = false;
            const Batch b = batch;
            lk.unlock();
            bool ok = true;
            if (b.make_plan)
            {
                ok = Mh2Interp::plan_interp(*b.base, *b.prev, *b.prev_idx, *b.base, *b.prev_idx, b.params, *b.plan);
                lk.lock();
                plan_ok = ok;
                plan_ready = true;
                lk.unlock();
                cv.notify_all();
            }
            for (size_t k = b.first; ok && k < b.alphas.size(); k++)
            {
                std::vector<uint8_t> &d = (*b.out)[k];
                d = *b.src;
                Mh2Interp::apply_interp(*b.base, d.data(), *b.prev, *b.base, *b.plan, b.params, b.alphas[k], &scratch);
                lk.lock();
                done = k + 1;
                lk.unlock();
                cv.notify_all();
            }
            lk.lock();
        }
    }

    std::thread th;
    std::mutex mu;
    std::condition_variable cv;
    Batch batch;
    bool pending = false, quit = false, plan_ready = true, plan_ok = true;
    size_t done = 0;
    Mh2Interp::Scratch scratch;
};
#endif

#ifdef MH2GS_TAKE_LAST_CTX
#undef MH2GS_TAKE_LAST_CTX
/* The context the step drew with last. */
uint32_t last_ctx(const Mh2Interp::Step &s)
{
    for (size_t i = s.kicks.size(); i-- > 0;)
        if (s.kicks[i].count)
            return (s.kicks[i].prim >> 9) & 1;
    return 0;
}
#endif

#ifdef MH2GS_TAKE_ALPHA_256
#undef MH2GS_TAKE_ALPHA_256
uint32_t alpha_256(double a)   /* where an in-between picture lies, in 1/256 (as interpolate() takes it) */
{
    a = a < 0 ? 0 : a > 1 ? 1 : a;
    return uint32_t(a * 256.0 + 0.5);
}
#endif

#ifdef MH2GS_TAKE_REMEMBER
#undef MH2GS_TAKE_REMEMBER
/* c's kicks and vertices become the earlier step of the next match. */
void mid_remember(Mid &m, Mh2Interp::Step &c)
{
    std::swap(m.prev.kicks, c.kicks);
    std::swap(m.prev.verts, c.verts);
    std::swap(m.prev.models, c.models);
    std::swap(m.prev.anchors, c.anchors);
    std::swap(m.prev.cams, c.cams);
    memcpy(m.prev.cam, c.cam, sizeof(m.prev.cam));
    memcpy(m.prev.cam_last, c.cam_last, sizeof(m.prev.cam_last));
    m.prev.ncam = c.ncam;
    m.prev_idx.build(m.prev);
    m.have_prev = true;
}
#endif

#ifdef MH2GS_TAKE_PASS_MEMBERS
#undef MH2GS_TAKE_PASS_MEMBERS
    /* the anchors of the step in hand (th_anchors), planned once for all its moments */
    std::vector<Mh2Interp::Plan::AnchorPlan> anc;
    uint64_t anc_step = 0, anc_moved = 0, anc_lost = 0;     /* the step they are of; their kicks moved in moments, and those that were not found there */
    std::vector<std::pair<uint32_t, uint32_t>> th_spans;    /* for each window of th_serials: where it begins and ends in the step's own stream */
    /* design C (13.11): the second pass's stream (MH2_PASS 2 or 3 in the environment of the core and the host). alt collects, for the step in progress, what came outside
     * the DMA windows and the pass's data in the windows' places; at the VSync it becomes alt_done, and alt_use says that the step's in-between picture is made from it. */
    bool alt_on = false, alt_real = false, alt_in = false, alt_bad = false, alt_use = false;
    uint32_t alt_guard = 0;   /* moments refused for want of a moment 0 before them (moment_ok) */
    uint32_t alt_windows = 0, alt_ok_windows = 0;
    Mh2Interp::Step alt, alt_done;
    /* several moments a step (the proof vehicle of plan 2's step 1: the core runs each window's pass once for each alpha of MH2_PASS_ALPHAS, a record begins each with its alpha, its number and their count):
     * alt is the stream of moment 0 and alt_x the streams of moments 1 on; what came outside the windows goes to all of them, a moment's own data to its stream alone. A picture is made from the moment
     * whose alpha is its own (alt_al, in 1/256); with one moment and one picture the moment is used whatever the alphas. */
    std::vector<Mh2Interp::Step> alt_x, alt_done_x;
    uint32_t alt_nm = 1, alt_mo = 0, alt_nm_done = 1;
    uint32_t alt_al[8] = {}, alt_al_done[8] = {};
    bool alt_skip[8] = {}, alt_skip_done[8] = {};   /* a moment the pass says is not to be shown from the pass (below one half at a camera cut): no picture is made for its alpha */
    /* the pass on a thread of its own (MH2_PASS_THREAD=1 in the core's environment and the host's): the pass's records arrive on a second ring, after the VSync of their step is
     * on the first. The windows of a step are told by the first ring's brackets (a serial number each); the pass's data of a window is kept by that number (pwin) and is put
     * into the step's stream at the VSync, in the window's place: th_marks[i] is the number of events of alt that came before window i. */
    struct PMom
    {
        uint32_t al = 0;                                   /* the alpha in 1/256 */
        bool skip = false;                                 /* the pass says: no picture for this alpha */
        std::vector<uint8_t> data;
        std::vector<std::pair<uint32_t, uint32_t>> chunks; /* path, bytes */
    };
    struct PWin
    {
        bool done = false, bad = false, in = false;
        uint32_t nm = 0;
        std::vector<PMom> mom;   /* by moment number: with helpers the moments of a window come in any order (a record is whole: its pieces are consecutive on the ring) */
        std::vector<char> got;   /* a record of the moment has begun */
        std::vector<char> whole; /* the moment's record is whole (development: the wait by picture, MH2_PASS_PICWAIT) */
        uint32_t have = 0;       /* the moments whose records are whole */
        uint32_t cur = 0;        /* the moment the record in progress is of */
        uint64_t rx_left = 0;   /* kinds 7 and 8: the qwords of the moment's record still to come, */
        uint32_t rx_cleft = 0;  /* and of the piece (kind 3's) being taken: 0 means the next qword is a header */
    };
    bool th_on = false;
    uint32_t th_wait_ms = 12;   /* how long the VSync waits for the pass's data of its step (MH2_PASS_WAITMS; MH2_PASS_SYNC=1: no limit, tests) */
    bool th_sync = false;
    std::mutex th_mx;
    std::condition_variable th_cv;
    bool th_pending = false;   /* the pass thread's step is not made yet: vsync_rf makes it after the real picture is started (vsync_single does where there is no vsync_rf) */
    std::map<uint32_t, PWin> pwin;
    Mh2PassPool rx_pool;        /* (development) MH2_PASS_RXPOOL=1: a moment's vector gets its room at once and the room of the moments that are over is kept (mh2gs_pool.hpp); with th_mx held */
    uint32_t pfloor = 0;                                   /* serials up to this are over: a late record of one is dropped */
    std::vector<uint32_t> th_serials, th_marks;
    uint64_t th_steps = 0, th_used = 0, th_late = 0, th_bad_steps = 0, th_guard = 0, th_waited = 0, th_dropped = 0;
    double th_wait_sum = 0, th_wait_max = 0;
    /* (development) the in-between pictures by source, for each picture number 1 to 6 (later ones in 6): C, B for a late moment, B for no moment (a stale plan: the alpha has none), not made, B by choice (the pass is off, or MH2_PASS_FIRSTB) */
    uint64_t src_n[6][5] = {};
    bool th_late_now = false;   /* the step being made had a window the pass thread had not finished (th_assemble) */
    /* (development) MH2_PASS_PICWAIT=1: the source by picture and the wait by picture (plan 11's step 5a). The B worker is started for every step, the VSync does not wait for the whole step's
     * windows, and picture k waits for its moment (the host's deadline, notify index -16 - k) and is B's picture when the moment is not there in time. */
    bool picwait = false, pw_b_only = false, pw_steady = true;
    uint32_t pw_hist = 0, pw_n = 0;   /* the last steps with a late moment after the first (1 = late), counted 32 at a time while the clock is steady */
    uint64_t pw_vs[32] = {};          /* the VSync each of those steps ended at (a development line names the late steps' VSyncs) */
    uint64_t pw_db[32] = {}, pw_ev[32] = {};   /* and the bytes and the events of the step's own chain (what the step drew) */
    uint64_t pw_steps = 0, pw_late_steps = 0, pw_waited = 0;
    /* the give-up lets go (plan 11's step 5c, iv-a): after pw_letgo chain steps in B's phase (MH2_PASS_LETGO, default 64; 0: never, the latch as it was), doubled at each give-up after the first */
    uint32_t pw_letgo = 64, pw_b_steps = 0, pw_giveups = 0, pw_b_len = 0;
    uint64_t pw_b_total = 0;
    /* (iv-b, a measurement) the waits in a phase: the C phase's waits for a moment (pw_waited and its sum, max) and the B phase's waits for the step's windows (mh2gs_pass_wait), each from the phase's start */
    uint64_t pwb_waited = 0, pwb_late = 0, ph_steps = 0, ph_waited0 = 0, ph_late0 = 0;
    /* (iv-b) no wait in B's phase, the default with the wait by picture (MH2_PASS_BNOWAIT=0 waits): in B's phase the step does not wait for the pass thread's windows; they are looked at as they stand (th_assemble), not used, and what the thread
     * delivers after is dropped (pfloor). pwb_late then counts the steps whose windows were not whole when the step drew; pwb_nw_total and pwb_nw_late_total the same from the session's start. */
    bool pwb_nowait = false;
    bool pwb_late_step = false;   /* th_assemble's answer for the step in B's phase, kept before the step's pictures reset th_late_now */
    uint64_t pwb_nw_total = 0, pwb_nw_late_total = 0;
    /* (development) MH2_PASS_WARMUP=N (1 to 32; 0, the default: off), the warm-up exemption (mh2gs_warm.hpp): a scene's start is the step whose own chain is at least twice the chain of the step before it
     * and at least 256 KB more (the first drawn step after a loading screen: every draw is new, and the data is several times the steps' before). That step and the N - 1 after it are not entered in the
     * history of the rule of 4 late steps in 32; their pictures are made as any step's (C's when the moment is in time, else B's). */
    Mh2PassWarm pw_warm;
    double pwb_wait_sum = 0, pwb_wait_max = 0, ph_sum0 = 0, ph_max = 0;
    double pw_wait_sum = 0, pw_wait_max = 0;
#endif

#ifdef MH2GS_TAKE_PASS_SETUP
#undef MH2GS_TAKE_PASS_SETUP
                if (cfg->pass == MH2GS_PASS_ON)
                {
                    m->alt_on = true;
                    m->th_on = true;
                    m->picwait = true;
                    m->pwb_nowait = true;
                }
                if (const char *e = DEV_ENV("MH2_PASS"))   /* design C (13.11): the core's second pass feeds the in-between pictures */
                    m->alt_on = e[0] >= '2' && e[0] <= '4';
                if (const char *e = DEV_ENV("MH2_PASS_THREAD"))
                    m->th_on = m->alt_on && e[0] == '1';
                if (const char *e = DEV_ENV("MH2_PASS_WAITMS"))
                    m->th_wait_ms = uint32_t(atoi(e));
                if (const char *e = DEV_ENV("MH2_PASS_SYNC"))
                    m->th_sync = e[0] == '1';
#endif

#ifdef MH2GS_TAKE_PASS_PICTURE
#undef MH2GS_TAKE_PASS_PICTURE
            if (pw)
            {
                /* the wait by picture: the host waits for this picture's moment until its deadline (notify index -16 - k), then the moment is taken if it is there; a late moment or none is B's picture */
                const size_t sk = k < 6 ? k : 5;
                    notify(0, -16 - int(k));
                bool sks = false;
                PT(WAIT, k);   /* the host's wait for the moment; the moment's take (th_moment_try: the step's skeleton copied and the window's chunks added) is the kind TAKE */
                const int st = th_moment_try(m, alpha_256(m.alphas[k]), pwstep, sks);
                pw_st[k < 16 ? k : 15] = st;
                if (st == 1)
                {
                    pwC = true;
                    skipk[k] = sks;
                    m.src_n[sk][sks ? 3 : 0]++;
                }
                else
                {
                    if (st == 0 && k > 0)
                        pw_late_after_first = true;
                    if (!pw_bok_known)
                    {
#ifdef MH2GS_PASS_ASK
                        MH2GS_PASS_ASK();
#endif
                        pw_bok = m.vw->wait_plan();
                        pw_bok_known = true;
                    }
                    if (!pw_bok)   /* a cut: B makes no picture */
                    {
                        skipk[k] = 1;
                        m.src_n[sk][3]++;
                    }
                    else
                        m.src_n[sk][st == 0 ? 1 : 2]++;
                }
            }
#endif

#ifdef MH2GS_TAKE_PASS_COUNT
#undef MH2GS_TAKE_PASS_COUNT
    if (pw)
    {
        /* the wait by picture: the worker was started for every picture; it is waited for before the step is remembered, and the step's pass data is done with */
#ifdef MH2GS_PASS_BUSY
        if (MH2GS_PASS_BUSY && m.vw->wait_plan())
            m.vw->wait(n - 1);
        m.pw_calm = every ? m.pw_calm + 1 : 0;
        m.pw_rested += !MH2GS_PASS_BUSY;
#else
        if (m.vw->wait_plan())
            m.vw->wait(n - 1);
#endif
        PT(WORKER, Mh2PTime::NONE);
        piclog(m, n, pw_st);
        th_finish(m);
        m.pw_steps++;
        m.pw_late_steps += pw_late_after_first;
        m.ph_steps++;
        bool pw_warm_now = false;   /* (MH2_PASS_WARMUP) this step is one of a scene's first: not counted */
        if (m.pw_warm.n)
        {
            const uint64_t db0 = m.pw_warm.db, vs0 = m.pw_warm.vs;
            const int w = m.pw_warm.step(m.seg.data.size(), m.nvs, pw_late_after_first);
            pw_warm_now = w != 0;
            if (w == 2)
                mid_log("pass warm-up: a scene's start at VSync %llu (the step's own chain %llu bytes, %llu in the step before, which ended at VSync %llu): %u steps not counted from here (the pass's step %llu)",
                        (unsigned long long)m.nvs, (unsigned long long)m.seg.data.size(), (unsigned long long)db0, (unsigned long long)vs0, m.pw_warm.n, (unsigned long long)(m.pw_steps + m.pw_b_total));
            if (w && !m.pw_warm.left)
                mid_log("pass warm-up: %u steps from VSync %llu to %llu not counted, %d of them late after the first (mask 0x%08x, bit 0 the newest)", m.pw_warm.n, (unsigned long long)m.pw_warm.vs0,
                        (unsigned long long)m.nvs, __builtin_popcount(m.pw_warm.mask), m.pw_warm.mask);
        }
        if (!pw_warm_now && m.pw_steady)
        {
            m.pw_hist = (m.pw_hist << 1) | (pw_late_after_first ? 1u : 0u);
            m.pw_vs[m.pw_n < 32 ? m.pw_n : 31] = m.nvs;
            m.pw_db[m.pw_n < 32 ? m.pw_n : 31] = m.seg.data.size();
            m.pw_ev[m.pw_n < 32 ? m.pw_n : 31] = m.seg.events.size();
            if (++m.pw_n >= 32)
            {
                const int nl = __builtin_popcount(m.pw_hist);
                m.pw_n = 0;
                if (nl > 0)   /* (development) where the late steps of these 32 fall: their VSyncs (the first late moment's step is the one whose later pictures were B's) */
                {
                    char lv[480];
                    size_t lp = 0;
                    for (int i = 0; i < 32 && lp + 12 < sizeof(lv); i++)
                        if ((m.pw_hist >> (31 - i)) & 1u)
                            lp += size_t(snprintf(lv + lp, sizeof(lv) - lp, " %llu", (unsigned long long)m.pw_vs[i]));
                    lv[lp] = 0;
                    double ld = 0, le = 0, od = 0, oe = 0;
                    for (int i = 0; i < 32; i++)
                        if ((m.pw_hist >> (31 - i)) & 1u)
                            ld += double(m.pw_db[i]), le += double(m.pw_ev[i]);
                        else
                            od += double(m.pw_db[i]), oe += double(m.pw_ev[i]);
                    const int no = 32 - nl;
                    snprintf(lv + lp, sizeof(lv) - lp, "; the step's own chain, mean bytes and events: late %.0f and %.1f, the others %.0f and %.1f", ld / nl, le / nl, no ? od / no : 0.0, no ? oe / no : 0.0);
                    mid_log("pass chunk: 32 steps from VSync %llu to %llu, %d late after the first, at VSync:%s (the pass's step %llu)", (unsigned long long)m.pw_vs[0], (unsigned long long)m.pw_vs[31], nl, lv,
                            (unsigned long long)(m.pw_steps + m.pw_b_total));
                }
                if (nl >= 4)
                {
                    m.pw_b_only = true;
                    mid_log("pass phase %u: %llu steps, waits for a moment %llu (%.2f ms on average, %.1f at worst), steps with a late moment after the first %llu; at the pass's step %llu (C and B steps so far), the last 32 steps' late mask 0x%08x (bit 0 the newest)", m.pw_giveups, (unsigned long long)m.ph_steps,
                            (unsigned long long)(m.pw_waited - m.ph_waited0), m.pw_waited > m.ph_waited0 ? (m.pw_wait_sum - m.ph_sum0) / double(m.pw_waited - m.ph_waited0) : 0.0, m.ph_max,
                            (unsigned long long)(m.pw_late_steps - m.ph_late0), (unsigned long long)(m.pw_steps + m.pw_b_total), m.pw_hist);
                    m.pw_giveups++;
                    m.pwb_waited = m.pwb_late = 0;
                    m.pwb_wait_sum = m.pwb_wait_max = 0;
                    m.pw_b_steps = 0;
                    m.pw_b_len = m.pw_letgo ? m.pw_letgo << std::min<uint32_t>(m.pw_giveups - 1, 10) : 0;
                    if (m.pw_b_len)
                        mid_log("the pass's moments were late after the first in %d of 32 steps: in-between frames from B for %u steps (give-up %u)", nl, m.pw_b_len, m.pw_giveups);
                    else
                        mid_log("the pass's moments were late after the first in %d of 32 steps: in-between frames from B at this rate from here", nl);
                }
            }
        }
        else if (!pw_warm_now)
            m.pw_n = 0;
    }
    else if (pwb)
    {
        m.pw_b_total++;
        m.pwb_late += m.pwb_late_step ? 1 : 0;
        if (m.pw_warm.n)   /* (MH2_PASS_WARMUP) the step before, for a scene's start: a scene that starts in B's phase is not a start at the return */
            m.pw_warm.seen_step(m.seg.data.size(), m.nvs);
        if (m.pwb_nowait)
        {
            m.pwb_nw_total++;
            m.pwb_nw_late_total += m.pwb_late_step ? 1 : 0;
        }
        if (m.pw_b_len && ++m.pw_b_steps >= m.pw_b_len)
        {
            mid_log("B phase %u: %u steps, waits for the step's windows %llu (%.2f ms on average, %.1f at worst), steps whose windows were not whole after the wait %llu", m.pw_giveups, m.pw_b_steps,
                    (unsigned long long)m.pwb_waited, m.pwb_waited ? m.pwb_wait_sum / double(m.pwb_waited) : 0.0, m.pwb_wait_max, (unsigned long long)m.pwb_late);
            if (m.pwb_nowait)
                mid_log("B phase %u without the wait: %u steps, windows not whole when the step drew %llu; at the pass's step %llu (C and B steps so far)", m.pw_giveups, m.pw_b_steps, (unsigned long long)m.pwb_late,
                        (unsigned long long)(m.pw_steps + m.pw_b_total));
            m.pw_b_only = false;
            m.ph_steps = 0;
            m.ph_waited0 = m.pw_waited;
            m.ph_sum0 = m.pw_wait_sum;
            m.ph_late0 = m.pw_late_steps;
            m.ph_max = 0;
            m.pw_hist = 0;
            m.pw_n = 0;
            mid_log("in-between frames from the pass again after %u steps from B (give-up %u): the next give-up waits %u", m.pw_b_steps, m.pw_giveups, m.pw_letgo << std::min<uint32_t>(m.pw_giveups, 10));
            m.pw_b_steps = 0;
        }
    }
#endif

#ifdef MH2GS_TAKE_PASS_STEP
#undef MH2GS_TAKE_PASS_STEP
/* The pass on a thread of its own: the stream of the step that ends, from what came outside the windows (alt, with th_marks) and the pass's data of each window (pwin), moment by
 * moment. A window whose data is not all there (the pass thread was late) or is not whole makes the step B's, and is counted. */
/* The windows from a up to b are over (th_mx held): with MH2_PASS_RXPOOL the room of their moments' vectors is kept for the records to come. */
static void pass2_erase(Mid &m, std::map<uint32_t, Mid::PWin>::iterator a, std::map<uint32_t, Mid::PWin>::iterator b)
{
    if (m.rx_pool.on)
        for (auto it = a; it != b; ++it)
            for (Mid::PMom &pm : it->second.mom)
                m.rx_pool.give(pm.data);
    m.pwin.erase(a, b);
}

static void th_assemble(Mid &m, bool count)
{
    std::unique_lock<std::mutex> lk(m.th_mx);
    const size_t nw = m.th_serials.size();
    bool ok = nw > 0 && !m.alt_bad && !m.alt_real;
    bool late = false;
    uint32_t nm = 0, maxs = m.pfloor;
    std::vector<const Mid::PWin *> ws(nw, nullptr);
    for (size_t i = 0; i < nw; i++)
    {
        maxs = std::max(maxs, m.th_serials[i]);
        auto it = m.pwin.find(m.th_serials[i]);
        if (it == m.pwin.end() || !it->second.done)
        {
            late = true;
            ok = false;
            continue;
        }
        const Mid::PWin &w = it->second;
        if (w.bad || w.in || w.nm == 0 || w.have != w.nm || (nm && nm != w.nm))
        {
            ok = false;
            continue;
        }
        if (!nm)
            nm = w.nm;
        ws[i] = &w;
    }
    for (size_t i = 1; ok && i < nw; i++)
        for (uint32_t mo = 0; mo < nm; mo++)
            if (ws[i]->mom[mo].al != ws[0]->mom[mo].al)
                ok = false;
    m.th_late_now = late;
    if (nw && count)   /* (a step with no in-between picture to make from the pass is not counted: nobody waited for its windows) */
    {
        m.th_steps++;
        if (ok)
            m.th_used++;
        else if (late)
            m.th_late++;
        else
            m.th_bad_steps++;
    }
    if (ok)
    {
        m.alt_done_x.clear();
        for (uint32_t mo = 0; mo < nm; mo++)
        {
            Mh2Interp::Step out = m.alt;
            out.events.clear();
            auto add_window = [&](size_t wi) {
                const Mid::PMom &pm = ws[wi]->mom[mo];
                size_t off = 0;
                for (const auto &c : pm.chunks)
                {
                    Mh2Interp::Event e;
                    memset(&e, 0, sizeof(e));
                    e.type = Mh2Interp::EV_GIF;
                    e.path = uint8_t(c.first);
                    e.off = uint32_t(out.data.size());
                    e.len = c.second;
                    out.data.insert(out.data.end(), pm.data.begin() + off, pm.data.begin() + off + c.second);
                    out.events.push_back(e);
                    off += c.second;
                }
            };
            size_t wi = 0;
            for (size_t e = 0; e <= m.alt.events.size(); e++)
            {
                while (wi < nw && m.th_marks[wi] == e)
                    add_window(wi++);
                if (e < m.alt.events.size())
                    out.events.push_back(m.alt.events[e]);
            }
            for (; wi < nw; wi++)
                add_window(wi);
            if (mo == 0)
                m.alt_done = std::move(out);
            else
                m.alt_done_x.push_back(std::move(out));
            m.alt_al_done[mo < 8 ? mo : 7] = ws[0]->mom[mo].al;
            m.alt_skip_done[mo < 8 ? mo : 7] = false;
            for (size_t wi2 = 0; wi2 < nw; wi2++)
                m.alt_skip_done[mo < 8 ? mo : 7] |= ws[wi2]->mom[mo].skip;
        }
        m.alt_nm_done = nm;
    }
    m.alt_use = ok;
    m.alt.clear();
    m.alt_x.clear();
    pass2_erase(m, m.pwin.begin(), m.pwin.upper_bound(maxs));
    m.pfloor = maxs;
    m.th_serials.clear();
    m.th_marks.clear();
    m.th_spans.clear();
    m.alt_nm = 1;
    m.alt_mo = 0;
    m.alt_windows = m.alt_ok_windows = 0;
    m.alt_bad = m.alt_real = m.alt_in = false;
}

/* The wait by picture (MH2_PASS_PICWAIT), the step's windows as th_assemble reads them, with m.th_mx held. The moment whose alpha is al (1/256): 1: it is whole in every window of the step (j is its
 * number); 0: not yet; -1: it will not come (a window is bad or done without it, the windows disagree, or no moment of the step has this alpha: a picture of a refresh the host's plan had no moment for). */
static int th_moment_find(Mid &m, uint32_t al, int &j)
{
    const size_t nw = m.th_serials.size();
    j = -1;
    if (!nw || m.alt_bad || m.alt_real)
        return -1;
    uint32_t nm = 0;
    bool any_done = false;
    for (size_t i = 0; i < nw; i++)
    {
        auto it = m.pwin.find(m.th_serials[i]);
        if (it == m.pwin.end())
            continue;
        const Mid::PWin &w = it->second;
        if (w.bad)
            return -1;
        if (w.nm)
        {
            if (nm && nm != w.nm)
                return -1;
            nm = w.nm;
        }
        if (w.done)
        {
            if (w.in || !w.nm || w.have != w.nm)
                return -1;
            any_done = true;
        }
        for (uint32_t jj = 0; jj < w.nm && jj < w.got.size(); jj++)
            if (w.got[jj] && w.mom[jj].al == al)
            {
                if (j >= 0 && j != int(jj))
                    return -1;
                j = int(jj);
            }
    }
    if (j < 0)
        return any_done ? -1 : 0;
    for (size_t i = 0; i < nw; i++)
    {
        auto it = m.pwin.find(m.th_serials[i]);
        if (it == m.pwin.end())
            return 0;
        const Mid::PWin &w = it->second;
        if (uint32_t(j) >= w.nm || !w.got[size_t(j)])
            return w.done ? -1 : 0;
        if (w.mom[size_t(j)].al != al)
            return -1;
        if (!w.whole[size_t(j)])
            return w.done ? -1 : 0;
    }
    return 1;
}

/* (MH2GS_PICLOG=FILE) a line for each chain step of the wait by picture: the pictures' alphas (1/256) with each one's answer (m a moment, l late, n none), and for each window of the step its flags and moments
 * (alpha, a record begun, the record whole). Read where a step has no moment for any of its pictures. */
static void piclog(Mid &m, size_t n, const int *st)
{
    static FILE *pf = DEV_ENV("MH2GS_PICLOG") ? fopen(DEV_ENV("MH2GS_PICLOG"), "w") : nullptr;
    static unsigned long long no = 0;
    if (!pf)
        return;
    std::lock_guard<std::mutex> lk(m.th_mx);
    fprintf(pf, "chain %llu: n %zu pictures", ++no, n);
    for (size_t k = 0; k < n; k++)
        fprintf(pf, " %u%c", (unsigned)alpha_256(m.alphas[k]), st[k < 16 ? k : 15] == 1 ? 'm' : st[k < 16 ? k : 15] == 0 ? 'l' : 'n');
    fprintf(pf, "; flags bad %d real %d; windows %zu:", (int)m.alt_bad, (int)m.alt_real, m.th_serials.size());
    for (size_t i = 0; i < m.th_serials.size(); i++)
    {
        auto it = m.pwin.find(m.th_serials[i]);
        if (it == m.pwin.end())
        {
            fprintf(pf, " [none]");
            continue;
        }
        const Mid::PWin &w = it->second;
        fprintf(pf, " [%s%s%s nm %u:", w.done ? "d" : "", w.bad ? "B" : "", w.in ? "I" : "", (unsigned)w.nm);
        for (uint32_t jj = 0; jj < w.nm && jj < w.got.size(); jj++)
            fprintf(pf, " %u%s%s", (unsigned)w.mom[jj].al, w.got[jj] ? "g" : "", w.whole[jj] ? "w" : "");
        fprintf(pf, "]");
    }
    fprintf(pf, "\n");
    fflush(pf);
}

/* What hangs on a point in the world (a name, the mark over a head, the marker of a target) goes with that point in a moment too, as the matcher does it. The core's pass sends the 2D as the step
 * has it: each vertex of such a thing is found again in the moment's stream, outside the windows by where it came from (Step::from), in a window as the n-th byte of its path there. OUT is what to
 * write: a vertex's x and y (1/16 px) at OFF, and Y_AT bytes on, of the skeleton (Mid::alt; WIN -1) or of the pass's data of window WIN. */
struct Moved
{
    int32_t win;
    uint32_t off, y_at;
    uint16_t x, y;
    void put(uint8_t *at) const
    {
        memcpy(at, &x, 2);
        memcpy(at + y_at, &y, 2);
    }
    bool operator<(const Moved &o) const { return win != o.win ? win < o.win : off < o.off; }
};
/* The way through one path's bytes in a window, in the step's own stream and in the pass's: only onward. */
struct PathWalk
{
    int32_t win = -1;
    size_t ev = 0, chunk = 0;
    uint32_t before = 0, cbefore = 0, coff = 0;   /* the path's bytes before the event, and before the chunk; the chunk's place in the pass's data */
    /* the byte at OF of the step's own stream (in window W, which ends at END there): its place in PM's data, or -1 */
    int64_t find(const Mh2Interp::Step &seg, uint32_t path, uint32_t of, int32_t w, uint32_t begin, const std::vector<std::pair<uint32_t, uint32_t>> &chunks)
    {
        if (win != w)
        {
            *this = PathWalk();
            win = w;
            while (ev < seg.events.size() && (seg.events[ev].type != Mh2Interp::EV_GIF || seg.events[ev].off < begin))
                ev++;
        }
        for (; ev < seg.events.size(); ev++)
        {
            const Mh2Interp::Event &e = seg.events[ev];
            if (e.type != Mh2Interp::EV_GIF)
                continue;
            if (of < e.off + e.len)
                break;
            before += e.path == path ? e.len : 0;
        }
        if (ev == seg.events.size() || seg.events[ev].path != path || of < seg.events[ev].off)
            return -1;
        const uint32_t n = before + (of - seg.events[ev].off);
        for (; chunk < chunks.size(); chunk++)
        {
            if (chunks[chunk].first == path)
            {
                if (n < cbefore + chunks[chunk].second)
                    return int64_t(coff) + (n - cbefore);
                cbefore += chunks[chunk].second;
            }
            coff += chunks[chunk].second;
        }
        return -1;
    }
};
/* (with th_mx held; J: the moment's number) */
static void th_anchors(Mid &m, uint32_t al, size_t j, std::vector<Moved> &out)
{
    out.clear();
    if (!m.have_prev || !m.params.anchors || m.seg.anchors.empty())
        return;
    if (m.anc_step != m.nvs)
    {
        m.anc_step = m.nvs;
        Mh2Interp::plan_anchors(m.seg, m.prev, m.prev_idx, m.seg, m.prev_idx, m.params, m.anc);
    }
    std::vector<int32_t> dx, dy;
    Mh2Interp::move_anchors(m.anc, double(al) / 256.0, m.params, dx, dy, nullptr);
    const std::vector<Mh2Interp::Span> &from = m.alt.from;
    PathWalk walk[2];
    size_t s = 0, w = 0;
    for (const Mh2Interp::Kick &k : m.seg.kicks)
    {
        if (k.path < 2 || !k.count || k.anchor < 0 || (!dx[size_t(k.anchor)] && !dy[size_t(k.anchor)]))
            continue;
        bool lost = false;
        for (uint32_t i = 0; i < k.count; i++)
        {
            const Mh2Interp::Vertex &v = m.seg.verts[k.first + i];
            if (v.xyz_off == Mh2Interp::NO_OFF || v.fmt < 4 || v.fmt > 6)
                continue;
            Moved r;
            r.win = -1;
            r.y_at = v.fmt == 6 ? 2 : 4;
            const uint8_t *there = nullptr;
            while (s < from.size() && v.xyz_off >= from[s].of + from[s].len)
                s++;
            while (w < m.th_spans.size() && v.xyz_off >= m.th_spans[w].second)
                w++;
            if (s < from.size() && v.xyz_off >= from[s].of)
            {
                r.off = from[s].off + (v.xyz_off - from[s].of);
                there = m.alt.data.data() + r.off;
            }
            else if (w < m.th_spans.size() && v.xyz_off >= m.th_spans[w].first)
            {
                const Mid::PMom &pm = m.pwin.find(m.th_serials[w])->second.mom[j];
                const int64_t at = walk[k.path - 2].find(m.seg, k.path, v.xyz_off, int32_t(w), m.th_spans[w].first, pm.chunks);
                if (at >= 0)
                {
                    r.win = int32_t(w);
                    r.off = uint32_t(at);
                    there = pm.data.data() + at;
                }
            }
            r.x = uint16_t(v.x);
            r.y = uint16_t(v.y);
            if (!there || memcmp(there, &r.x, 2) || memcmp(there + r.y_at, &r.y, 2))   /* not what the step has: it is left alone */
            {
                lost = true;
                continue;
            }
            r.x = uint16_t(int32_t(v.x & 0xFFFF) + dx[size_t(k.anchor)]);
            r.y = uint16_t(int32_t(v.y & 0xFFFF) + dy[size_t(k.anchor)]);
            out.push_back(r);
        }
        (lost ? m.anc_lost : m.anc_moved)++;
    }
    std::sort(out.begin(), out.end());
}

/* The moment's step made from the windows' data, as th_assemble makes each of its moments: 1 (out and skip set), 0 not there (late), -1 none for this alpha. */
static int th_moment_try(Mid &m, uint32_t al, Mh2Interp::Step &out, bool &skip)
{
    std::lock_guard<std::mutex> lk(m.th_mx);
    int j = -1;
    const int r = th_moment_find(m, al, j);
    if (r != 1)
        return r;
    const size_t nw = m.th_serials.size();
    out = m.alt;
    out.events.clear();
    skip = false;
    std::vector<Moved> moved;
    th_anchors(m, al, size_t(j), moved);
    size_t at = 0;
    for (; at < moved.size() && moved[at].win < 0; at++)
        moved[at].put(out.data.data() + moved[at].off);
    auto add_window = [&](size_t wi) {
        const Mid::PMom &pm = m.pwin.find(m.th_serials[wi])->second.mom[size_t(j)];
        skip = skip || pm.skip;
        size_t off = 0;
        const size_t base = out.data.size();
        for (const auto &c : pm.chunks)
        {
            Mh2Interp::Event e;
            memset(&e, 0, sizeof(e));
            e.type = Mh2Interp::EV_GIF;
            e.path = uint8_t(c.first);
            e.off = uint32_t(out.data.size());
            e.len = c.second;
            out.data.insert(out.data.end(), pm.data.begin() + off, pm.data.begin() + off + c.second);
            out.events.push_back(e);
            off += c.second;
        }
        for (; at < moved.size() && size_t(moved[at].win) == wi; at++)
            moved[at].put(out.data.data() + base + moved[at].off);
    };
    size_t wi = 0;
    for (size_t e = 0; e <= m.alt.events.size(); e++)
    {
        while (wi < nw && m.th_marks[wi] == e)
            add_window(wi++);
        if (e < m.alt.events.size())
            out.events.push_back(m.alt.events[e]);
    }
    for (; wi < nw; wi++)
        add_window(wi);
    return 1;
}
#endif

#ifdef MH2GS_TAKE_PASS_FINISH
#undef MH2GS_TAKE_PASS_FINISH
/* The step's pass data is done with (after its last picture): what th_assemble does at its end. */
static void th_finish(Mid &m)
{
    std::lock_guard<std::mutex> lk(m.th_mx);
    uint32_t maxs = m.pfloor;
    for (uint32_t s : m.th_serials)
        maxs = std::max(maxs, s);
    if (!m.th_serials.empty())
        m.th_steps++;
    m.alt_use = false;
    m.alt.clear();
    m.alt_x.clear();
    pass2_erase(m, m.pwin.begin(), m.pwin.upper_bound(maxs));
    m.pfloor = maxs;
    m.th_serials.clear();
    m.th_marks.clear();
    m.th_spans.clear();
    m.alt_nm = 1;
    m.alt_mo = 0;
    m.alt_windows = m.alt_ok_windows = 0;
    m.alt_bad = m.alt_real = m.alt_in = false;
}
#endif

#ifdef MH2GS_TAKE_PASS_ADD
#undef MH2GS_TAKE_PASS_ADD
static void alt_step_gif(Mh2Interp::Step &st, uint32_t path, const uint8_t *p, size_t bytes)
{
    Mh2Interp::Event e;
    memset(&e, 0, sizeof(e));
    e.type = Mh2Interp::EV_GIF;
    e.path = uint8_t(path);
    e.off = uint32_t(st.data.size());
    e.len = uint32_t(bytes);
    st.data.insert(st.data.end(), p, p + bytes);
    st.events.push_back(e);
}

/* all: what came outside the windows, for every moment's stream; else the pass's data, for the moment in progress alone */
static void alt_add_gif(Mid &m, uint32_t path, const void *data, size_t bytes, bool all)
{
    if (all)   /* (the capture takes the same bytes right after this) */
        m.alt.from.push_back({uint32_t(m.alt.data.size()), uint32_t(m.cap.size()), uint32_t(bytes)});
    const uint8_t *p = static_cast<const uint8_t *>(data);
    if (!all && m.alt_mo)
    {
        if (m.alt_mo - 1 < m.alt_x.size())
            alt_step_gif(m.alt_x[m.alt_mo - 1], path, p, bytes);
        return;
    }
    alt_step_gif(m.alt, path, p, bytes);
    if (all)
        for (auto &x : m.alt_x)
            alt_step_gif(x, path, p, bytes);
}
#endif

#ifdef MH2GS_TAKE_PASS_GIF
#undef MH2GS_TAKE_PASS_GIF
    if (g && bytes && g->mid && g->mid->active && g->mid->alt_on && !g->mid->alt_real && !g->mid->alt_in && path >= 1 && path <= 3)
        alt_add_gif(*g->mid, path, data, bytes & ~size_t(15), true);
#endif

#ifdef MH2GS_TAKE_PASS_PRIV
#undef MH2GS_TAKE_PASS_PRIV
    if (g->mid && g->mid->active && g->mid->alt_on && !g->mid->alt_real && !g->mid->alt_in)
    {
        Mh2Interp::Event e;
        memset(&e, 0, sizeof(e));
        e.type = Mh2Interp::EV_PRIV;
        e.addr = addr;
        e.value = value;
        g->mid->alt.events.push_back(e);
        for (auto &x : g->mid->alt_x)
            x.events.push_back(e);
        if (addr == 0x12000070u || addr == 0x12000090u)   /* DISPFB1, DISPFB2 */
        {
            g->mid->alt.flip = true;
            for (auto &x : g->mid->alt_x)
                x.flip = true;
        }
    }
#endif

#ifdef MH2GS_TAKE_PASS_FORGET
#undef MH2GS_TAKE_PASS_FORGET
        std::lock_guard<std::mutex> lk(m.th_mx);
        /* the pass thread's step of before (its windows' serials and places) and the records it kept meanwhile (mh2gs_pass2 is not held by
         * the give-up): none of them is waited for or read again */
        m.th_serials.clear();
        m.th_marks.clear();
        m.th_spans.clear();
        if (!m.pwin.empty())
        {
            m.pfloor = std::max(m.pfloor, m.pwin.rbegin()->first);
            pass2_erase(m, m.pwin.begin(), m.pwin.end());
        }
        m.alt.clear();
        m.alt_x.clear();
        m.alt_done.clear();
        m.alt_done_x.clear();
        m.alt_nm = m.alt_nm_done = 1;
        m.alt_mo = 0;
        m.alt_windows = m.alt_ok_windows = 0;
        m.alt_use = m.alt_bad = m.alt_real = m.alt_in = false;
#endif

#ifdef MH2GS_TAKE_PASS_ENTRIES
#undef MH2GS_TAKE_PASS_ENTRIES
extern "C" MH2GS_API void mh2gs_pass(uint32_t kind, uint32_t arg, const void *data, size_t bytes)
{
    if (!g || !g->mid || !g->mid->active || !g->mid->alt_on)
        return;
    Mid &m = *g->mid;
    switch (kind)
    {
    case 0:
        m.alt_real = true;
        if (m.th_on && arg)   /* the pass thread's window: its serial, and the place in the stream it takes */
        {
            m.th_serials.push_back(arg);
            m.th_marks.push_back(uint32_t(m.alt.events.size()));
            m.th_spans.push_back({uint32_t(m.cap.size()), 0xFFFFFFFFu});
        }
        break;
    case 1:
        m.alt_real = false;
        m.alt_windows++;
        if (!m.th_spans.empty() && m.th_spans.back().second == 0xFFFFFFFFu)
            m.th_spans.back().second = uint32_t(m.cap.size());
        break;
    case 2:
    {
        /* the record's argument: the alpha in 1/256 in bits 0 to 15, the moment's number in 16 to 23, how many moments there are in 24 to 31 (0: one) */
        const uint32_t nm = std::min<uint32_t>(std::max<uint32_t>(arg >> 24, 1u), 8u), mo = std::min<uint32_t>((arg >> 16) & 255u, nm - 1);
        if (mo == 0 && nm > 1 && m.alt_x.size() != nm - 1)
            m.alt_x.assign(nm - 1, m.alt);   /* the first window of the step: the skeleton so far is each moment's */
        if (!Mh2Interp::moment_ok(mo, nm, m.alt_x.size()))
        {
            m.alt_bad = true;   /* a moment above 0 with no moment 0 before it in the step: the step is B's, and the moment's data goes nowhere */
            m.alt_in = false;
            m.alt_guard++;
            break;
        }
        m.alt_nm = nm;
        m.alt_mo = mo;
        m.alt_al[mo] = arg & 0x7FFFu;
        m.alt_skip[mo] = (arg & 0x8000u) != 0;
        m.alt_in = true;
        break;
    }
    case 3:
        if (m.alt_in && arg >= 1 && arg <= 3 && bytes)
            alt_add_gif(m, arg, data, bytes & ~size_t(15), false);
        break;
    case 4: m.alt_in = false; m.alt_ok_windows++; break;
    case 5: m.alt_bad = true; break;
    }
}

/* A moment's record begins (kind 2, or kind 7): arg1 holds the alpha, the skip bit, the moment's number (bits 16 to 23) and the window's moment count (from bit 24). The moments of a window
 * may come in any order; a moment twice, a number outside the count or another count than the window's is a bad window. */
static bool pass2_begin(Mid &m, Mid::PWin &w, uint32_t arg1)
{
    const uint32_t nm = std::min<uint32_t>(std::max<uint32_t>(arg1 >> 24, 1u), 8u), mo = (arg1 >> 16) & 255u;
    if (mo >= nm || (w.nm && nm != w.nm) || (w.nm && w.got[mo]) || w.in)
    {
        w.bad = true;
        w.in = false;
        m.th_guard++;
        return false;
    }
    if (!w.nm)
    {
        w.nm = nm;
        w.mom.assign(nm, Mid::PMom());
        w.got.assign(nm, 0);
    }
    Mid::PMom &pm = w.mom[mo];
    pm.al = arg1 & 0x7FFFu;
    pm.skip = (arg1 & 0x8000u) != 0;
    w.got[mo] = 1;
    if (w.whole.size() != nm)
        w.whole.assign(nm, 0);
    w.cur = mo;
    w.in = true;
    return true;
}

/* The pass thread's records (the second ring; a reader thread of the host calls this): arg0 = the kind in the low 4 bits and the window's serial above, arg1 the kind's
 * argument as mh2gs_pass has it; 6 says that the window's records are all here. */
extern "C" MH2GS_API void mh2gs_pass2(uint32_t arg0, uint32_t arg1, const void *data, size_t bytes)
{
    if (!g || !g->mid || !g->mid->th_on)
        return;
    Mid &m = *g->mid;
    const uint32_t kind = arg0 & 15u, ser = arg0 >> 4;
    std::lock_guard<std::mutex> lk(m.th_mx);
    if (ser <= m.pfloor)
    {
        m.th_dropped++;   /* the step it belonged to is over */
        return;
    }
    while (m.pwin.size() > 4096)   /* nobody takes them (no interpolation is running): keep the newest */
    {
        m.pfloor = std::max(m.pfloor, m.pwin.begin()->first);
        pass2_erase(m, m.pwin.begin(), std::next(m.pwin.begin()));
    }
    Mid::PWin &w = m.pwin[ser];
    switch (kind)
    {
    case 2:
        pass2_begin(m, w, arg1);
        break;
    case 3:
        if (w.in && arg1 >= 1 && arg1 <= 3 && bytes)
        {
            Mid::PMom &pm = w.mom[w.cur];
            const uint8_t *p = static_cast<const uint8_t *>(data);
            pm.data.insert(pm.data.end(), p, p + (bytes & ~size_t(15)));
            pm.chunks.push_back({arg1, uint32_t(bytes & ~size_t(15))});
        }
        break;
    case 7:
    case 8:
    {
        /* one record a moment: kind 7 begins it (arg1 as kind 2's; the first qword of the data is the count of qwords that follow), kind 8 goes on with it; each piece is a qword header
         * (path, qwords) and its data. Taken apart into the moment's data and chunks, as kinds 2, 3 and 4 would have made them. The pieces of one record are consecutive on the ring (the
         * producer holds the ring's lock across them), so one record is in progress at a time for a window, and the moments of a window may come in any order. */
        const uint8_t *p = static_cast<const uint8_t *>(data);
        size_t left_b = bytes & ~size_t(15);
        if (kind == 7)
        {
            if (left_b < 16 || !pass2_begin(m, w, arg1))
                break;
            uint32_t total;
            std::memcpy(&total, p, 4);
            w.rx_left = total;
            w.rx_cleft = 0;
            m.rx_pool.take(w.mom[w.cur].data, size_t(total) * 16);   /* (the record's quadwords, its pieces' headers among them: no less than the data) */
            p += 16;
            left_b -= 16;
        }
        else if (!w.in)
        {
            w.bad = true;   /* a continuation with no moment begun */
            m.th_guard++;
            break;
        }
        Mid::PMom &pm = w.mom[w.cur];
        auto fin = [&]() {
            if (w.in)
            {
                w.in = false;
                w.have++;
                if (w.cur < w.whole.size())
                    w.whole[w.cur] = 1;
                if (m.picwait)
                    m.th_cv.notify_all();
            }
        };
        while (left_b && w.in)
        {
            if (w.rx_cleft == 0)
            {
                uint32_t h[4];
                std::memcpy(h, p, 16);
                p += 16;
                left_b -= 16;
                if (w.rx_left == 0 || h[1] > w.rx_left - 1 || h[0] < 1 || h[0] > 3)
                {
                    w.bad = true;
                    w.in = false;
                    m.th_guard++;
                    break;
                }
                w.rx_left--;
                w.rx_cleft = h[1];
                if (h[1])
                    pm.chunks.push_back({h[0], h[1] * 16u});
                continue;
            }
            const size_t n = std::min<size_t>(left_b, size_t(w.rx_cleft) * 16);
            pm.data.insert(pm.data.end(), p, p + n);
            p += n;
            left_b -= n;
            w.rx_cleft -= uint32_t(n / 16);
            w.rx_left -= n / 16;
            if (w.rx_left == 0 && w.rx_cleft == 0)
                fin();
        }
        if (w.in && w.rx_left == 0 && w.rx_cleft == 0)
            fin();
        break;
    }
    case 4:
        if (w.in)
        {
            w.in = false;
            w.have++;
            if (w.cur < w.whole.size())
                w.whole[w.cur] = 1;
            if (m.picwait)
                m.th_cv.notify_all();
        }
        break;
    case 5: w.bad = true; break;
    case 6:
        w.done = true;
        m.th_cv.notify_all();
        break;
    }
}

/* The VSync waits here (the host calls it before mh2gs_vsync, in slices) until every window of the step has all its records from the pass thread. 1: it has, or there
 * is nothing to wait for; 0: not yet. */
extern "C" MH2GS_API int mh2gs_pass_wait(uint32_t ms)
{
    if (!g || !g->mid || !g->mid->th_on)
        return 1;
    Mid &m = *g->mid;
    if (m.th_serials.empty())
        return 1;
    std::unique_lock<std::mutex> lk(m.th_mx);
    auto ready = [&]() {
        for (uint32_t s : m.th_serials)
        {
            auto it = m.pwin.find(s);
            if (it == m.pwin.end() || !it->second.done)
                return false;
        }
        return true;
    };
    if (ready())
        return 1;
    const double t0 = now_ms();
    const bool r = m.th_cv.wait_for(lk, std::chrono::milliseconds(ms), ready);
    const double dt = now_ms() - t0;
    m.th_waited++;
    m.th_wait_sum += dt;
    m.th_wait_max = std::max(m.th_wait_max, dt);
    if (m.pw_b_only)
    {
        m.pwb_waited++;
        m.pwb_wait_sum += dt;
        m.pwb_wait_max = std::max(m.pwb_wait_max, dt);
    }
    return r ? 1 : 0;
}

/* The wait by picture (MH2_PASS_PICWAIT; development builds): waits up to us microseconds for the moment of the step in progress whose alpha is al (1/256) to be whole in every window of the
 * step. 1: it is, or it will not come (the picture is then made at once, from the moment or from B); 0: not yet. */
extern "C" MH2GS_API int mh2gs_pass_moment_wait(uint32_t al, uint32_t us)
{
    if (!g || !g->mid || !g->mid->th_on || !g->mid->picwait)
        return 1;
    Mid &m = *g->mid;
    std::unique_lock<std::mutex> lk(m.th_mx);
    int j;
    auto ready = [&]() { return th_moment_find(m, al, j) != 0; };
    if (ready())
        return 1;
    const double t0 = now_ms();
    const bool r = m.th_cv.wait_for(lk, std::chrono::microseconds(us), ready);
    const double dt = now_ms() - t0;
    m.pw_waited++;
    m.pw_wait_sum += dt;
    m.pw_wait_max = std::max(m.pw_wait_max, dt);
    m.ph_max = std::max(m.ph_max, dt);
    return r ? 1 : 0;
}

/* (development builds) The steps B's phase has left after the last step made: 0 outside B's phase (or when the pass is not by picture), 0x7fffffff when the phase has no end (the latch,
 * MH2_PASS_LETGO=0). The host reads it for MH2_PASS_BNOWIN: a step that falls in B's phase gets an empty plan, so that the core makes no moments for it. */
extern "C" MH2GS_API int mh2gs_pass_b_left(void)
{
    if (!g || !g->mid || !g->mid->th_on || !g->mid->picwait || !g->mid->pw_b_only)
        return 0;
    const Mid &m = *g->mid;
    if (!m.pw_b_len)
        return 0x7fffffff;
    return m.pw_b_len > m.pw_b_steps ? int(m.pw_b_len - m.pw_b_steps) : 0;
}

/* Whether the host's clock is steady (not a pause, a fast forward or a hitch): the rule of 4 late steps in 32 counts only steps made while it is. */
extern "C" MH2GS_API void mh2gs_pass_steady(int steady)
{
    if (g && g->mid)
        g->mid->pw_steady = steady != 0;
}
#endif

#ifdef MH2GS_TAKE_PASS_SOURCES
#undef MH2GS_TAKE_PASS_SOURCES
        {   /* the frame rate's line (both builds): the in-between pictures by source, the pass's share, the give-ups */
            uint64_t tot[5] = {};
            for (int k = 0; k < 6; k++)
                for (int j = 0; j < 5; j++)
                    tot[j] += g->mid->src_n[k][j];
            const uint64_t all = tot[0] + tot[1] + tot[2] + tot[3] + tot[4];
            mid_log("frame rate: in-between frames by source: %llu from the pass (%.1f %%), %llu B's for a late moment, %llu B's for no moment, %llu not made, %llu B's by choice; give-ups %u, steps in B's phase %llu",
                    (unsigned long long)tot[0], all ? 100.0 * double(tot[0]) / double(all) : 0.0, (unsigned long long)tot[1], (unsigned long long)tot[2], (unsigned long long)tot[3],
                    (unsigned long long)tot[4], g->mid->pw_giveups, (unsigned long long)g->mid->pw_b_total);
        }
#endif

#ifdef MH2GS_TAKE_PASS_WAITS
#undef MH2GS_TAKE_PASS_WAITS
            mid_log("wait by frame: %llu steps, %llu with a late moment after the first%s; the host's waits for a moment: %llu, %.2f ms on average, %.1f at worst",
                    (unsigned long long)g->mid->pw_steps, (unsigned long long)g->mid->pw_late_steps, g->mid->pw_b_only ? (g->mid->pw_b_len ? "; B's now (give-up phase)" : "; B's for the rest of the session") : "",
                    (unsigned long long)g->mid->pw_waited, g->mid->pw_waited ? g->mid->pw_wait_sum / double(g->mid->pw_waited) : 0.0, g->mid->pw_wait_max);
#endif
