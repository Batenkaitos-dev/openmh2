/* The time of a flip step's pictures, a development measure (vsync_rf in mh2gs.cpp). Part of the port (CC0 1.0).
 *
 * MH2GS_PICTIME=FILE (development builds only; a release build has no call of it and does not name it): for each step the library makes
 * in-between pictures for, the step is cut into parts in the order they run, and each part's wall time and the GS thread's own CPU time are
 * kept: wall time that is not CPU time is a wait (on the graphics card inside a flush, on the vertex worker, on the host for a moment of the
 * pass). Nothing is written while the run goes: the records are kept in memory and written when the library shuts down, one line a step.
 *
 * A part has a kind (Seg) and the picture it belongs to: 0 and up an in-between picture, REAL the real picture drawn first, GOOD the real
 * chain drawn again for good at the step's end, NONE the step's own work. The time from one mark to the next goes to the later mark, so the
 * parts of a step add up to the step.
 *
 * The line: T vs=<the library's VSync count> n=<in-between pictures asked> bytes=<the step's chain> ev=<its events> total=<ms> cpu=<ms>
 * src=<one letter a picture: C a moment waited for, M a moment decided before, B the plan's vertices, b the step's own data, S not made>
 * gpu=<the renderer's accumulated GPU seconds by kind, when MH2GS_COSTS is set too; else 0s> seg=<kind:picture:wall/cpu,...>.
 * A development tool of the repository reads it. */
#ifndef MH2GS_PTIME_HPP
#define MH2GS_PTIME_HPP

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace Mh2PTime
{
enum Seg : uint8_t
{
    SPEC,       /* the registers saved, begin_speculation (local memory copied aside) */
    FEED,       /* a chain given to the renderer (gif_transfer and what it flushes) */
    SCAN,       /* the flush and the scan-out */
    RB,         /* the copy back started, the host told */
    ASM,        /* the pass thread's windows made into the step's streams, the decision, the worker started */
    REWIND,     /* rewind_speculation and the registers put back, before a picture */
    PLAN,       /* the wait for the worker's plan */
    WAIT,       /* the wait for a picture's moment (the host's, then the moment taken) */
    PIC,        /* the wait for the worker's buffer of a picture */
    END,        /* end_speculation and the registers put back */
    WORKER,     /* the wait for the worker's last picture (the wait by picture) */
    FIN,        /* the step's pass data done with, the counts */
    REMEMBER,   /* the step kept for the next one */
    OTHER,      /* what lies between */
    TAKE,       /* the wait by picture: the moment taken (the step's skeleton copied and the window's chunks added), after the host's wait (WAIT) */
    NSEG
};
enum { REAL = -1, GOOD = -2, NONE = -3, MAXPICS = 8, NGPU = 10 };

static inline const char *seg_name(int s)
{
    static const char *const names[NSEG] = {"spec", "feed", "scan", "rb", "asm", "rewind", "plan", "wait", "pic", "end", "worker", "fin", "remember", "other", "take"};
    return s >= 0 && s < NSEG ? names[s] : "?";
}

struct Mark
{
    uint8_t seg;
    int8_t pic;
    float wall, cpu;   /* ms */
};

struct Rec
{
    uint64_t vs;
    uint32_t n, bytes, events;
    size_t first, count;   /* its marks */
    double total, cpu;     /* ms */
    char src[MAXPICS + 1];
    double gpu[NGPU];
};

/* CLOCK has wall_ms() and cpu_ms(): ms, never falling (mh2gs.cpp gives the steady clock and the thread's CPU time; the test its own). */
template <class CLOCK> struct Log
{
    bool on = false;
    std::string path;
    std::vector<Rec> recs;
    std::vector<Mark> marks;
    CLOCK clock;
    size_t max_recs = 60000;   /* a run of over half an hour at 30 steps a second keeps its first 60000 steps */

    /* FILE nullptr or empty: off, and nothing is allocated. */
    void start(const char *file)
    {
        if (!file || !file[0])
            return;
        path = file;
        recs.reserve(max_recs);
        marks.reserve(max_recs * 48);
        on = true;
    }

    void begin(uint64_t vs, size_t n, size_t bytes, size_t events)
    {
        open = false;
        if (!on || recs.size() >= max_recs)
            return;
        Rec r = {};
        r.vs = vs;
        r.n = uint32_t(n);
        r.bytes = uint32_t(bytes);
        r.events = uint32_t(events);
        r.first = marks.size();
        for (size_t k = 0; k < n && k < size_t(MAXPICS); k++)
            r.src[k] = '-';
        recs.push_back(r);
        w0 = wl = clock.wall_ms();
        c0 = cl = clock.cpu_ms();
        open = true;
    }

    /* The time since the mark before (or begin) is the part SEG of picture PIC. */
    void mark(Seg seg, int pic)
    {
        if (!open)
            return;
        const double w = clock.wall_ms(), c = clock.cpu_ms();
        Mark mk;
        mk.seg = seg;
        mk.pic = int8_t(pic);
#ifdef MH2GS_PTIME_CONTROL
        mk.wall = float(w - w0);   /* (the unit test's control) a wrong measure: the time since the step began */
        mk.cpu = float(c - c0);
#else
        mk.wall = float(w - wl);
        mk.cpu = float(c - cl);
#endif
        marks.push_back(mk);
        wl = w;
        cl = c;
    }

    void src(size_t k, char ch)
    {
        if (open && k < size_t(MAXPICS))
            recs.back().src[k] = ch;
    }

    /* GPU (NG values, or nullptr): the renderer's accumulated GPU time by kind at the step's end. */
    void end(const double *gpu, int ng)
    {
        if (!open)
            return;
        Rec &r = recs.back();
        r.count = marks.size() - r.first;
        r.total = wl - w0;
        r.cpu = cl - c0;
        for (int i = 0; gpu && i < ng && i < int(NGPU); i++)
            r.gpu[i] = gpu[i];
        open = false;
    }

    /* Writes the file; false when it is off or the file cannot be made. */
    bool dump() const
    {
        if (!on)
            return false;
        FILE *f = fopen(path.c_str(), "w");
        if (!f)
            return false;
        fprintf(f, "pictime %zu steps; ms; seg=kind:picture:wall/cpu (picture -1 the real one, -2 the chain for good, -3 the step's own)\n", recs.size());
        for (const Rec &r : recs)
        {
            fprintf(f, "T vs=%llu n=%u bytes=%u ev=%u total=%.3f cpu=%.3f src=%s gpu=", (unsigned long long)r.vs, r.n, r.bytes, r.events, r.total, r.cpu, r.src[0] ? r.src : "-");
            for (int i = 0; i < int(NGPU); i++)
                fprintf(f, "%s%.6f", i ? "," : "", r.gpu[i]);
            fprintf(f, " seg=");
            for (size_t i = 0; i < r.count; i++)
            {
                const Mark &mk = marks[r.first + i];
                fprintf(f, "%s%s:%d:%.3f/%.3f", i ? "," : "", seg_name(mk.seg), int(mk.pic), mk.wall, mk.cpu);
            }
            fprintf(f, "\n");
        }
        fclose(f);
        return true;
    }

private:
    double w0 = 0, c0 = 0, wl = 0, cl = 0;
    bool open = false;
};
}

#endif
