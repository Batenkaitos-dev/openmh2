/* The names and marks over heads in a moment of the core's second pass (th_anchors in mh2gs_shared.inc), without a card. Part of the port (CC0 1.0).
 *
 * Two steps of a made-up stream: a person walks ten pixels to the right, with a mark over his head (in a window of the pass) and a name (outside the windows), beside 2D that hangs on nothing. The
 * pass's own data of the window has another length on path 1 and the same bytes on path 2, in other pieces. In the moment made for an alpha the mark and the name have to stand where the person does at
 * that alpha, in whole pixels, and nothing else may have moved.
 *   mh2gs_anchor_test           the checks
 *   mh2gs_anchor_test control   the same with the names left as the step has them (Params::anchors off): must fail */
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "mh2gs.h"
#include "mh2interp.hpp"
#include "mh2gs_pool.hpp"
#include "mh2gs_warm.hpp"

namespace
{
#define DEV_ENV(x) (static_cast<const char *>(nullptr))
#define PT(kind, picture) ((void)0)
#define MH2GS_NO_SRCREC
double now_ms() { return 0; }
#define MH2GS_TAKE_ALPHA_256
#include "mh2gs_shared.inc"
void mid_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}
struct Mid
{
    bool active = true, have_prev = false;
    Mh2Interp::Capture cap;
    Mh2Interp::Step seg, prev;
    Mh2Interp::Index prev_idx;
    Mh2Interp::Params params;
    std::vector<double> alphas{0.5};
    uint64_t nvs = 0;
#define MH2GS_TAKE_PASS_MEMBERS
#include "mh2gs_shared.inc"
};
void th_assemble(Mid &m, bool count = true);
#define MH2GS_TAKE_PASS_STEP
#include "mh2gs_shared.inc"
#define MH2GS_TAKE_PASS_FINISH
#include "mh2gs_shared.inc"
struct G { Mid *mid; } s_g, *g = &s_g;
}
#define MH2GS_TAKE_PASS_ADD
#include "mh2gs_shared.inc"
#define MH2GS_TAKE_PASS_ENTRIES
#include "mh2gs_shared.inc"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); failures++; } } while (0)

typedef std::vector<uint8_t> Bytes;

static void qword(Bytes &b, uint64_t lo, uint64_t hi)
{
    const uint64_t q[2] = {lo, hi};
    const uint8_t *const p = reinterpret_cast<const uint8_t *>(q);
    b.insert(b.end(), p, p + 16);
}

/* a sprite by register writes (A+D), as the game's 2D is: X, Y its corner in pixels, W its width */
static Bytes sprite(int x, int y, int w)
{
    enum { PRIM = 0x00, XYZ2 = 0x05, SPRITE = 6, A_D = 0xE };
    Bytes b;
    qword(b, 3 | 1ull << 15 | 1ull << 60, A_D);   /* three registers, the end of the packet */
    qword(b, SPRITE, PRIM);
    qword(b, uint64_t(x * 16) | uint64_t(y * 16) << 16 | 7ull << 32, XYZ2);
    qword(b, uint64_t((x + w) * 16) | uint64_t((y + 8) * 16) << 16 | 7ull << 32, XYZ2);
    return b;
}

/* what is no 2D: path 1 data of N quadwords that draws nothing */
static Bytes other(int n)
{
    Bytes b;
    qword(b, uint64_t(n - 1) | 1ull << 15 | 1ull << 60, 0xE);
    for (int i = 1; i < n; i++)
        qword(b, 0, 0x0F);   /* a register that does nothing */
    return b;
}

static void real(uint32_t path, const Bytes &b)
{
    if (!g->mid->alt_real)   /* outside the windows: every moment's */
        alt_add_gif(*g->mid, path, b.data(), b.size(), true);
    g->mid->cap.gif(path, b.data(), b.size());
}

static Bytes operator+(Bytes a, const Bytes &b)
{
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

enum { MARK = 0x60001, NAME = 0x40002, F = 500, Z = 100, CX = 320, CY = 200 };

/* one step: the person at X (world), so at CX + X * F / Z on the screen; the pass's moment at AL */
static void step(uint32_t serial, float x, uint32_t al)
{
    Mid &m = *g->mid;
    const float point[3] = {x, 0, Z};
    float cam[32] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, F, 0, 0, 0, 0, F, 0, 0, CX, CY, 0, 1, 0, 0, 1, 0};
    const int at = CX + int(x * F / Z);
    const Bytes mark = sprite(at - 8, 100, 16), still = sprite(20, 30, 40), name = sprite(at - 30, 150, 60) + sprite(at + 2, 150, 9);
    mh2gs_pass(0, serial, nullptr, 0);
    real(1, other(9));
    real(2, still);
    m.cap.anchor(MARK, point, cam);
    real(2, mark);
    m.cap.anchor(0, nullptr, nullptr);
    real(1, other(4));
    real(2, still);
    mh2gs_pass(1, 0, nullptr, 0);
    real(2, still);
    m.cap.anchor(NAME, point, cam);
    real(2, name);
    m.cap.anchor(0, nullptr, nullptr);
    real(2, still);
    /* the pass's own: another length on path 1, the window's 2D in one piece */
    const uint32_t head = serial << 4;
    const Bytes twod = still + mark + still, own = other(6), own2 = other(13);
    mh2gs_pass2(head | 2, al | 1u << 24, nullptr, 0);
    mh2gs_pass2(head | 3, 1, own.data(), own.size());
    mh2gs_pass2(head | 3, 2, twod.data(), twod.size());
    mh2gs_pass2(head | 3, 1, own2.data(), own2.size());
    mh2gs_pass2(head | 4, 0, nullptr, 0);
    mh2gs_pass2(head | 6, 0, nullptr, 0);
    m.nvs++;
    m.cap.finish(m.seg);
}

static void next_step()
{
    Mid &m = *g->mid;
    th_finish(m);
    std::swap(m.prev, m.seg);
    m.prev_idx.build(m.prev);
    m.have_prev = true;
}

/* the left edges, in 1/16 px, of the sprites W pixels wide in a moment, and how many are wider or narrower by a move of one corner alone */
static std::vector<int> lefts(const Mh2Interp::Step &s, int w)
{
    std::vector<int> got;
    for (const Mh2Interp::Event &e : s.events)
        for (uint32_t q = e.off; e.path == 2 && q + 64 <= e.off + e.len; q += 64)
        {
            uint16_t x0, x1;
            memcpy(&x0, &s.data[q + 32], 2);
            memcpy(&x1, &s.data[q + 48], 2);
            if (x1 - x0 == w * 16)
                got.push_back(x0);
        }
    return got;
}

int main(int argc, char **argv)
{
    const bool control = argc > 1 && !strcmp(argv[1], "control");
    std::unique_ptr<Mid> mid(new Mid);
    s_g.mid = mid.get();
    Mid &m = *mid;
    m.alt_on = m.th_on = m.picwait = true;
    m.params.anchors = !control;
    const uint32_t als[] = {128, 64, 192, 128};
    const float to[] = {2, 4, 4, 100};   /* ten pixels, ten, none, and a jump over the whole screen */
    step(1, 0, 128);
    next_step();
    float from = 0;
    for (int i = 0; i < 4; i++)
    {
        step(uint32_t(i + 2), to[i], als[i]);
        Mh2Interp::Step out;
        bool skip = false;
        CHECK(th_moment_try(m, als[i], out, skip) == 1 && !skip);
        const int here = CX + int(to[i] * F / Z), was = CX + int(from * F / Z);
        const bool jump = here - was > 100;                               /* (a jump is not followed: the step's own place) */
        const double want = jump ? here : was + (here - was) * als[i] / 256.0;
        const std::vector<int> mark = lefts(out, 16), name = lefts(out, 60), more = lefts(out, 9), still = lefts(out, 40);
        printf("from %d to %d at %u of 256: the mark at %.2f, the name at %.2f and %.2f (for %.2f)\n", was, here, unsigned(als[i]), mark.empty() ? -1.0 : mark[0] / 16.0 + 8,
               name.empty() ? -1.0 : name[0] / 16.0 + 30, more.empty() ? -1.0 : more[0] / 16.0 - 2, want);
        CHECK(mark.size() == 1 && std::abs(mark[0] / 16.0 + 8 - want) <= 0.5 && mark[0] % 16 == 0);
        CHECK(name.size() == 1 && std::abs(name[0] / 16.0 + 30 - want) <= 0.5 && name[0] % 16 == 0);
        CHECK(more.size() == 1 && name.size() == 1 && more[0] - name[0] == 32 * 16);   /* a name's letters keep their places in it */
        CHECK(still.size() == 4 && std::count(still.begin(), still.end(), 20 * 16) == 4);
        if (i == 1)
        {   /* the pass's data is not the step's there: nothing is written into it */
            const uint64_t lost = m.anc_lost;
            m.pwin.find(m.th_serials[0])->second.mom[0].data[6 * 16 + 64 + 32]++;   /* a corner of the mark */
            m.anc_step = 0;
            CHECK(th_moment_try(m, als[i], out, skip) == 1);
            CHECK(m.anc_lost == lost + 1 && lefts(out, 60).size() == 1);
        }
        next_step();
        from = to[i];
    }
    printf(failures ? "mh2gs_anchor_test: %d FAILED\n" : "mh2gs_anchor_test: all passed\n", failures);
    return failures ? 1 : 0;
}
