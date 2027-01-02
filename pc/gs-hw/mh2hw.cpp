/* Our own renderer as a library (mh2hw): the game's GS stream drawn by the graphics card's own rasteriser, behind the interface of today's renderer
 * (pc/gs/mh2gs.h). Part of the port (CC0 1.0); it uses volk and the Vulkan headers and nothing of paraLLEl-GS.
 *
 * The host loads it in the place of mh2gs with renderer = new (pc/host/gs.c). The stream is decoded on the processor (mh2hw_stream.hpp) straight into
 * the card's memory; at a VSync the draws since the last one go to the card, with the stretch of the shown frame to 640 columns and its copy to the
 * processor. Two pictures (the game's two frames) and one depth, at 1, 2, 4 or 8 times the original's size. Anti-aliasing (the host's 2 to 16 samples a pixel): they are
 * drawn at 2 or 4 times it and shown smaller, each pixel the mean of those it stands for. With the sharp scaling the finished picture has its size in the window (mh2hw_fit): the card filters it.
 *
 * What the game reads back (the pause's picture) is the frame at the original's size, in the GS's own words; when it shows it again it is drawn as it was, at the size it had (`still`). A save state holds the decoder's memory and
 * registers and the two frames at the original's size, and is good for this library alone.
 *
 * The in-between pictures (60, 120 and 144 a second; `Mids`): the step's stream read again with its vertices moved by the matcher (pc/gs/mh2interp.hpp, the one today's
 * renderer uses), or the stream the core's second pass made for that moment (mh2gs_pass2; the waits, the choice of the source and the give-up are today's renderer's text), each
 * drawn into a picture of its own. The game's two frames are not touched, so nothing has to be put back after one.
 *
 * Texture packs, and the game's textures written to files: mh2hw_packs.hpp.
 *
 * Switches (the environment; none of them in a release): GRANITE_VULKAN_DEVICE_INDEX (the card, as today's renderer takes it), MH2HW_SCALE=1|2|4|8 (drawn and shown at it), MH2HW_MSAA=1|2|4|8,
 * MH2HW_FILTER=1 (the texture filter in whole numbers), MH2HW_SUM=0|1 (how the card is taken to round a blend: mh2hw_blend.hpp, CardSum; measured without it;
 * 2: the one that is not measured, for a control),
 * MH2HW_TIME=1 (the card's own time for a picture and the processor's by parts, in the summary; 2: what each kind of draw covers instead, by queries around every draw),
 * MH2HW_SAVE=N (which of the savings are on: see `save`), MH2HW_BIAS=X (what is added to a slope's depth, in steps: see `pipeline`),
 * MH2HW_VIEW=frame (the viewport as large as the frame: see `view_of`), MH2HW_STILL=0 (the pause's frame at the original's size: see `still`),
 * MH2HW_KEYS=1 (the pipelines by their keys in the summary, for mh2hw_first.hpp, and a line for each made after the first picture),
 * MH2HW_THREADS=N (the threads that read the in-between pictures' streams; 0: none),
 * MH2HW_CALM=N (after so many steps with every moment from the core's second pass the matcher waits until it is asked; 0: it always works),
 * MH2HW_MIDCTL=start|own|keys|check|list|uploads|slow (tests of the in-between pictures: see `no_start`, `unmoved`, `check_look` and `slow_one`),
 * MH2HW_FAULT=KIND[:N[:SIZE]] (a planted fault, for the compare tool's own proof: see `Fault`).
 *
 * A card that fails (its driver is started again, it does not answer): the game's stream goes on being decoded, since what it uploads it sends once, and the card's side is
 * made again, tried at every VSync for 20 seconds (`Life`). mh2hw_health tells the host. */
#include <atomic>
#include <cstdarg>
#include <map>
#include <memory>
#include <string>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

#include "volk.h"

#include "../gs/mh2gs.h"
#include "../gs/mh2gs_card.h"
#include "../gs/mh2interp.hpp"
#include "../gs/mh2gs_pic.hpp"
#include "../gs/mh2gs_pool.hpp"
#include "../gs/mh2gs_warm.hpp"
#include "mh2hw_stream.hpp"
#include "mh2hw_blend.hpp"
#include "mh2hw_first.hpp"
#include "mh2hw_spv.inc"
#include "mh2hw_packs.hpp"
#define getenv(name) (static_cast<const char *>(nullptr))   /* a release has none of the switches below, and does not name them */

using namespace mh2hw;

namespace
{
struct Fail { const char *what; long v; };
#define VK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) throw Fail{#x, long(r_)}; } while (0)

double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* Where the processor's time goes on the host's thread, by parts (MH2HW_TIME, in the summary): lap(X) gives X the time since the last one. */
enum Lap { L_READ, L_CAPTURE, L_ASIDE, L_FINISH, L_OWN, L_OWNSEND, L_PLAN, L_WAIT, L_TAKE, L_VERTS, L_CARD, L_AGAIN, L_READING, L_TEX, L_DRAWS, L_SEND, L_TELL, L_WORKER, L_FIN, L_REMEMBER, L_COUNT };
const char *const lap_name[L_COUNT] = {"the first reading", "the matcher's capture", "the pass's copy", "the capture's end", "the own picture's draws", "its sending", "waiting for the plan", "waiting for the moment",
                                       "the moment's stream", "waiting for the vertices", "waiting for the card", "beginning the second reading", "waiting for the second reading", "new textures", "the draws", "the sending", "telling the host", "waiting for the matcher's end",
                                       "the count", "what the next step needs"};
struct Laps
{
    bool on = false;
    double last = 0, sum[L_COUNT] = {}, most[L_COUNT] = {};
    void start() { if (on) last = now_ms(); }
    void lap(Lap k)
    {
        if (!on)
            return;
        const double t = now_ms(), d = t - last;
        sum[k] += d;
        most[k] = std::max(most[k], d);
        last = t;
    }
} s_laps;

/* The host's ear while mh2gs_vsync runs (mh2gs_set_notify): a picture's copy is started (its id, -1 the game's own, k an in-between one), or a moment to look at the finished ones. */
mh2gs_notify_fn s_notify;
void *s_notify_user;
void notify(u64 id, int index)
{
    if (s_notify)
        s_notify(s_notify_user, id, index);
}
double s_look_ms = 2, s_look_last = 0;             /* (Windows takes a wait of less than a millisecond for none: the thread would go round until it is over) */
void (*s_between)(void *);                         /* while the caller waits: what else it can do (Ren::hand_out) */
void *s_between_user;
void between() { if (s_between) s_between(s_between_user); }
void look_if_due()
{
    between();
    const double t = now_ms();
    if (t - s_look_last < s_look_ms)
        return;
    s_look_last = t;
    notify(0, -3);
}
/* the thread that makes the moved vertices, and three rules of the step: today's renderer's text */
#define MH2GS_TAKE_WORKER
#define MH2GS_TAKE_LAST_CTX
#define MH2GS_TAKE_ALPHA_256
#include "../gs/mh2gs_shared.inc"
/* what the text of the core's second pass names besides: its switches, its lines in the log, and today's renderer's timer, which is not here */
#define DEV_ENV(x) getenv(x)
#define PT(kind, picture) s_laps.lap(L_##kind)
#define MH2GS_NO_SRCREC
void (*s_log_fn)(const char *line, void *user);
void *s_log_user;
void mid_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void mid_log(const char *fmt, ...)
{
    char line[1000];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (s_log_fn)
        s_log_fn(line, s_log_user);
    else
        fprintf(stderr, "%s\n", line);
}

/* A stream read where it lies: a step's events, or, for a moment of the second pass, what came outside its windows with the moment's part of each window in its place. */
struct View
{
    struct Piece { u32 path; const u8 *p; size_t n; };
    std::vector<Piece> all;
    std::vector<std::vector<u8>> own;             /* the pieces that are not the step's bytes: something in them was moved */
    void of(const Mh2Interp::Step &s, const u8 *data)
    {
        all.clear();
        for (const Mh2Interp::Event &e : s.events)
            if (e.type == Mh2Interp::EV_GIF)
                all.push_back({e.path, data + e.off, e.len});
    }
};
/* A second reading of a step, for one in-between picture: into the buffers of its slot. */
struct Reading
{
    Decoder again{0};
    View view;
    const Decoder::Start *at = nullptr;
    Decoder *first = nullptr;
    u32 slot = 0;
    bool by_key = false, own = false;             /* the textures by the registers; the stream is the second pass's */
    bool none = false;                            /* no picture is made for this alpha */
    bool full = false;                            /* its buffers were too small */
    std::atomic<bool> stop{false};                /* nobody waits for it any more: it ends where it is, */
    bool cut = false;                             /* and has not read all */
    bool slow = false;                            /* (a test) it stands still until it is stopped, two seconds at the most */
    bool over = true;                             /* (Crew::mu) it is done */
    double ms = 0;
    Reading()
    {
        again.user = this;
        again.on_full = [](void *u) { Reading *r = static_cast<Reading *>(u); r->full = true; r->again.restart(); };
    }
    void read()
    {
        const double t = now_ms();
        full = cut = false;
        again.read_again(*at, *first, by_key);
        for (size_t i = 0; i < view.all.size() && !cut; i++)
        {
            while (slow && i == view.all.size() / 2 && !stop && now_ms() - t < 2000)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            cut = stop;
            if (!cut)
                again.gif(view.all[i].path, view.all[i].p, view.all[i].n);
        }
        ms = now_ms() - t;
    }
};
/* Their threads. What is said to the card is the caller's own work. */
struct Crew
{
    std::mutex mu;
    std::condition_variable work, over;
    std::vector<std::thread> th;
    std::vector<Reading *> asked;                 /* the oldest first */
    bool quit = false;
    ~Crew()
    {
        {
            const std::lock_guard<std::mutex> lk(mu);
            quit = true;
        }
        work.notify_all();
        for (std::thread &x : th)
            x.join();
    }
    void ask(Reading *r, size_t threads)
    {
        while (th.size() < threads)
            th.emplace_back([this] { run(); });
        {
            const std::lock_guard<std::mutex> lk(mu);
            r->over = false;
            asked.push_back(r);
        }
        work.notify_one();
    }
    bool done(const Reading *r)
    {
        const std::lock_guard<std::mutex> lk(mu);
        return r->over;
    }
    bool wait(const Reading *r, double ms)        /* that long at the most; true: it is done */
    {
        std::unique_lock<std::mutex> lk(mu);
        return over.wait_for(lk, std::chrono::duration<double, std::milli>(ms), [&] { return r->over; });
    }
    void run()
    {
        std::unique_lock<std::mutex> lk(mu);
        for (;;)
        {
            work.wait(lk, [&] { return quit || !asked.empty(); });
            if (quit)
                return;
            Reading *const r = asked.front();
            asked.erase(asked.begin());
            lk.unlock();
            r->read();
            lk.lock();
            r->over = true;
            over.notify_all();
        }
    }
};

/* What the in-between pictures need beside the card: the step as the matcher takes it, the step before, and a second reader of the stream (it has no texture memory). It outlives a card
 * that fails. */
struct Mids
{
    bool active = true;                            /* false: given up (mh2gs_interp_stop), nothing is taken in */
    Mh2Interp::Capture cap;
    Mh2Interp::Step seg, prev;                    /* what came since the last VSync; the last step's kicks and vertices */
    Mh2Interp::Index prev_idx;
    Mh2Interp::Plan plan;
    Mh2Interp::Params params;                     /* today's renderer's, as the released game plays with them */
    bool have_prev = false;
    bool whole = false;                           /* the step has been read from its start, and the game read none of the memory in it */
    std::vector<double> alphas{0.5};
    std::vector<u64> ids;
    std::vector<std::vector<u8>> pic_data;            /* the step's stream at each picture's alpha */
    /* The matcher: the vertices of a step's in-between pictures out of the two steps, for a moment the core's second pass does not bring in time. After CALM steps in which every moment came
     * it is asked only when one is missing (`put_off`): it works a quarter of a core all the time otherwise, and nothing is taken from it. */
    struct Matcher : VertexWorker
    {
        std::function<void()> put_off;
        bool spared = false;                      /* the step is over and it was not asked: there is no plan and there are no vertices to wait for */
        bool wait_plan()
        {
            if (spared)
                return false;
            if (put_off)
            {
                const std::function<void()> f = std::move(put_off);
                put_off = nullptr;
                f();
            }
            return VertexWorker::wait_plan();
        }
    };
    std::unique_ptr<Matcher> vw{new Matcher};
    unsigned calm = 0, calm_after = 60;           /* the steps behind each other with every moment there; MH2HW_CALM=N, 0: it works at every step */
    u64 n_put_off = 0, n_asked = 0;
    size_t busy = 0;                              /* pictures the worker was asked for and not waited for yet */
    u64 nvs = 0;
    std::vector<std::unique_ptr<Reading>> again;  /* the step's second readings, one a picture, */
    size_t begun = 0, given = 0;                  /* of these so many are begun, and so many of them given to the card or known to be none */
    std::exception_ptr held;                      /* what went wrong while the host's own waiting called us */
    Decoder::Start at;                            /* the registers at the step's start */
    /* what the frames held at the step's start, where its first draws do not clear them */
    bool looked = false, bare[2] = {}, drawn[2] = {};   /* for each frame: the step draws over what was there; the step draws in it at all */
    int kept = -1;                                /* the frame whose content was put aside */
    Tiles pend0[2];
    mh2gs_interp_status st;
    u64 n_kept = 0, n_both = 0, n_grown = 0, n_tainted = 0, n_left = 0;
    double ms_plan = 0, ms_make = 0, ms_worst = 0, ms_read = 0, ms_read_worst = 0;
    u64 n_looks = 0, n_wrong = 0, n_ups = 0, n_ups_other = 0, n_ups_steps = 0;      /* MH2HW_MIDCTL=check */
#define MH2GS_TAKE_PASS_MEMBERS
#include "../gs/mh2gs_shared.inc"
    Crew crew;                                    /* the last member: its threads end before what they read goes */

    Mids() { memset(&st, 0, sizeof(st)); st.state = 1; memset(&at, 0, sizeof(at)); }
    /* the worker reads the step and the one before it: neither is touched while it does */
    void halt()
    {
        vw->put_off = nullptr;
        vw->spared = false;
        if (busy && vw->wait_plan())
            vw->wait(busy - 1);
        busy = 0;
        for (; given < begun; given++)
            while (!crew.wait(again[given].get(), 1000)) {}
        given = begun = 0;
    }
    /* begun anew: the next step has none before it */
    void forget()
    {
        halt();
        cap.reset();
        seg.clear();
        prev.clear();
        prev_idx.clear();
        ids.clear();
        have_prev = whole = false;
        forget_pass(*this);
    }
    static void forget_pass(Mids &m);
    void start()
    {
        VertexWorker::Batch b;
        b.base = &seg;
        b.prev = &prev;
        b.prev_idx = &prev_idx;
        b.plan = &plan;
        b.src = &seg.data;
        b.out = &pic_data;
        b.make_plan = true;
        b.step = nvs;
        b.params = params;
        for (double a : alphas)
            b.alphas.push_back(alpha_256(a));
        pic_data.resize(alphas.size());
        const bool wait = calm_after && calm >= calm_after;
        if (!wait)
        {
            busy = alphas.size();
            vw->start(b);
            return;
        }
        n_put_off++;
        vw->put_off = [this, b] {
            n_asked++;
            busy = alphas.size();
            vw->start(b);
        };
    }
    void next(const Decoder &d)                   /* after a VSync */
    {
        d.start_out(at);
        whole = true;
        looked = false;
        kept = -1;
        bare[0] = bare[1] = drawn[0] = drawn[1] = false;
    }
};
typedef Mids Mid;
#define MH2GS_TAKE_REMEMBER
#include "../gs/mh2gs_shared.inc"
/* The core's second pass: the windows of a step as they come, and a moment's stream out of them. */
static void th_assemble(Mid &m, bool count = true);
#define MH2GS_TAKE_PASS_STEP
#include "../gs/mh2gs_shared.inc"
#define MH2GS_TAKE_PASS_FINISH
#include "../gs/mh2gs_shared.inc"
/* th_moment_try's answer with nothing copied: the windows stay as they are until th_finish. */
static int th_moment_try(Mid &m, u32 al, View &out, bool &skip)
{
    const std::lock_guard<std::mutex> lk(m.th_mx);
    int j = -1;
    const int r = th_moment_find(m, al, j);
    if (r != 1)
        return r;
    const size_t nw = m.th_serials.size();
    out.all.clear();
    out.own.clear();
    skip = false;
    std::vector<Moved> moved;
    th_anchors(m, al, size_t(j), moved);
    const auto piece = [&](u32 path, const u8 *p, size_t n, int32_t win, size_t off) {   /* N bytes that stand at OFF of window WIN's data (-1: of the skeleton) */
        Moved want;
        want.win = win;
        want.off = u32(off);
        auto it = std::lower_bound(moved.begin(), moved.end(), want);
        if (it != moved.end() && it->win == win && it->off < off + n)
        {
            out.own.emplace_back(p, p + n);
            u8 *const own = out.own.back().data();
            for (; it != moved.end() && it->win == win && it->off < off + n; ++it)
                it->put(own + (it->off - off));
            p = own;
        }
        out.all.push_back({path, p, n});
    };
    size_t w = 0;
    for (size_t e = 0; e <= m.alt.events.size(); e++)
    {
        for (; w < nw && (e == m.alt.events.size() || m.th_marks[w] == e); w++)
        {
            const Mid::PMom &pm = m.pwin.find(m.th_serials[w])->second.mom[size_t(j)];
            skip = skip || pm.skip;
            size_t off = 0;
            for (const auto &c : pm.chunks)
            {
                piece(c.first, pm.data.data() + off, c.second, int32_t(w), off);
                off += c.second;
            }
        }
        if (e < m.alt.events.size() && m.alt.events[e].type == Mh2Interp::EV_GIF)
            piece(m.alt.events[e].path, m.alt.data.data() + m.alt.events[e].off, m.alt.events[e].len, -1, m.alt.events[e].off);
    }
    return 1;
}
void Mids::forget_pass(Mids &m)
{
#define MH2GS_TAKE_PASS_FORGET
#include "../gs/mh2gs_shared.inc"
    m.th_pending = false;
}
void pass_setup(Mids *m, const mh2gs_config *cfg)
{
#define MH2GS_TAKE_PASS_SETUP
#include "../gs/mh2gs_shared.inc"
    if (m->alt_on && !(m->th_on && m->picwait))
    {
        mid_log("our own renderer takes the second pass on its thread and by picture alone: it is off");
        m->alt_on = m->th_on = false;
    }
}
/* What the pass's records go to: the reader of their ring is a thread of the host's, and a card that fails has the renderer made anew under it. */
struct Door { Mids *mid = nullptr; } s_door, *const door = &s_door;

/* The planted faults, each one thing wrong in every picture that has it. N chooses the draw, in thousandths of the picture's draws; for the clear, which of
 * the picture's clears (an untextured sprite that covers the whole frame: of the colour, or of the depth alone), counted from 0. */
/* lost and hang are the card's own: from VSync N on, SIZE times (1): lost as if the driver had said so, hang by a draw that takes the card longer than Windows gives it. */
enum Fault { F_NONE, F_DRAW, F_BLEND, F_TEXEL, F_SCISSOR, F_CLEAR, F_LOST, F_HANG, F_COUNT };
const char *const fault_name[F_COUNT] = {"none", "draw", "blend", "texel", "scissor", "clear", "lost", "hang"};

struct Buf { VkBuffer b = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; u8 *p = nullptr; VkDeviceSize n = 0; };
struct Img { VkImage i = VK_NULL_HANDLE; VkImageView v = VK_NULL_HANDLE; VkDeviceMemory m = VK_NULL_HANDLE; };

const u32 FW = 512, FH = 448, SLOTS = 4, MID_SLOTS = 8, ALL_SLOTS = SLOTS + MID_SLOTS;
const u32 PIPE_KEYS = 1u << 17;
const VkFormat FRAME = VK_FORMAT_R16G16B16A16_SFLOAT;      /* the two frames: 1 + the colour / 1024, red 1 + red / 2048 (mh2hw_blend.hpp), and the alpha / 255 */

/* What the host asked for: kept, since the card's side may have to be made again. */
struct Setup
{
    void (*log_fn)(const char *line, void *user) = nullptr;
    void *log_user = nullptr;
    std::string cache;
    u32 fit_w = 0, fit_h = 0;                      /* the finished picture's size and the filter's edge (mh2hw_fit); 0: the picture's own size */
    float fit_a = 0;
    std::string card;                              /* the card's name in the settings (mh2gs_card.h); empty: any */
    u32 scale = 1, samples = 1, vram_mb = 4;       /* the picture's size, in the original's; the samples a pixel of the original's asked for */
};
/* FINE; AWAY: the card failed and its side is made again as soon as it can be; GONE: it could not be, and nothing more is drawn. */
enum Life { FINE, AWAY, GONE };

struct Ren
{
    Setup set;
    void log(const char *fmt, ...)
    {
        char line[600];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(line, sizeof(line), fmt, ap);
        va_end(ap);
        if (set.log_fn)
            set.log_fn(line, set.log_user);
        else
            fprintf(stderr, "%s\n", line);
    }

    Life life = FINE;
    double failed_at = 0, next_try = 0;            /* since when the card is away, and when its side is tried again */
    std::vector<double> back_at;                   /* when it came back, each time */
    std::vector<u8> blind_v, blind_i, blind_s;     /* where the stream's vertices go meanwhile */
    bool answers = true;                           /* false: it stopped answering without a word, and what it holds is left alone */

    VkInstance inst = VK_NULL_HANDLE;
    VkPhysicalDevice phys = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties props;
    VkPhysicalDeviceMemoryProperties mem;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    u32 family = 0, scale = 1, shown = 1, msaa = 1, shot_w = 0, shot_h = 0;     /* scale: the frames' size, in the original's; shown: the picture's */
    VkSampler samp[2] = {};
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    static const int MODS = 10;
    VkShaderModule mods[MODS] = {};
    Img table;                                    /* mh2hw_blend.hpp */
    VkDescriptorSet table_set;
    Img under;                                    /* a copy of the frame under a draw whose blend only the shader can do (B_READ); made when the first one comes */
    VkDescriptorSet under_set = VK_NULL_HANDLE;
    u64 n_under = 0;
    /* The frame the game last read back whole, as it was drawn: the pause and a quest's end show it again as a texture, whose texels are the words the game was given (is_still). Drawn from
     * this copy it keeps the size it had. Nothing the game reads changes. MH2HW_STILL=0: the texture as the game sends it. */
    Img still;
    VkDescriptorSet still_set = VK_NULL_HANDLE;
    VkPipeline still_pipe = VK_NULL_HANDLE;
    std::vector<u8> still_words;                  /* what the game was given of it, */
    u32 still_rows = 0;                           /* so many rows so far (it reads the halves one after the other); all: it is whole */
    u64 still_kicks = 0;                          /* nothing was drawn between them */
    int still_of = -1;
    bool stills = true;
    u64 n_still = 0;
    CardSum sum = SUM_CUT;
    VkPipelineLayout clamp_layout = VK_NULL_HANDLE;
    VkPipeline clamp_pipe[2] = {};                /* after draws that add, and that take away */
    VkQueryPool times = VK_NULL_HANDLE;           /* MH2HW_TIME */
    VkQueryPool shaded = VK_NULL_HANDLE, passed = VK_NULL_HANDLE;      /* MH2HW_TIME=2: around each draw, the pixels shaded and those that reached the frame */
    static const u32 PER_SLOT = 4096;
    struct Kind { u64 draws = 0, shaded = 0, passed = 0; };
    std::map<std::string, Kind> kinds;
    std::vector<std::string> asked[ALL_SLOTS];    /* a slot's queries: the kinds of its draws */
    double ms_card = 0, ms_card_worst = 0, ms_scan = 0, ms_scan_worst = 0;
    u64 n_timed = 0, n_clamp = 0, n_scan_timed = 0;
    double ms_mid = 0, ms_mid_worst = 0;          /* the in-between pictures' draws */
    u64 n_mid_timed = 0;
    VkPipelineLayout scan_layout = VK_NULL_HANDLE;
    VkDescriptorPool fixed_pool = VK_NULL_HANDLE;
    VkPipeline sharp_pipe = VK_NULL_HANDLE, scan_pipe = VK_NULL_HANDLE;
    VkDescriptorSet frame_set[2];                 /* the two frames, for the scan-out */
    int filter = 0;                               /* gs.frag, FILTER (MH2HW_FILTER=1: the four texels mixed in whole numbers, for a comparison) */
    VkPipelineCache pcache = VK_NULL_HANDLE;
    std::string pcache_path;                       /* this card's file */
    size_t pcache_written = 0;
    std::vector<u32> pcache_keys;                  /* the pipelines of the sessions before */
    std::map<u32, VkPipeline> pipes;
    double pipe_ms = 0, pipe_worst = 0;
    size_t n_first = 0;                            /* made before the first picture, */
    double first_ms = 0;                           /* in this time */

    Img color[2], color_ms, depth, shot, one;     /* one: a frame at the original's size, for what the game reads and for a save state */
    Img half[2];                                  /* between: twice and four times that (frame_words) */
    std::unique_ptr<Mids> mid;                    /* null: 30 pictures were asked for */
    Img mcolor, mdepth, scolor, sdepth;           /* an in-between picture and its depth, for all of them in turn; and a step's start, put aside where it is needed (Mids::kept) */
    VkDescriptorSet mid_set = VK_NULL_HANDLE;
    Tiles mpend[2];
    bool unmoved = false;                         /* MH2HW_MIDCTL=own: the in-between pictures are drawn from the step's own stream, so each must be the next real one bit for bit (the second reading alone) */
    bool keyed = false;                           /* =keys: the same, with the textures found as in a stream of the second pass's */
    int check_look = 0;                           /* =check (1): each picture of the pass's is read once more by a decoder with a memory of its own, and the textures of its draws are compared; =list (2), its control: the
                                                   * pass's stream takes the textures by the step's list; =uploads (3): the draws take that decoder's textures, what the pass itself uploads, as today's renderer's do; =uploadsctl (4), its control: those that are
                                                   * not the step's with their colours inverted */
    std::vector<int32_t> exact_id;                /* (3, 4) its textures' numbers in ours */
    std::unique_ptr<Decoder> exact;
    std::vector<u8> exact_at;                     /* the memory and the registers at the step's start */
    size_t crews = 0;                             /* the threads of the second readings (MH2HW_THREADS=N; 0: none, the host's own does them) */
    double late_ms = 15;                          /* so long the end of a step waits for one reading; 0: as long as it takes (tests in which every picture is looked at) */
    bool slow_one = false, show_cut = false;      /* MH2HW_MIDCTL=slow: each step's second reading stands still until it is stopped; =slowshown, the test's control: and is given to the card all the same */
    bool inside = false;                          /* hand_out is at work: the host's waits in it call nobody */
    bool no_start = false;                        /* MH2HW_MIDCTL=start, the control of mh2hw_mids_test: what a step began with is not put under its in-between pictures */
    int mid_t = -1;                               /* the frame the in-between picture being drawn stands for; -1: the game's own frames are drawn */
    u32 mi = 0;
    Decoder *now = nullptr;                       /* whose draws are being made */
    bool drawn[2] = {true, true};                 /* the frame has changed since it was last given out */
    Tiles pend[2][2];                             /* of each frame: where a sum may have gone over 255 [0] or below 0 [1] and has not been brought back yet */
    /* What the draws are spared (MH2HW_SAVE=N, all without it), each by itself so that it can be measured alone: 1 a draw whose alpha is whole throughout is not blended; 2 no alpha test where
     * every pixel passes it, no draw where none does; 4 the shader with one output where the blend needs no factor; 8 a clear of the whole frame is the pass's own; 16 the clear of the depth in the
     * middle of a picture too; 32 the whole parts of a draw stand by themselves */
    u32 save = ~0u;
    float bias = 0.5f;                            /* MH2HW_BIAS */

    struct Tex { Img img; VkDescriptorSet set; float whole = 1.0f; bool usual = false; };     /* whole: the game's texels in one of the image's, 1 but for a pack's; usual: its alpha is 255 for a solid texel */
    std::vector<Tex> texs;
    std::unique_ptr<mh2hw_packs::Packs> packs;
    std::unique_ptr<mh2hw_packs::Dump> dump;
    std::vector<mh2hw_packs::PackFile *> tex_file;  /* a pack's file for the texture of this number, or null */
    std::vector<u32> tex_waits;                     /* those drawn with the game's own until their file is read */
    std::vector<Img> tex_old;                       /* what stood in for them */
    bool bc7 = false;
    u64 n_replaced = 0;
    std::vector<VkDescriptorPool> pools;
    u32 pool_left = 0;
    struct Block { VkDeviceMemory m; VkDeviceSize used, size; u32 type; };
    std::vector<Block> tex_blocks;
    VkDeviceSize tex_bytes = 0;
    size_t tex_keep = size_t(768) << 20;           /* over this much card memory the textures are let go, and made again as they are drawn */

    VkSemaphore done = VK_NULL_HANDLE;             /* a timeline: the number of the last submission the card has finished */
    u64 serial = 0;
    struct Slot { VkCommandPool pool = VK_NULL_HANDLE; VkCommandBuffer cmd = VK_NULL_HANDLE; Buf vtx, idx, spr, stage; u64 serial = 0; bool timed = false, scanned = false; } slot[ALL_SLOTS];
    u32 si = 0;
    bool open = false;

    struct Read { Buf b; u64 id = 0, serial = 0; u32 w = 0, h = 0; } rb[MH2GS_READBACKS];
    bool fitted = false;                           /* the finished picture has the window's size, by the sharp filter */
    u64 rb_count = 0, last_id = 0;
    int last_shown = -1;
    u64 last_priv[0x40] = {};

    Buf rdbuf;
    std::vector<u8> rd;                            /* what the game reads back, and how far it has read */
    size_t rd_at = 0;

    std::unique_ptr<Decoder> d;
    int fault = F_NONE;
    u32 fault_n = 500, fault_size = 0;
    u64 told[U_COUNT] = {};

    /* what the session was (the log's summary) */
    u64 n_stream = 0, n_vsync = 0, n_pic = 0, n_scan = 0, n_flush = 0, n_draw = 0, n_reads = 0, n_forgot = 0;
    u64 draw_from = 0;                          /* MH2HW_FROM */
    double ms_draw = 0, ms_wait = 0, ms_draw_worst = 0;

    /* ---- memory ---- */
    u32 mem_type(u32 bits, VkMemoryPropertyFlags want, VkMemoryPropertyFlags also) const
    {
        for (int pass = 0; pass < 2; pass++)
            for (u32 i = 0; i < mem.memoryTypeCount; i++)
                if ((bits >> i & 1) && (mem.memoryTypes[i].propertyFlags & want) == want && (pass || (mem.memoryTypes[i].propertyFlags & also) == also))
                    return i;
        throw Fail{"no memory type", long(want)};
    }
    Buf buffer(VkDeviceSize n, VkBufferUsageFlags usage, VkMemoryPropertyFlags also)
    {
        Buf b;
        b.n = n;
        VkBufferCreateInfo c = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        c.size = n;
        c.usage = usage;
        VK(vkCreateBuffer(dev, &c, nullptr, &b.b));
        VkMemoryRequirements r;
        vkGetBufferMemoryRequirements(dev, b.b, &r);
        VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize = r.size;
        a.memoryTypeIndex = mem_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, also);
        VK(vkAllocateMemory(dev, &a, nullptr, &b.m));
        VK(vkBindBufferMemory(dev, b.b, b.m, 0));
        void *p;
        VK(vkMapMemory(dev, b.m, 0, VK_WHOLE_SIZE, 0, &p));
        b.p = static_cast<u8 *>(p);
        return b;
    }
    void drop(Buf &b)
    {
        vkDestroyBuffer(dev, b.b, nullptr);
        vkFreeMemory(dev, b.m, nullptr);
        b = Buf();
    }
    Img make_image(u32 w, u32 h, VkFormat fmt, VkImageUsageFlags usage, u32 samples)
    {
        Img im;
        VkImageCreateInfo c = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        c.imageType = VK_IMAGE_TYPE_2D;
        c.format = fmt;
        c.extent = {w, h, 1};
        c.mipLevels = c.arrayLayers = 1;
        c.samples = VkSampleCountFlagBits(samples);
        c.tiling = VK_IMAGE_TILING_OPTIMAL;
        c.usage = usage;
        VK(vkCreateImage(dev, &c, nullptr, &im.i));
        return im;
    }
    void view(Img &im, VkFormat fmt)
    {
        VkImageViewCreateInfo v = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = im.i;
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = fmt;
        v.subresourceRange = {VkImageAspectFlags(fmt == VK_FORMAT_D32_SFLOAT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1};
        VK(vkCreateImageView(dev, &v, nullptr, &im.v));
    }
    Img image(u32 w, u32 h, VkFormat fmt, VkImageUsageFlags usage, u32 samples)
    {
        Img im = make_image(w, h, fmt, usage, samples);
        VkMemoryRequirements r;
        vkGetImageMemoryRequirements(dev, im.i, &r);
        VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize = r.size;
        a.memoryTypeIndex = mem_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
        VK(vkAllocateMemory(dev, &a, nullptr, &im.m));
        VK(vkBindImageMemory(dev, im.i, im.m, 0));
        if (usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT))
            view(im, fmt);
        return im;
    }
    void to(VkCommandBuffer cmd, VkImage i, VkImageAspectFlags asp, VkImageLayout a, VkImageLayout b)
    {
        VkImageMemoryBarrier m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        m.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        m.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        m.oldLayout = a;
        m.newLayout = b;
        m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        m.image = i;
        m.subresourceRange = {asp, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
    }

    /* ---- the card ---- */
    /* Everything on the card, once at the start and again after it failed. same: the card it was, by its name (empty: any). 0, or mh2gs_init's code */
    int make(const std::string &same)
    {
        if (volkInitialize() != VK_SUCCESS)
            return -2;
        VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "openmh2";
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ici.pApplicationInfo = &app;
        if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS)
            return -2;
        volkLoadInstanceOnly(inst);
        u32 n = 0;
        vkEnumeratePhysicalDevices(inst, &n, nullptr);
        std::vector<VkPhysicalDevice> all(n);
        vkEnumeratePhysicalDevices(inst, &n, all.data());
        std::vector<VkPhysicalDeviceProperties> of(n);
        std::vector<const char *> names(n);
        for (u32 i = 0; i < n; i++)
        {
            vkGetPhysicalDeviceProperties(all[i], &of[i]);
            names[i] = of[i].deviceName;
        }
        /* the card: the settings' (mh2gs_card.h), else the first of its own with Vulkan 1.3, else the first with it; a release draws on no processor */
        const int asked = set.card.empty() ? -1 : mh2gs_card_find(names.data(), int(n), set.card.c_str());
        if (!set.card.empty() && asked < 0)
            return MH2GS_NO_CARD;
        const char *want = getenv("GRANITE_VULKAN_DEVICE_INDEX");
        int best = -1, rank = 0;
        for (u32 i = 0; i < n; i++)
        {
            const VkPhysicalDeviceProperties &p = of[i];
            if (p.apiVersion < VK_API_VERSION_1_3 || (!same.empty() && same != p.deviceName) || (asked >= 0 && asked != int(i)))
                continue;
            if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
                continue;
            const int r = want && atoi(want) == int(i) ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
            if (r > rank)
            {
                best = int(i);
                rank = r;
            }
        }
        if (best < 0)
            return -3;
        phys = all[size_t(best)];
        vkGetPhysicalDeviceProperties(phys, &props);
        vkGetPhysicalDeviceMemoryProperties(phys, &mem);
        u32 qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &qn, qf.data());
        for (family = 0; family < qn && !(qf[family].queueFlags & VK_QUEUE_GRAPHICS_BIT); family++) {}
        if (family == qn)
            return -3;
        const float prio = 1.0f;
        VkDeviceQueueCreateInfo q = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = family;
        q.queueCount = 1;
        q.pQueuePriorities = &prio;
        VkPhysicalDeviceFeatures can, f10 = {};
        vkGetPhysicalDeviceFeatures(phys, &can);
        if (!can.dualSrcBlend)       /* the blend's factor is the shader's second output */
            return -3;
        f10.dualSrcBlend = VK_TRUE;
        f10.textureCompressionBC = can.textureCompressionBC;
        bc7 = can.textureCompressionBC;
        const char *const te = getenv("MH2HW_TIME");
        const bool count = te && te[0] == '2' && can.pipelineStatisticsQuery && can.occlusionQueryPrecise;
        f10.pipelineStatisticsQuery = f10.occlusionQueryPrecise = count;
        VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        f12.timelineSemaphore = VK_TRUE;
        VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.dynamicRendering = VK_TRUE;
        f13.pNext = &f12;
        VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dci.pNext = &f13;
        dci.pEnabledFeatures = &f10;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &q;
        if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS)
            return -3;
        volkLoadDevice(dev);
        vkGetDeviceQueue(dev, family, 0, &queue);

        const char *e = getenv("MH2HW_SCALE");
        scale = e ? u32(atoi(e)) : set.scale;
        if (scale != 1 && scale != 2 && scale != 4 && scale != 8)
            scale = 1;
        shown = scale;
        if (!e)          /* the samples lie in rows and columns alike: 2 and 4 are drawn at twice the size, 8 and 16 at four times */
            scale = std::max(scale, set.samples >= 8 ? 4u : set.samples >= 2 ? 2u : 1u);
        while (scale > 1 && 640 * scale > props.limits.maxImageDimension2D)
            scale /= 2;
        shown = std::min(shown, scale);
        e = getenv("MH2HW_MSAA");
        msaa = e ? u32(atoi(e)) : 1;
        if ((msaa != 2 && msaa != 4 && msaa != 8) || !(props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts & msaa))
            msaa = 1;
        e = getenv("MH2HW_VIEW");
        const VkPhysicalDeviceLimits &most = props.limits;
        wide_view = !(e && !strcmp(e, "frame")) && 4096 * scale <= std::min(most.maxViewportDimensions[0], most.maxViewportDimensions[1]) && -4096.0f * float(scale) >= most.viewportBoundsRange[0] && 4096.0f * float(scale) <= most.viewportBoundsRange[1];
        e = getenv("MH2HW_STILL");
        stills = !(e && e[0] == '0');
        e = getenv("MH2HW_FILTER");
        filter = e && e[0] == '1';
        e = getenv("MH2HW_MIDCTL");
        no_start = e && !strcmp(e, "start");
        unmoved = e && (!strcmp(e, "own") || !strcmp(e, "keys"));
        keyed = e && !strcmp(e, "keys");
        check_look = e && !strcmp(e, "check") ? 1 : e && !strcmp(e, "list") ? 2 : e && !strcmp(e, "uploads") ? 3 : e && !strcmp(e, "uploadsctl") ? 4 : 0;
        slow_one = e && !strncmp(e, "slow", 4);
        show_cut = e && !strcmp(e, "slowshown");
        if (getenv("MH2GS_MID_WAIT") || (mid && mid->th_sync))
            late_ms = 0;
        e = getenv("MH2HW_FROM");           /* (a test's time) nothing is drawn before this VSync, all is read */
        draw_from = e ? strtoull(e, nullptr, 10) : 0;
        e = getenv("MH2HW_THREADS");
        crews = e && e[0] ? size_t(atoi(e)) : std::max<size_t>(1, std::min<size_t>(MH2GS_MAX_MIDS, std::thread::hardware_concurrency() / 4));
        e = getenv("MH2HW_SAVE");
        save = e && e[0] ? u32(atoi(e)) : ~0u;
        e = getenv("MH2HW_BIAS");
        bias = e && e[0] ? float(atof(e)) : props.vendorID == 0x10DE ? 0.5625f : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 0.0f : 0.5f;

        make_fixed();
        make_cache();
        make_pictures();
        d->runs = (save & 32) != 0;
        d->keeps = mid && mid->alt_on;
        d->sums = check_look != 0;
        if (mid && msaa > 1)
        {
            log("our own renderer: no in-between frames with the card's anti-aliasing");
            mid.reset();
        }
        for (u32 i = 0; i < (mid ? ALL_SLOTS : SLOTS); i++)
        {
            Slot &s = slot[i];
            VkCommandPoolCreateInfo cp = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            cp.queueFamilyIndex = family;
            VK(vkCreateCommandPool(dev, &cp, nullptr, &s.pool));
            VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ca.commandPool = s.pool;
            ca.commandBufferCount = 1;
            VK(vkAllocateCommandBuffers(dev, &ca, &s.cmd));
            const u32 part = i < SLOTS ? 1 : 2;      /* an in-between picture that does not fit gets larger ones (hand_out) */
            s.vtx = buffer((12u << 20) / part, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            s.idx = buffer((8u << 20) / part, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            s.spr = buffer((2u << 20) / part, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (i < SLOTS)
                s.stage = buffer(4u << 20, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0);
        }
        rdbuf = buffer(VkDeviceSize(FW) * FH * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        e = getenv("MH2HW_TIME");
        s_laps.on = e && e[0] && e[0] != '0';
        if (count)
        {
            VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qp.queryType = VK_QUERY_TYPE_OCCLUSION;
            qp.queryCount = ALL_SLOTS * PER_SLOT;
            VK(vkCreateQueryPool(dev, &qp, nullptr, &passed));
            qp.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
            qp.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
            VK(vkCreateQueryPool(dev, &qp, nullptr, &shaded));
        }
        if (e && e[0] == '1' && qf[family].timestampValidBits)
        {
            VkQueryPoolCreateInfo qp = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qp.queryType = VK_QUERY_TYPE_TIMESTAMP;
            qp.queryCount = ALL_SLOTS * 4;
            VK(vkCreateQueryPool(dev, &qp, nullptr, &times));
        }
        open_slot();
        choose_sum();
        start_pictures(slot[si].cmd);
        submit();
        make_first();
        open_slot();
        d->restart();
        d->step();
        if (mid)
            mid->next(*d);
        return 0;
    }
    /* The start. 0, or mh2gs_init's code */
    int init(const mh2gs_config &cfg, u32 vram_mb)
    {
        set.log_fn = cfg.log;
        set.log_user = cfg.user;
        set.cache = cfg.pipeline_cache_path ? cfg.pipeline_cache_path : "";
        set.scale = cfg.high_resolution_scanout == 4 ? 4 : cfg.high_resolution_scanout ? 2 : 1;
        set.samples = cfg.super_sampling;
        set.vram_mb = vram_mb;
        set.card = cfg.card ? cfg.card : "";
        d.reset(new Decoder(vram_mb));
        s_log_fn = cfg.log;
        s_log_user = cfg.user;
        if (cfg.interpolate == MH2GS_INTERP_ON)
        {
            mid.reset(new Mids);
            if (const char *const c = getenv("MH2HW_CALM"))
                mid->calm_after = unsigned(atoi(c));
            pass_setup(mid.get(), &cfg);
        }
        s_door.mid = mid.get();
        if (cfg.texture_dump_dir && cfg.texture_dump_dir[0])
            dump.reset(new mh2hw_packs::Dump(cfg.texture_dump_dir, cfg.texture_dump_limit));
        if (cfg.texture_pack_count)
        {
            packs.reset(new mh2hw_packs::Packs);
            for (u32 i = 0; i < cfg.texture_pack_count; i++)
                packs->opt.pack_dirs.push_back(cfg.texture_pack_dirs[i] ? cfg.texture_pack_dirs[i] : "");
            packs->opt.cache_mb = cfg.texture_cache_mb ? cfg.texture_cache_mb : 1024;
            packs->opt.threads = cfg.texture_threads;
            packs->opt.preload = !cfg.texture_no_preload;
            packs->opt.progress = cfg.texture_progress;
            packs->opt.progress_user = packs->opt.log_user = cfg.user;
            packs->opt.log = cfg.log;
            if (!packs->open())
                packs.reset();
        }
        adopt();
        set_fault(getenv("MH2HW_FAULT"));
        if (const int r = make(std::string()))
            return r;
        log("our own renderer: %s, %ux, drawn at %ux%s%s", props.deviceName, shown, scale, msaa > 1 ? ", the card's anti-aliasing" : "", vram_mb > 4 ? ", graphics memory for the content core" : "");
        log("our own renderer: %zu shader pipelines made before the first picture in %.0f ms", n_first, first_ms);
        if (mid)
            log("our own renderer makes the in-between frames%s", mid->alt_on ? ", with the core's second pass" : "");
        return 0;
    }

    /* ---- a card that fails ---- */
    /* The decoder is this one's. What it asks for in the middle of a packet never fails through it: a packet half read would be read wrongly ever after. */
    void adopt()
    {
        d->user = this;
        if (packs || dump)
            d->on_fresh = [](void *u, const Decoder::Fresh &n) {
                Ren *r = static_cast<Ren *>(u);
                const mh2hw_packs::Name name = mh2hw_packs::name_of(n.psm, n.w, n.h, *n.raw, n.texa, n.palette, n.colours);
                if (r->dump)
                    r->dump->add(name.exact, n.w, n.h, n.texels);
                if (!r->packs)
                    return false;
                if (r->tex_file.size() <= n.id)
                    r->tex_file.resize(n.id + 1, nullptr);
                r->tex_file[n.id] = r->packs->file_for(name.exact, name.base);
                return r->tex_file[n.id] != nullptr;
            };
        d->on_full = [](void *u) {
            Ren *r = static_cast<Ren *>(u);
            if (r->life == FINE)
                try { r->flush(); return; }
                catch (const Fail &f) { r->fail(f); }
                catch (const std::exception &e) { r->fail(Fail{e.what(), 0}); }
            r->d->restart();
        };
        d->on_read = [](void *u, const Decoder::ReadReq &q) {
            Ren *r = static_cast<Ren *>(u);
            try { r->read_start(q); }
            catch (const Fail &f) { r->fail(f); }
            catch (const std::exception &e) { r->fail(Fail{e.what(), 0}); }
        };
    }
    /* From here on nothing is asked of the card. The stream is decoded into memory of our own: the textures and the registers stay the game's, the draws are dropped. */
    void fail(const Fail &f)
    {
        if (life != FINE)
            return;
        life = AWAY;
        if (mid)
            mid->forget();
        answers = f.v != long(VK_TIMEOUT);
        failed_at = now_ms();
        next_try = 0;
        log("our own renderer stopped at VSync %llu: %s (%ld)%s", (unsigned long long)n_vsync, f.what, f.v, f.v == long(VK_ERROR_DEVICE_LOST) ? ": DEVICE LOST" : "");
        blind();
    }
    void blind()
    {
        blind_v.resize(size_t(d->cap_v = 1u << 16) * sizeof(Vtx));
        blind_i.resize(size_t(d->cap_i = 1u << 18) * 4);
        blind_s.resize(size_t(d->cap_s = 1u << 14) * sizeof(Spr));
        d->vb = reinterpret_cast<Vtx *>(blind_v.data());
        d->ib = reinterpret_cast<u32 *>(blind_i.data());
        d->sb = reinterpret_cast<Spr *>(blind_s.data());
        d->no_textures = true;
        d->restart();
    }
    /* what a session was goes on with the card's next life */
    void follow(Ren &o)
    {
        set = o.set;
        d = std::move(o.d);
        mid = std::move(o.mid);
        adopt();
        fault = o.fault; fault_n = o.fault_n; fault_size = o.fault_size;
        memcpy(nudge, o.nudge, sizeof(nudge));
        memcpy(told, o.told, sizeof(told));
        rb_count = o.rb_count;
        n_vsync = o.n_vsync; n_pic = o.n_pic; n_scan = o.n_scan; n_flush = o.n_flush; n_draw = o.n_draw; n_reads = o.n_reads; n_forgot = o.n_forgot;
        ms_draw = o.ms_draw; ms_wait = o.ms_wait; ms_draw_worst = o.ms_draw_worst;
        ms_card = o.ms_card; ms_card_worst = o.ms_card_worst; n_timed = o.n_timed; ms_scan = o.ms_scan; ms_scan_worst = o.ms_scan_worst; n_scan_timed = o.n_scan_timed; n_clamp = o.n_clamp;
        pipe_ms = o.pipe_ms; pipe_worst = o.pipe_worst;
        n_under = o.n_under; n_still = o.n_still;
        back_at = o.back_at;
        failed_at = o.failed_at;
        rd = std::move(o.rd);
        rd_at = o.rd_at;
    }
    void drop(Img &i)
    {
        vkDestroyImageView(dev, i.v, nullptr);
        vkDestroyImage(dev, i.i, nullptr);
        vkFreeMemory(dev, i.m, nullptr);
        i = Img();
    }
    /* All that make() made, in whatever state it was left. The card has finished, or it is lost. */
    void unmake()
    {
        if (dev && answers)
        {
            vkDeviceWaitIdle(dev);
            for (auto &p : pipes)
                vkDestroyPipeline(dev, p.second, nullptr);
            vkDestroyPipeline(dev, clamp_pipe[0], nullptr);
            vkDestroyPipeline(dev, clamp_pipe[1], nullptr);
            vkDestroyPipeline(dev, scan_pipe, nullptr);
            vkDestroyPipeline(dev, sharp_pipe, nullptr);
            vkDestroyPipeline(dev, still_pipe, nullptr);
            for (Tex &t : texs)
            {
                vkDestroyImageView(dev, t.img.v, nullptr);
                vkDestroyImage(dev, t.img.i, nullptr);
            }
            for (Block &b : tex_blocks)
                vkFreeMemory(dev, b.m, nullptr);
            for (VkDescriptorPool p : pools)
                vkDestroyDescriptorPool(dev, p, nullptr);
            vkDestroyDescriptorPool(dev, fixed_pool, nullptr);
            for (Img *i : {&color[0], &color[1], &color_ms, &depth, &shot, &one, &half[0], &half[1], &table, &under, &still, &mcolor, &mdepth, &scolor, &sdepth})
                drop(*i);
            for (Slot &s : slot)
            {
                for (Buf *b : {&s.vtx, &s.idx, &s.spr, &s.stage})
                    drop(*b);
                vkDestroyCommandPool(dev, s.pool, nullptr);
            }
            for (Read &r : rb)
                drop(r.b);
            drop(rdbuf);
            for (VkQueryPool q : {times, shaded, passed})
                vkDestroyQueryPool(dev, q, nullptr);
            for (VkShaderModule m : mods)
                vkDestroyShaderModule(dev, m, nullptr);
            for (VkPipelineLayout l : {layout, scan_layout, clamp_layout})
                vkDestroyPipelineLayout(dev, l, nullptr);
            vkDestroyDescriptorSetLayout(dev, dsl, nullptr);
            for (VkSampler x : samp)
                vkDestroySampler(dev, x, nullptr);
            vkDestroyPipelineCache(dev, pcache, nullptr);
            vkDestroySemaphore(dev, done, nullptr);
            vkDestroyDevice(dev, nullptr);
        }
        if (inst && answers)
            vkDestroyInstance(inst, nullptr);
        dev = VK_NULL_HANDLE;
        inst = VK_NULL_HANDLE;
    }

    /* The compare tool's: everything drawn a hair aside, nudge:U:V:X:Y:Z, the texture's coordinate by sixteenths of a texel, the corners by pixels, the depth by its own
     * steps. It stands beside a planted fault, and goes with it (no spec). */
    float nudge[5] = {};

    void set_fault(const char *e)
    {
        (void)e;
    }

    void make_fixed()
    {
        for (int i = 0; i < 2; i++)
        {
            VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sci.magFilter = sci.minFilter = i ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            VK(vkCreateSampler(dev, &sci, nullptr, &samp[i]));
        }
        VkDescriptorSetLayoutBinding b[2] = {};
        for (u32 i = 0; i < 2; i++)
        {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            b[i].pImmutableSamplers = &samp[i];
        }
        VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 2;
        dl.pBindings = b;
        VK(vkCreateDescriptorSetLayout(dev, &dl, nullptr, &dsl));
        VkPushConstantRange pr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 64};
        VkPipelineLayoutCreateInfo pl = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        const VkDescriptorSetLayout two[2] = {dsl, dsl};     /* a texture, and the blend's table */
        pl.setLayoutCount = 2;
        pl.pSetLayouts = two;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &pr;
        VK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        pl.setLayoutCount = 1;
        pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 24};
        VK(vkCreatePipelineLayout(dev, &pl, nullptr, &scan_layout));
        pl.setLayoutCount = 0;
        pr = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16};
        VK(vkCreatePipelineLayout(dev, &pl, nullptr, &clamp_layout));
        const struct { const u32 *p; size_t n; } src[MODS] = {{spv_tri_vert, sizeof(spv_tri_vert)}, {spv_spr_vert, sizeof(spv_spr_vert)}, {spv_gs_frag, sizeof(spv_gs_frag)},
            {spv_scan_vert, sizeof(spv_scan_vert)}, {spv_scan_frag, sizeof(spv_scan_frag)}, {spv_probe_frag, sizeof(spv_probe_frag)}, {spv_clamp_frag, sizeof(spv_clamp_frag)}, {spv_gs_one_frag, sizeof(spv_gs_one_frag)}, {spv_hang_frag, sizeof(spv_hang_frag)}, {spv_sharp_frag, sizeof(spv_sharp_frag)}};
        for (int i = 0; i < MODS; i++)
        {
            VkShaderModuleCreateInfo m = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            m.codeSize = src[i].n;
            m.pCode = src[i].p;
            VK(vkCreateShaderModule(dev, &m, nullptr, &mods[i]));
        }
        VkSemaphoreTypeCreateInfo st = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
        st.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo sc = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        sc.pNext = &st;
        VK(vkCreateSemaphore(dev, &sc, nullptr, &done));
    }

    /* The compiled shaders of the sessions before, a file for each card beside today's renderer's: the head, the pipelines by their keys (pipeline), then the driver's own block.
     * The whole is held against its sum, since a driver may trust its block blindly. */
    struct CacheHead { char magic[8]; u64 sum; u32 keys, bytes; };
    static u64 sum_of(const u8 *p, size_t n)
    {
        u64 h = 1469598103934665603ull;
        while (n--)
            h = (h ^ *p++) * 1099511628211ull;
        return h;
    }
    void make_cache()
    {
        std::vector<u8> old;
        const u8 *blob = nullptr;
        size_t blob_n = 0;
        if (!set.cache.empty())
        {
            char card[40];
            snprintf(card, sizeof(card), ".own-%04x-%04x", props.vendorID & 0xFFFF, props.deviceID & 0xFFFF);
            pcache_path = set.cache + card;
            if (FILE *f = fopen_utf8(pcache_path, "rb"))
            {
                std::vector<u8> buf(1 << 16);
                for (size_t k; (k = fread(buf.data(), 1, buf.size(), f)) > 0;)
                    old.insert(old.end(), buf.begin(), buf.begin() + long(k));
                fclose(f);
            }
            CacheHead h;
            if (old.size() >= sizeof(h))
            {
                memcpy(&h, old.data(), sizeof(h));
                if (!memcmp(h.magic, "MH2HWPC1", 8) && h.keys <= PIPE_KEYS && old.size() == sizeof(h) + size_t(h.keys) * 4 + h.bytes && h.sum == sum_of(old.data() + 16, old.size() - 16))
                {
                    pcache_keys.resize(h.keys);
                    memcpy(pcache_keys.data(), old.data() + sizeof(h), size_t(h.keys) * 4);
                    blob = old.data() + sizeof(h) + size_t(h.keys) * 4;
                    blob_n = h.bytes;
                }
                else
                    log("our own renderer: the file of compiled shaders is damaged or of another version: made again");
            }
        }
        VkPipelineCacheCreateInfo pc = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        pc.initialDataSize = blob_n;
        pc.pInitialData = blob;
        if (vkCreatePipelineCache(dev, &pc, nullptr, &pcache) != VK_SUCCESS)
        {
            pc.initialDataSize = 0;
            VK(vkCreatePipelineCache(dev, &pc, nullptr, &pcache));
        }
        pcache_written = blob_n ? pcache_keys.size() : 0;
    }
#ifdef _WIN32
    static std::wstring wide(const std::string &p)
    {
        std::wstring w(p.size() + 1, L'\0');
        size_t n = 0;
        for (size_t i = 0; i < p.size();)   /* UTF-8 to UTF-16 */
        {
            u32 c = u8(p[i++]);
            const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            c &= more == 3 ? 7 : more == 2 ? 15 : more == 1 ? 31 : 127;
            for (int k = 0; k < more && i < p.size(); k++)
                c = c << 6 | (u8(p[i++]) & 63);
            if (c >= 0x10000)
            {
                w[n++] = wchar_t(0xD800 + ((c - 0x10000) >> 10));
                w[n++] = wchar_t(0xDC00 + ((c - 0x10000) & 0x3FF));
            }
            else
                w[n++] = wchar_t(c);
        }
        w.resize(n);
        return w;
    }
#endif
    /* TO is replaced when it is there */
    static bool rename_utf8(const std::string &from, const std::string &to_)
    {
#ifdef _WIN32
        _wremove(wide(to_).c_str());
        return !_wrename(wide(from).c_str(), wide(to_).c_str());
#else
        return !rename(from.c_str(), to_.c_str());
#endif
    }
    static FILE *fopen_utf8(const std::string &p, const char *mode)
    {
#ifdef _WIN32
        return _wfopen(wide(p).c_str(), std::wstring(mode, mode + strlen(mode)).c_str());
#else
        return fopen(p.c_str(), mode);
#endif
    }
    void keep_cache()
    {
        if (pcache_path.empty() || pcache_written == pipes.size())
            return;
        size_t n = 0;
        if (vkGetPipelineCacheData(dev, pcache, &n, nullptr) != VK_SUCCESS || !n)
            return;
        CacheHead h = {{'M', 'H', '2', 'H', 'W', 'P', 'C', '1'}, 0, u32(pipes.size()), u32(n)};
        std::vector<u8> b(sizeof(h) + pipes.size() * 4 + n);
        u8 *p = b.data() + sizeof(h);
        for (const auto &x : pipes)
        {
            memcpy(p, &x.first, 4);
            p += 4;
        }
        if (vkGetPipelineCacheData(dev, pcache, &n, p) != VK_SUCCESS || n != h.bytes)
            return;
        memcpy(b.data(), &h, sizeof(h));
        h.sum = sum_of(b.data() + 16, b.size() - 16);
        memcpy(b.data(), &h, sizeof(h));
        /* under another name first: a session that ends in the middle leaves the old file */
        const std::string t = pcache_path + ".new";
        FILE *f = fopen_utf8(t, "wb");
        if (!f)
            return;
        const bool ok = fwrite(b.data(), 1, b.size(), f) == b.size();
        if (fclose(f) || !ok || !rename_utf8(t, pcache_path))
            return;
        pcache_written = pipes.size();
    }

    /* The pipelines the game is known to use (mh2hw_first.hpp) and those the sessions before used, made before the first picture: one made while a picture waits for it is
     * a hitch of 15 to 30 ms on a card that has not seen it. */
    void make_first()
    {
        const double t = now_ms();
        for (const u32 k : first_keys)
            pipeline(state_of(k));
        for (const u32 k : pcache_keys)
            if (k < PIPE_KEYS)
                pipeline(state_of(k));
        make_clamp(0);
        make_clamp(1);
        make_scan();
        n_first = pipes.size() + 4;
        first_ms = now_ms() - t;
        keep_cache();
    }

    void make_shot()
    {
        const bool fits = set.fit_w && std::max(set.fit_w, set.fit_h) <= props.limits.maxImageDimension2D && (set.fit_a != 0 || u64(set.fit_w) * set.fit_h < u64(640 * shown) * (FH * shown));
        shot_w = fits ? set.fit_w : 640 * shown;
        shot_h = fits ? set.fit_h : FH * shown;
        fitted = fits;
        shot = image(shot_w, shot_h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1);
    }
    /* The finished pictures have another size from now on. Those given out before keep theirs (Read). */
    void fit(u32 w, u32 h, float a)
    {
        if (w == set.fit_w && h == set.fit_h && a == set.fit_a)
            return;
        set.fit_w = w;
        set.fit_h = h;
        set.fit_a = a;
        last_shown = -1;
        if (life != FINE)
            return;
        wait(serial);
        vkDestroyImageView(dev, shot.v, nullptr);
        vkDestroyImage(dev, shot.i, nullptr);
        vkFreeMemory(dev, shot.m, nullptr);
        shot = Img();
        make_shot();
    }
    /* the memory for a finished picture's copy */
    void room_for(Read &r)
    {
        const VkDeviceSize need = VkDeviceSize(shot_w) * shot_h * 4;
        if (r.b.b && r.b.n < need)
            drop(r.b);
        if (!r.b.b)
            r.b = buffer(need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        r.w = shot_w;
        r.h = shot_h;
    }

    void make_pictures()
    {
        const VkImageUsageFlags cu = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        const VkFormat f = VK_FORMAT_R8G8B8A8_UNORM;
        for (Img &c : color)
            c = image(FW * scale, FH * scale, FRAME, cu, 1);
        if (msaa > 1)
            color_ms = image(FW * scale, FH * scale, FRAME, cu, msaa);
        table = image(BlendTable::W, BlendTable::H, FRAME, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
        view(table, FRAME);
        depth = image(FW * scale, FH * scale, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (mid ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0),
            msaa);
        make_shot();
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12};
        VkDescriptorPoolCreateInfo pc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets = 6;
        pc.poolSizeCount = 1;
        pc.pPoolSizes = &ps;
        VK(vkCreateDescriptorPool(dev, &pc, nullptr, &fixed_pool));
        for (int i = 0; i < 2; i++)
            frame_set[i] = tex_set(fixed_pool, color[i].v);
        table_set = tex_set(fixed_pool, table.v);
        one = image(FW, FH, FRAME, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
        for (u32 k = 0; k < 2 && 2u << k < scale; k++)
            half[k] = image(FW * (2u << k), FH * (2u << k), FRAME, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
        if (mid)
        {
            mcolor = image(FW * scale, FH * scale, FRAME, cu, 1);
            mdepth = image(FW * scale, FH * scale, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
            mid_set = tex_set(fixed_pool, mcolor.v);
        }
    }
    /* the pictures start black, the depth at its lowest */
    void start_pictures(VkCommandBuffer cmd)
    {
        const VkClearColorValue black = {{1.0f, 1.0f, 1.0f, 0.0f}};
        const VkClearDepthStencilValue low = {0.0f, 0};
        const VkImageSubresourceRange cr = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, dr = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        VkImage c[4] = {color[0].i, color[1].i, color_ms.i, mcolor.i};
        for (VkImage i : c)
            if (i)
            {
                to(cmd, i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                vkCmdClearColorImage(cmd, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &cr);
                to(cmd, i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            }
        for (VkImage z : {depth.i, mdepth.i})
            if (z)
            {
                to(cmd, z, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                vkCmdClearDepthStencilImage(cmd, z, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &low, 1, &dr);
                to(cmd, z, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
            }
    }

    /* ---- submissions ---- */
    /* Never without an end: a driver whose card is lost may say nothing. Windows starts a card again that has not answered for two seconds; ours is given up after ten (a
     * processor that plays the card has a minute). */
    void wait(u64 to_serial)
    {
        if (!to_serial || finished() >= to_serial)
            return;
        const double t = now_ms();
        VkSemaphoreWaitInfo w = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
        w.semaphoreCount = 1;
        w.pSemaphores = &done;
        w.pValues = &to_serial;
        const int most = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? 60 : 10;
        for (int s = 0;; s++)           /* by the second: a laptop that slept meanwhile uses up one of them, not all */
        {
            const VkResult r = vkWaitSemaphores(dev, &w, 1000000000ull);
            if (r == VK_SUCCESS)
                break;
            if (r != VK_TIMEOUT)
                throw Fail{"vkWaitSemaphores", long(r)};
            finished();                 /* throws when the card is lost */
            if (s + 1 >= most)
                throw Fail{"the card does not answer", long(VK_TIMEOUT)};
        }
        finished();
        ms_wait += now_ms() - t;
    }
    u64 finished()
    {
        u64 v = 0;
        VK(vkGetSemaphoreCounterValue(dev, done, &v));
        if (v > serial)                 /* a lost card's */
            throw Fail{"the card's count", long(VK_ERROR_DEVICE_LOST)};
        return v;
    }
    /* the next slot, its buffers the decoder's from now on */
    void open_slot() { open_at((si + 1) % SLOTS, *d); }
    void open_at(u32 at, Decoder &dc)
    {
        si = at;
        Slot &s = slot[si];
        wait(s.serial);
        if (s.timed)
        {
            u64 t[2] = {};
            if (vkGetQueryPoolResults(dev, times, si * 4, 2, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            {
                const double ms = double(t[1] - t[0]) * props.limits.timestampPeriod * 1e-6;
                (si < SLOTS ? ms_card : ms_mid) += ms;
                (si < SLOTS ? ms_card_worst : ms_mid_worst) = std::max(si < SLOTS ? ms_card_worst : ms_mid_worst, ms);
                (si < SLOTS ? n_timed : n_mid_timed)++;
            }
            s.timed = false;
        }
        if (s.scanned)
        {
            u64 t[2] = {};
            if (vkGetQueryPoolResults(dev, times, si * 4 + 2, 2, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
            {
                const double ms = double(t[1] - t[0]) * props.limits.timestampPeriod * 1e-6;
                ms_scan += ms;
                ms_scan_worst = std::max(ms_scan_worst, ms);
                n_scan_timed++;
            }
            s.scanned = false;
        }
        count_kinds(si);
        VK(vkResetCommandPool(dev, s.pool, 0));
        VkCommandBufferBeginInfo b = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK(vkBeginCommandBuffer(s.cmd, &b));
        into(s, dc);
        open = true;
    }
    static void into(const Slot &s, Decoder &dc)
    {
        dc.vb = reinterpret_cast<Vtx *>(s.vtx.p);
        dc.ib = reinterpret_cast<u32 *>(s.idx.p);
        dc.sb = reinterpret_cast<Spr *>(s.spr.p);
        dc.cap_v = u32(s.vtx.n / sizeof(Vtx));
        dc.cap_i = u32(s.idx.n / 4);
        dc.cap_s = u32(s.spr.n / sizeof(Spr));
    }
    /* what a slot's queries say of its draws, by kind */
    void count_kinds(u32 i)
    {
        const u32 n = u32(asked[i].size());
        if (!n)
            return;
        std::vector<u64> a(n), b(n);
        VK(vkGetQueryPoolResults(dev, shaded, i * PER_SLOT, n, n * 8, a.data(), 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        VK(vkGetQueryPoolResults(dev, passed, i * PER_SLOT, n, n * 8, b.data(), 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        for (u32 k = 0; k < n; k++)
        {
            Kind &x = kinds[asked[i][k]];
            x.draws++;
            x.shaded += a[k];
            x.passed += b[k];
        }
        asked[i].clear();
    }
    std::string kind_name(const Draw &w) const
    {
        static const char *const bl[] = {"opaque", "over", "add", "revsub", "src", "sub", "read"}, *const at[] = {"-", "a>", "a!=", "a>="}, *const zt[] = {"never", "always", "z>=", "z>"};
        u32 lo, hi;
        d->alpha_range(w, lo, hi);
        char b[160];
        snprintf(b, sizeof(b), "%-6s alpha %-7s %-6s test %-3s depth %-6s%s%s%s", bl[w.st.blend], w.st.cfix ? "fixed" : lo > 128 ? "ALL>128" : hi > 128 ? "SOME>128" : lo == 128 ? "whole" : hi == 0 ? "none" : "parts",
                 w.st.sprite ? "sprite" : "tri", at[w.st.atst], zt[w.st.ztst], w.st.zwrite ? " written" : "", w.st.tex ? "" : " no-texture", w.st.cwrite ? "" : " no-colour");
        std::string t = b;
        if (!w.st.tex)
        {
            snprintf(b, sizeof(b), " [%u..%u] aref %u prims %u", lo, hi, w.st.aref, w.count / (w.st.sprite ? 1 : 3));
            t += b;
        }
        return t;
    }
    void ask(VkCommandBuffer cmd, const std::string &kind, bool end)
    {
        if (!passed || asked[si].size() + !end > PER_SLOT)
            return;
        if (!end)
            asked[si].push_back(kind);
        const u32 q = si * PER_SLOT + u32(asked[si].size()) - 1;
        if (end)
        {
            vkCmdEndQuery(cmd, passed, q);
            vkCmdEndQuery(cmd, shaded, q);
        }
        else
        {
            vkCmdBeginQuery(cmd, shaded, q, 0);
            vkCmdBeginQuery(cmd, passed, q, VK_QUERY_CONTROL_PRECISE_BIT);
        }
    }
    void submit()
    {
        Slot &s = slot[si];
        VK(vkEndCommandBuffer(s.cmd));
        s.serial = ++serial;
        VkTimelineSemaphoreSubmitInfo ts = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
        ts.signalSemaphoreValueCount = 1;
        ts.pSignalSemaphoreValues = &s.serial;
        VkSubmitInfo sub = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        sub.pNext = &ts;
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &s.cmd;
        sub.signalSemaphoreCount = 1;
        sub.pSignalSemaphores = &done;
        VK(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
        open = false;
    }
    /* what is decoded goes into the open slot's commands; true when there was anything */
    bool record()
    {
        if (!d->drew && d->new_tex.empty() && tex_waits.empty())
            return false;
        const double t = now_ms();
        take_textures(slot[si]);
        if (d->drew)
        {
            now = d.get();
            if (mid && mid->active)
                look_start();
            draws(slot[si]);
            n_draw += d->draws.size();
        }
        const double ms = now_ms() - t;
        ms_draw += ms;
        ms_draw_worst = std::max(ms_draw_worst, ms);
        return true;
    }
    /* everything decoded so far is given to the card, and the decoder goes on in new buffers */
    void flush()
    {
        if (record())
        {
            n_flush++;
            submit();
            open_slot();
            d->restart();
        }
    }

    /* ---- textures ---- */
    void forget_textures()
    {
        wait(serial);
        for (Tex &t : texs)
        {
            vkDestroyImageView(dev, t.img.v, nullptr);
            vkDestroyImage(dev, t.img.i, nullptr);
        }
        texs.clear();
        for (Img &i : tex_old)
        {
            vkDestroyImageView(dev, i.v, nullptr);
            vkDestroyImage(dev, i.i, nullptr);
        }
        tex_old.clear();
        tex_waits.clear();
        tex_file.clear();
        for (Block &b : tex_blocks)
            vkFreeMemory(dev, b.m, nullptr);
        tex_blocks.clear();
        tex_bytes = 0;
        for (VkDescriptorPool p : pools)
            vkDestroyDescriptorPool(dev, p, nullptr);
        pools.clear();
        pool_left = 0;
        d->forget_textures();
        n_forgot++;
    }
    VkDescriptorSet tex_set(VkDescriptorPool pool, VkImageView v)
    {
        VkDescriptorSetAllocateInfo da = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool = pool;
        da.descriptorSetCount = 1;
        da.pSetLayouts = &dsl;
        VkDescriptorSet set;
        VK(vkAllocateDescriptorSets(dev, &da, &set));
        const VkDescriptorImageInfo ii = {VK_NULL_HANDLE, v, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[2] = {};
        for (u32 i = 0; i < 2; i++)
        {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = set;
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[i].pImageInfo = &ii;
        }
        vkUpdateDescriptorSets(dev, 2, w, 0, nullptr);
        return set;
    }
    /* One image for the card: the texture's number, where its bytes lie in the slot's stage, the pack's file they are from (null: the game's own), and whether it is the frame kept (`still`). */
    struct NewImg { u32 id; VkDeviceSize at; u32 w, h; VkFormat f; mh2hw_packs::PackFile *file; bool kept; };
    /* the pack's file for this texture as an image, when it is read and fits; else null, and `later` says that it is not read yet */
    bool from_pack(u32 id, NewImg &n, bool &later)
    {
        mh2hw_packs::PackFile *const file = packs && id < tex_file.size() ? tex_file[id] : nullptr;
        later = false;
        if (!file)
            return false;
        const int st = file->state.load(std::memory_order_acquire);
        const TexInfo &t = d->texs[id];
        later = st == mh2hw_packs::LOADING || st == mh2hw_packs::UNLOADED;
        if (st == mh2hw_packs::UNLOADED)
            packs->want(file);
        if (later || !packs->fits(file, t.w, t.h, props.limits.maxImageDimension2D, bc7))
            return false;
        n = {id, 0, file->w, file->h, file->bc7 ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM, file, false};
        return true;
    }
    void take_textures(Slot &s)
    {
        std::vector<NewImg> imgs;
        VkDeviceSize need = d->new_texels.size() * 4;
        const auto add = [&](NewImg n) {
            n.at = (need + 15) / 16 * 16;
            need = n.at + n.file->rgba.size();
            imgs.push_back(n);
        };
        for (size_t k = 0; k < tex_waits.size();)       /* files read since: they take the game's own texture's place */
        {
            NewImg n;
            bool later;
            const u32 id = tex_waits[k];
            if (id < texs.size() && from_pack(id, n, later))
                add(n);
            else if (later || id >= texs.size())
            {
                k++;
                continue;
            }
            tex_waits.erase(tex_waits.begin() + long(k));
        }
        if (d->new_tex.empty() && imgs.empty())
            return;
        for (const Decoder::NewTex &x : d->new_tex)
        {
            NewImg n;
            bool later;
            if (from_pack(x.id, n, later))
                add(n);
            else
            {
                const TexInfo &t = d->texs[x.id];
                const bool kept = is_still(t, &d->new_texels[x.at]) && t.h * scale <= props.limits.maxImageDimension2D;
                const u32 by = kept ? scale : 1;
                imgs.push_back({x.id, x.at * 4, t.w * by, t.h * by, VK_FORMAT_R8G8B8A8_UNORM, nullptr, kept});
            }
            if (later)
                tex_waits.push_back(x.id);
        }
        if (need > s.stage.n)   /* this slot's own, and the card is done with the slot (open_slot) */
        {
            drop(s.stage);
            s.stage = buffer(need * 3 / 2, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0);
        }
        if (!d->new_texels.empty())
            memcpy(s.stage.p, d->new_texels.data(), d->new_texels.size() * 4);
        std::vector<VkImageMemoryBarrier> bar(imgs.size());
        for (size_t k = 0; k < imgs.size(); k++)
        {
            const NewImg &t = imgs[k];
            Tex x;
            if (t.file)
            {
                memcpy(static_cast<u8 *>(s.stage.p) + t.at, t.file->rgba.data(), t.file->rgba.size());
                x.whole = float(d->texs[t.id].w) / float(t.w);
                n_replaced++;
                x.usual = t.file->bc7;       /* a PNG's was brought to the GS's when it was read */
            }
            if (t.kept)
                x.whole = 1.0f / float(scale);
            x.img = make_image(t.w, t.h, t.f, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (t.kept ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0), 1);
            VkMemoryRequirements r;
            vkGetImageMemoryRequirements(dev, x.img.i, &r);
            const u32 type = mem_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
            VkDeviceSize at = 0;
            if (!tex_blocks.empty())
                at = (tex_blocks.back().used + r.alignment - 1) / r.alignment * r.alignment;
            if (tex_blocks.empty() || at + r.size > tex_blocks.back().size || tex_blocks.back().type != type)
            {
                VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                a.allocationSize = std::max<VkDeviceSize>(16u << 20, r.size);
                a.memoryTypeIndex = type;
                Block b = {VK_NULL_HANDLE, 0, a.allocationSize, type};
                VK(vkAllocateMemory(dev, &a, nullptr, &b.m));
                tex_blocks.push_back(b);
                tex_bytes += a.allocationSize;
                at = 0;
            }
            VK(vkBindImageMemory(dev, x.img.i, tex_blocks.back().m, at));
            tex_blocks.back().used = at + r.size;
            view(x.img, t.f);
            if (!pool_left)
            {
                const VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1024};
                VkDescriptorPoolCreateInfo pc = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
                pc.maxSets = 512;
                pc.poolSizeCount = 1;
                pc.pPoolSizes = &ps;
                VkDescriptorPool p;
                VK(vkCreateDescriptorPool(dev, &pc, nullptr, &p));
                pools.push_back(p);
                pool_left = 512;
            }
            pool_left--;
            x.set = tex_set(pools.back(), x.img.v);
            if (texs.size() <= t.id)
                texs.resize(t.id + 1);
            if (texs[t.id].img.i)
                tex_old.push_back(texs[t.id].img);      /* a picture before this one may still be drawn with it */
            texs[t.id] = x;
            VkImageMemoryBarrier &m = bar[k];
            m = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            m.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            m.image = x.img.i;
            m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, u32(bar.size()), bar.data());
        for (size_t k = 0; k < imgs.size(); k++)
        {
            const NewImg &t = imgs[k];
            VkBufferImageCopy c = {};
            c.bufferOffset = t.at;
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            c.imageExtent = {t.w, t.h, 1};
            if (t.kept)                             /* its alpha; its colours below */
            {
                const VkClearColorValue a = {{0, 0, 0, float(d->new_texels[size_t(t.at / 4)] >> 24) / 255}};
                const VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(s.cmd, texs[t.id].img.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &a, 1, &all);
            }
            else
                vkCmdCopyBufferToImage(s.cmd, s.stage.b, texs[t.id].img.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            bar[k].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            bar[k].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            bar[k].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            bar[k].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, u32(bar.size()), bar.data());
        for (const NewImg &t : imgs)
            if (t.kept)
                put_still(s.cmd, texs[t.id].img, t.h);
        d->new_tex.clear();
        d->new_texels.clear();
        if (packs)
            packs->evict();
    }

    /* ---- draws ---- */
    static State state_of(u32 key)
    {
        State s = {};
        s.sprite = key & 1; s.tex = key >> 1 & 3; s.tcc = key >> 3 & 1; s.fog = key >> 4 & 1; s.lin = key >> 5 & 1; s.blend = key >> 6 & 7; s.cfix = key >> 9 & 1;
        s.atst = key >> 10 & 3; s.ztst = key >> 12 & 3; s.zwrite = key >> 14 & 1; s.cwrite = key >> 15 & 1; s.dark = key >> 16 & 1;
        return s;
    }
    VkPipeline pipeline(const State &s)
    {
        const u32 key = s.sprite | s.tex << 1 | s.tcc << 3 | s.fog << 4 | s.lin << 5 | s.blend << 6 | s.cfix << 9 | s.atst << 10 | s.ztst << 12 | s.zwrite << 14 | s.cwrite << 15 | s.dark << 16;
        auto it = pipes.find(key);
        if (it != pipes.end())
            return it->second;
        const int32_t sc[11] = {s.tex, s.tcc, s.fog, s.atst, s.blend, s.cfix, s.lin, scale == 1 && msaa == 1, s.sprite, filter, s.dark};
        VkSpecializationMapEntry me[11];
        for (u32 i = 0; i < 11; i++)
            me[i] = {i, i * 4, 4};
        const VkSpecializationInfo spec = {11, me, sizeof(sc), sc};
        VkPipelineShaderStageCreateInfo st[2] = {};
        st[0].sType = st[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        st[0].module = mods[s.sprite ? 1 : 0];
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        st[1].module = mods[(save & 4) && s.blend != B_OVER && s.blend != B_REVSUB ? 7 : 2];
        st[0].pName = st[1].pName = "main";
        st[1].pSpecializationInfo = &spec;
        const VkVertexInputBindingDescription vb = {0, u32(s.sprite ? sizeof(Spr) : sizeof(Vtx)), s.sprite ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription tri_a[5] = {{0, 0, VK_FORMAT_R16G16_UINT, offsetof(Vtx, x)}, {1, 0, VK_FORMAT_R32_UINT, offsetof(Vtx, z)},
            {2, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Vtx, rgba)}, {3, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vtx, s)}, {4, 0, VK_FORMAT_R32_UINT, offsetof(Vtx, fog)}};
        const VkVertexInputAttributeDescription spr_a[5] = {{0, 0, VK_FORMAT_R16G16B16A16_UINT, offsetof(Spr, x0)}, {1, 0, VK_FORMAT_R32_UINT, offsetof(Spr, z)},
            {2, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(Spr, rgba)}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Spr, u0)}, {4, 0, VK_FORMAT_R32_UINT, offsetof(Spr, fog)}};
        VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &vb;
        vi.vertexAttributeDescriptionCount = 5;
        vi.pVertexAttributeDescriptions = s.sprite ? spr_a : tri_a;
        VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = s.sprite ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.lineWidth = 1.0f;
        /* a slope's depth is to be rounded to the nearest step (tri.vert), and the cards cut it off: half a step more, and what NVIDIA's own arithmetic loses besides (measured:
         * mh2hw_compare steps, depth) */
        rs.depthBiasEnable = !s.sprite && bias != 0;
        rs.depthBiasConstantFactor = bias;
        VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VkSampleCountFlagBits(msaa);
        VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = s.ztst != 1 || s.zwrite;
        ds.depthWriteEnable = s.zwrite;
        ds.depthCompareOp = s.ztst == 0 ? VK_COMPARE_OP_NEVER : s.ztst == 1 ? VK_COMPARE_OP_ALWAYS : s.ztst == 2 ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_GREATER;
        VkPipelineColorBlendAttachmentState ba = {};
        ba.colorWriteMask = s.cwrite ? 0xF : 0;
        ba.blendEnable = s.blend != B_OPAQUE && s.blend != B_READ;
        ba.srcColorBlendFactor = s.blend == B_OVER || s.blend == B_REVSUB ? VK_BLEND_FACTOR_SRC1_COLOR : VK_BLEND_FACTOR_ONE;
        ba.dstColorBlendFactor = s.blend == B_OVER ? VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA : s.blend == B_REVSUB ? VK_BLEND_FACTOR_SRC1_ALPHA : s.blend == B_SRC ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
        ba.colorBlendOp = s.blend == B_SUB ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        ba.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &ba;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ri.colorAttachmentCount = 1;
        ri.pColorAttachmentFormats = &FRAME;
        ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.pNext = &ri;
        gp.stageCount = 2;
        gp.pStages = st;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dy;
        gp.layout = layout;
        VkPipeline p;
        const double t0 = now_ms();
        VK(vkCreateGraphicsPipelines(dev, pcache, 1, &gp, nullptr, &p));
        const double t = now_ms() - t0;
        pipe_ms += t;
        pipe_worst = std::max(pipe_worst, t);
        pipes[key] = p;
        if (n_first && getenv("MH2HW_KEYS"))
            log("our own renderer: a pipeline that was not there before the first picture: 0x%04x, %.1f ms, VSync %llu", key, t, (unsigned long long)n_vsync);
        return p;
    }

    /* clear: a sprite that clears the whole frame, its colour or its depth or both: the pass begins with it */
    void pass_begin(VkCommandBuffer cmd, u32 target, const Spr *clear = nullptr, bool colour = false, bool low = false)
    {
        VkRenderingAttachmentInfo c = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, z = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        c.imageView = mid_t >= 0 ? mcolor.v : msaa > 1 ? color_ms.v : color[target].v;
        c.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        c.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (msaa > 1)
        {
            c.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            c.resolveImageView = color[target].v;
            c.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        z.imageView = mid_t >= 0 ? mdepth.v : depth.v;
        z.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        z.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        z.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (clear && colour)
        {
            c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            c.clearValue.color = {{1 + float(clear->rgba & 254) / 2048, 1 + float(clear->rgba >> 8 & 255) / 1024, 1 + float(clear->rgba >> 16 & 255) / 1024, float(clear->rgba >> 24) / 255}};
        }
        if (clear && low)
        {
            z.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            z.clearValue.depthStencil = {depth_of(clear->z), 0};
        }
        VkRenderingInfo r = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        r.renderArea = {{0, 0}, {FW * scale, FH * scale}};
        r.layerCount = 1;
        r.colorAttachmentCount = 1;
        r.pColorAttachments = &c;
        r.pDepthAttachment = &z;
        /* what came before this pass (another frame's, or the last submission's: the depth and, in a split picture, the frame) is done first */
        const VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        vkCmdBeginRendering(cmd, &r);
    }

    float depth_of(u32 z) const { return 0.5f + (float(z < Z_TOP ? z : Z_TOP + ((z - Z_TOP) >> 16)) + nudge[4]) * (1.0f / 16777216.0f); }      /* as the vertex shaders have it */

    /* ---- what a draw needs ---- */
    /* A sprite of one colour over the whole frame, nothing asked of what is there: the game's clears. */
    bool whole_clear(const Draw &w, Spr *s) const
    {
        const State &t = w.st;
        if (w.count != 1 || !t.sprite || t.tex || t.fog || t.atst || t.ztst != 1 || (t.cwrite && t.blend != B_OPAQUE) || t.sx0 || t.sy0 || t.sx1 < FW - 1 || t.sy1 < FH - 1)
            return false;
        if (w.x0 > t.ofx || w.y0 > t.ofy || w.x1 < t.ofx + FW * 16 || w.y1 < t.ofy + FH * 16)
            return false;
        *s = reinterpret_cast<const Spr *>(slot[si].spr.p)[w.first];
        return true;
    }
    Tiles tiles_of(const Draw &w) const
    {
        if (w.tiles >= 0)
            return now->tiles[size_t(w.tiles)];
        Tiles all;
        for (u32 &row : all.row)
            row = ~0u;
        return all;
    }
    /* The decoder's draws as the card is given them: a short run of whole primitives goes with its neighbour of the same state (a change of state costs more than it saves), and
     * each has the least it needs. What draws nothing is left out. */
    std::vector<Draw> plan;
    void make_plan(const std::vector<Draw> &from)
    {
        plan.clear();
        const float small = float(FW * FH) / 512;
        for (const Draw &w : from)
        {
            if (!w.count || (!w.st.cwrite && !w.st.zwrite))
                continue;
            if (!plan.empty())
            {
                Draw &p = plan.back();
                if (p.st == w.st && w.st.blend != B_READ && p.first + p.count == w.first && (p.whole == w.whole || (w.whole ? w : p).area < small))
                {
                    if (p.whole || p.tiles < 0)
                        p.tiles = w.whole ? p.tiles : w.tiles;
                    else if (!w.whole && w.tiles >= 0)
                        for (int i = 0; i < Tiles::H; i++)
                            now->tiles[size_t(p.tiles)].row[i] |= now->tiles[size_t(w.tiles)].row[i];
                    p.whole = p.whole && w.whole;
                    p.count += w.count;
                    p.area += w.area;
                    p.x0 = std::min(p.x0, w.x0); p.y0 = std::min(p.y0, w.y0); p.x1 = std::max(p.x1, w.x1); p.y1 = std::max(p.y1, w.y1);
                    p.a0 = std::min(p.a0, w.a0); p.a1 = std::max(p.a1, w.a1);
                    continue;
                }
            }
            plan.push_back(w);
        }
        size_t n = 0;
        for (Draw w : plan)
        {
            u32 lo, hi;
            now->alpha_range(w, lo, hi);
            if (w.whole)
                lo = hi = 128;
            State &t = w.st;
            if (save & 2)
            {
                const u32 ref = t.aref;
                if (t.atst == A_GREATER ? hi <= ref : t.atst == A_GEQUAL ? hi < ref : t.atst == A_NOTEQUAL && lo == hi && lo == ref)
                    continue;
                if (t.atst == A_GREATER ? lo > ref : t.atst == A_GEQUAL ? lo >= ref : ref < lo || ref > hi)
                    t.atst = t.aref = 0;
            }
            if ((save & 1) && t.blend == B_OVER && !t.cfix && lo == 128 && hi == 128)
                t.blend = B_OPAQUE;
            plan[n++] = w;
        }
        plan.resize(n);
    }
    /* Brings the sums in these tiles back: the least of what is there and 255, or the most of it and 0. In a pass of the frame. */
    void make_clamp(int below)
    {
        VkPipelineColorBlendAttachmentState ba = {};
        ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        ba.blendEnable = VK_TRUE;
        ba.srcColorBlendFactor = ba.dstColorBlendFactor = ba.srcAlphaBlendFactor = ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.colorBlendOp = below ? VK_BLEND_OP_MAX : VK_BLEND_OP_MIN;
        clamp_pipe[below] = screen_pipe(mods[6], clamp_layout, FRAME, ba, true);
    }
    void settle(VkCommandBuffer cmd, int below, Tiles t)
    {
        const float to_[2][4] = {{1 + 254 / 2048.0f, 1 + 255 / 1024.0f, 1 + 255 / 1024.0f, 0}, {1, 1, 1, 0}};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, clamp_pipe[below]);
        vkCmdPushConstants(cmd, clamp_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, to_[below]);
        const int32_t n = int32_t(16 * scale);
        for (int y = 0; y < Tiles::H; y++)
            while (t.row[y])
            {
                const u32 low = t.row[y] & (~t.row[y] + 1), run = t.row[y] & ~(t.row[y] + low);      /* the lowest run of bits */
                int y1 = y;
                for (; y1 < Tiles::H && (t.row[y1] & run) == run; y1++)
                    t.row[y1] &= ~run;
                int x0 = 0, x1 = 32;
                while (!(run >> x0 & 1)) x0++;
                while (!(run >> (x1 - 1) & 1)) x1--;
                const VkRect2D sc = {{x0 * n, y * n}, {u32((x1 - x0) * n), u32((y1 - y) * n)}};
                vkCmdSetScissor(cmd, 0, 1, &sc);
                ask(cmd, "sums brought back", false);
                vkCmdDraw(cmd, 3, 1, 0, 0);
                ask(cmd, "", true);
                n_clamp++;
            }
    }
    /* all of a frame's sums, before it is read by anything but the scan-out, which takes them back itself */
    void settle_all(VkCommandBuffer cmd, u32 target)
    {
        if (!pend[target][0].any() && !pend[target][1].any())
            return;
        const VkViewport vp = {0, 0, float(FW * scale), float(FH * scale), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        pass_begin(cmd, target);
        for (int k = 0; k < 2; k++)
        {
            settle(cmd, k, pend[target][k]);
            pend[target][k] = Tiles();
        }
        vkCmdEndRendering(cmd);
    }

    /* ---- the planted faults ---- */
    bool can_show(const Draw &w) const
    {
        if (!w.count || !w.st.cwrite)
            return false;
        switch (fault)
        {
        case F_BLEND: return w.st.blend == B_OVER || w.st.blend == B_ADD;
        case F_TEXEL: return w.st.sprite && w.st.tex;
        default: return true;
        }
    }
    bool is_clear(const Draw &w) const
    {
        if (!w.count || !w.st.sprite || w.st.tex || w.st.blend != B_OPAQUE || (!w.st.cwrite && !w.st.zwrite))
            return false;
        const Spr s = reinterpret_cast<const Spr *>(slot[si].spr.p)[w.first];
        return s.x0 <= w.st.ofx && s.y0 <= w.st.ofy && s.x1 >= w.st.ofx + FW * 16 && s.y1 >= w.st.ofy + FH * 16;
    }
    /* one primitive's box in the frame, in pixels, and its area there; false when any of it lies outside */
    bool prim_box(const Draw &w, u32 k, int box[4], double &area) const
    {
        const Slot &s = slot[si];
        int x[3], y[3];
        const int n = w.st.sprite ? 2 : 3;
        if (w.st.sprite)
        {
            const Spr q = reinterpret_cast<const Spr *>(s.spr.p)[w.first + k];
            x[0] = q.x0; y[0] = q.y0; x[1] = q.x1; y[1] = q.y1;
        }
        else
            for (int i = 0; i < 3; i++)
            {
                const Vtx v = reinterpret_cast<const Vtx *>(s.vtx.p)[reinterpret_cast<const u32 *>(s.idx.p)[w.first + k * 3 + u32(i)]];
                x[i] = v.x; y[i] = v.y;
            }
        box[0] = box[1] = 1 << 20;
        box[2] = box[3] = -1;
        for (int i = 0; i < n; i++)
        {
            x[i] -= w.st.ofx;
            y[i] -= w.st.ofy;
            box[0] = std::min(box[0], x[i]); box[1] = std::min(box[1], y[i]);
            box[2] = std::max(box[2], x[i]); box[3] = std::max(box[3], y[i]);
        }
        if (box[0] < 0 || box[1] < 0 || box[2] > int(FW * 16) || box[3] > int(FH * 16))
            return false;
        area = w.st.sprite ? double(box[2] - box[0]) * (box[3] - box[1]) / 256.0 : fabs(double(x[1] - x[0]) * (y[2] - y[0]) - double(x[2] - x[0]) * (y[1] - y[0])) / 512.0;
        for (int i = 0; i < 4; i++)
            box[i] = (box[i] + 15) / 16;
        return true;
    }
    /* The picture's draws with the fault in them. fault_n: where in the list, in thousandths (a clear: which one); fault_size: 0 the whole draw, 1 a run of its primitives that
     * covers some hundred pixels, 2 one that covers a few. */
    std::vector<Draw> with_fault()
    {
        std::vector<Draw> l = d->draws;
        size_t at = fault == F_CLEAR ? 0 : l.size() * fault_n / 1000;
        if (fault == F_CLEAR)
        {
            for (u32 left = fault_n; at < l.size() && !(is_clear(l[at]) && !left--);)
                at++;
            if (at == l.size())
                return l;
            const Draw w = l[at];
            l.erase(l.begin() + long(at));
            if (fault_size)     /* the clear but for a square of 24 or of 3 pixels in the middle: what lies around it, in four parts */
            {
                const u16 n = fault_size == 1 ? 24 : 3, x = 250, y = 220;
                Draw p[4] = {w, w, w, w};
                p[0].st.sy1 = u16(y - 1);
                p[1].st.sy0 = u16(y + n);
                p[2].st.sy0 = p[3].st.sy0 = y;
                p[2].st.sy1 = p[3].st.sy1 = u16(y + n - 1);
                p[2].st.sx1 = u16(x - 1);
                p[3].st.sx0 = u16(x + n);
                l.insert(l.begin() + long(at), p, p + 4);
            }
            return l;
        }
        if (fault == F_SCISSOR && !fault_size)          /* the whole picture a pixel narrower */
        {
            for (Draw &w : l)
                w.st.sx1 = u16(w.st.sx1 ? w.st.sx1 - 1 : 0);
            return l;
        }
        for (; at < l.size(); at++)
        {
            if (!can_show(l[at]))
                continue;
            const u32 per = l[at].st.sprite ? 1 : 3, prims = l[at].count / per;
            u32 from = 0, n = prims;
            int box[4] = {0, 0, int(FW), int(FH)};
            if (fault_size)
            {
                const double lo = fault_size == 1 ? 150 : 3, hi = fault_size == 1 ? 1500 : 12;
                n = 0;
                double sum = 0;
                for (u32 k = 0; k < prims && !n; k++)
                {
                    int b[4];
                    double ar;
                    if (!prim_box(l[at], k, b, ar) || sum + ar > hi)
                    {
                        sum = 0;
                        from = k + 1;
                        continue;
                    }
                    if (sum == 0)
                        memcpy(box, b, sizeof(box));
                    box[0] = std::min(box[0], b[0]); box[1] = std::min(box[1], b[1]);
                    box[2] = std::max(box[2], b[2]); box[3] = std::max(box[3], b[3]);
                    sum += ar;
                    if (sum >= lo)
                        n = k + 1 - from;
                }
                if (!n)
                    continue;
            }
            Draw a = l[at], b = a, c = a;
            a.count = from * per;
            b.first += from * per;
            b.count = n * per;
            c.first += (from + n) * per;
            c.count = (prims - from - n) * per;
            if (fault == F_BLEND)
                b.st.blend = b.st.blend == B_OVER ? B_ADD : B_OVER;
            if (fault == F_TEXEL)
            {
                Spr *q = reinterpret_cast<Spr *>(slot[si].spr.p) + b.first;
                for (u32 i = 0; i < b.count; i++)
                {
                    q[i].u0 += 1.0f;
                    q[i].u1 += 1.0f;
                }
            }
            if (fault == F_SCISSOR)      /* a scissor that cuts the last column of what it covers */
                b.st.sx1 = u16(std::min<int>(b.st.sx1, std::max(0, box[2] - 2)));
            std::vector<Draw> put;
            if (a.count)
                put.push_back(a);
            if (fault != F_DRAW)
                put.push_back(b);
            if (c.count)
                put.push_back(c);
            l.erase(l.begin() + long(at));
            l.insert(l.begin() + long(at), put.begin(), put.end());
            return l;
        }
        return l;
    }

    /* The viewport of a draw: the whole of the GS's drawing space, 4096 pixels on a side, of which the scissor leaves the frame. A viewport as large as the frame has the card cut what
     * reaches far out of it, as the ground close to the camera does, and the coordinates at such a cut are the card's own: Mesa's software rasteriser gives the corner at two cuts those of
     * the first, and the texture stands in stripes over the piece (13.80). MH2HW_VIEW=frame is that viewport, for a control, and the one for a card whose largest is too small. */
    bool wide_view = true;
    VkViewport view_of(u32 ofx, u32 ofy) const
    {
        if (!wide_view)
            return {0, 0, float(FW * scale), float(FH * scale), 0, 1};
        return {-float((ofx >> 4) * scale), -float((ofy >> 4) * scale), float(4096 * scale), float(4096 * scale), 0, 1};
    }

    /* What lies in the frame under the draw is copied, for a blend the card's blender does not have (B_READ); the pass ends before it and begins again after it. None of the draw's
     * primitives touches another's pixels (Decoder::meets). False: the draw lies outside the frame. */
    bool copy_under(VkCommandBuffer cmd, u32 target, const Draw &w)
    {
        const State &t = w.st;
        /* a pixel to spare on every side */
        const int x0 = std::max<int>(t.sx0, (int(w.x0) - t.ofx) / 16 - 1), y0 = std::max<int>(t.sy0, (int(w.y0) - t.ofy) / 16 - 1);
        const int x1 = std::min(std::min<int>(t.sx1 + 1, FW), (int(w.x1) - t.ofx) / 16 + 2), y1 = std::min(std::min<int>(t.sy1 + 1, FH), (int(w.y1) - t.ofy) / 16 + 2);
        if (x0 >= x1 || y0 >= y1)
            return false;
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        if (!under.i)
        {
            under = image(FW * scale, FH * scale, FRAME, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
            view(under, FRAME);
            under_set = tex_set(fixed_pool, under.v);
        }
        const VkImage frame = mid_t >= 0 ? mcolor.i : color[target].i;
        vkCmdEndRendering(cmd);
        to(cmd, frame, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        to(cmd, under.i, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy r = {};
        r.srcSubresource = r.dstSubresource = {c, 0, 0, 1};
        r.srcOffset = r.dstOffset = {int32_t(x0 * int(scale)), int32_t(y0 * int(scale)), 0};
        r.extent = {u32(x1 - x0) * scale, u32(y1 - y0) * scale, 1};
        vkCmdCopyImage(cmd, frame, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, under.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        to(cmd, under.i, c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        to(cmd, frame, c, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        pass_begin(cmd, target);
        n_under++;
        return true;
    }

    void draws(Slot &s)
    {
        VkCommandBuffer cmd = s.cmd;
        VkViewport vp = {};
        int target = -1;
        VkPipeline bound = VK_NULL_HANDLE;
        int32_t tex = -2;
        int vbuf = -1;
        VkRect2D sc_now = {{-1, 0}, {0, 0}};
        struct { float ofs[2], view[2], scale; u32 fogcol, aref, fix; float nudge[4], whole; u32 eq; float org[2]; } pc = {}, pc_now;
        memset(&pc_now, 0xFF, sizeof(pc_now));
        std::vector<Draw> bad;
        const bool planted = fault && fault < F_LOST && mid_t < 0;
        if (planted)
            bad = with_fault();
        make_plan(planted ? bad : now->draws);
        if (n_vsync < draw_from)
            plan.clear();
        const std::vector<Draw> &list = plan;
        if (times)
        {
            vkCmdResetQueryPool(cmd, times, si * 4, 2);
            /* after all that was sent before is done (the picture before this one may still be drawn): the time is this picture's alone */
            const VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, times, si * 4);
            s.timed = true;
        }
        if (passed)
        {
            vkCmdResetQueryPool(cmd, passed, si * PER_SLOT, PER_SLOT);
            vkCmdResetQueryPool(cmd, shaded, si * PER_SLOT, PER_SLOT);
        }
        vkCmdBindIndexBuffer(cmd, s.idx.b, 0, VK_INDEX_TYPE_UINT32);
        for (size_t at = 0; at < list.size(); at++)
        {
            const Draw &w = list[at];
            const u32 to_ = w.st.target;
            if (mid_t >= 0 && int(to_) != mid_t)       /* an in-between picture is one frame's */
                continue;
            Tiles *const pend_ = mid_t >= 0 ? mpend : pend[to_];
            const VkViewport own = view_of(w.st.ofx, w.st.ofy);
            if (memcmp(&own, &vp, sizeof(vp)))
            {
                vp = own;
                vkCmdSetViewport(cmd, 0, 1, &vp);
            }
            Spr cl;
            if ((save & 8) && whole_clear(w, &cl) && (int(to_) != target || w.st.cwrite || (save & 16)))
            {
                if (target >= 0)
                    vkCmdEndRendering(cmd);
                target = int(to_);
                if (mid_t < 0)
                    drawn[to_] = drawn[to_] || w.st.cwrite;
                pass_begin(cmd, to_, &cl, w.st.cwrite, w.st.zwrite);
                if (w.st.cwrite)
                    pend_[0] = pend_[1] = Tiles();
                continue;
            }
            if (int(to_) != target)
            {
                if (target >= 0)
                    vkCmdEndRendering(cmd);
                target = int(to_);
                if (mid_t < 0)
                    drawn[to_] = true;
                pass_begin(cmd, to_);
            }
            /* A sum that goes over 255, or below 0, stays in the frame until a draw reads it that is not such a sum itself (none of those can bring it back inside); then it is
             * brought back where that draw and the readers after it touch it. */
            const int kind = !w.st.cwrite ? 0 : w.st.blend == B_ADD ? 1 : w.st.blend == B_SUB || w.st.blend == B_REVSUB ? 2 : 0;
            const bool reads = w.st.cwrite && w.st.blend == B_READ;
            if (w.st.cwrite && (kind || reads || w.st.blend == B_OVER))
            {
                const Tiles mine = tiles_of(w);
                for (int k = 0; k < 2; k++)
                {
                    Tiles &over = pend_[k];
                    Tiles need;
                    bool any = false;
                    for (int i = 0; i < Tiles::H && k != kind - 1; i++)
                        any = (need.row[i] = over.row[i] & mine.row[i]) || any;
                    if (!any)
                        continue;
                    for (size_t q = at + 1; !kind && q < list.size() && list[q].st.target == to_; q++)
                    {
                        const State &t = list[q].st;
                        if (!t.cwrite || t.blend == B_OPAQUE || t.blend == B_SRC)
                            continue;
                        if (t.blend != B_OVER)
                            break;
                        const Tiles his = tiles_of(list[q]);
                        for (int i = 0; i < Tiles::H; i++)
                            need.row[i] |= over.row[i] & his.row[i];
                    }
                    settle(cmd, k, need);
                    for (int i = 0; i < Tiles::H; i++)
                        over.row[i] &= ~need.row[i];
                    bound = VK_NULL_HANDLE;                 /* its layout is another: everything is said again */
                    tex = -2;
                    memset(&pc_now, 0xFF, sizeof(pc_now));
                    memset(&sc_now, 0xFF, sizeof(sc_now));
                }
                u32 lo, hi;
                now->alpha_range(w, lo, hi);
                if (w.st.cfix)
                    hi = w.st.fix;
                for (int k = 0; k < 2; k++)            /* and where an alpha over 128 takes the frame past the source, on either side */
                    if (k == kind - 1 || (w.st.blend == B_OVER && hi > 128))
                        for (int i = 0; i < Tiles::H; i++)
                            pend_[k].row[i] |= mine.row[i];
            }
            if (reads && !copy_under(cmd, to_, w))
                continue;
            const VkPipeline p = pipeline(w.st);
            if (p != bound)
            {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
                if (!bound)      /* the table, and something in the texture's place: a draw without one can come first, and its shader names the place all the same */
                {
                    const VkDescriptorSet both[2] = {table_set, table_set};
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 2, both, 0, nullptr);
                    tex = -2;
                }
                bound = p;
            }
            if (reads)
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &under_set, 0, nullptr);
            if (int(w.st.sprite) != vbuf)
            {
                vbuf = w.st.sprite;
                const VkDeviceSize zero = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, vbuf ? &s.spr.b : &s.vtx.b, &zero);
            }
            if (w.st.texid >= 0 && w.st.texid != tex && size_t(w.st.texid) < texs.size())
            {
                tex = w.st.texid;
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &texs[size_t(tex)].set, 0, nullptr);
            }
            const u32 x1 = std::min<u32>(w.st.sx1 + 1u, FW), y1 = std::min<u32>(w.st.sy1 + 1u, FH);
            const VkRect2D sc = {{int32_t(w.st.sx0 * scale), int32_t(w.st.sy0 * scale)}, {x1 > w.st.sx0 ? (x1 - w.st.sx0) * scale : 0, y1 > w.st.sy0 ? (y1 - w.st.sy0) * scale : 0}};
            if (memcmp(&sc, &sc_now, sizeof(sc)))
            {
                vkCmdSetScissor(cmd, 0, 1, &sc);
                sc_now = sc;
            }
            pc.ofs[0] = w.st.ofx - nudge[2] * 16;
            pc.ofs[1] = w.st.ofy - nudge[3] * 16;
            pc.nudge[0] = nudge[0];
            pc.nudge[1] = nudge[1];
            pc.nudge[2] = nudge[4];
            pc.nudge[3] = w.st.sprite && !w.st.lin;      /* spr.vert: an unfiltered copy */
            pc.view[0] = vp.width;
            pc.view[1] = vp.height;
            pc.org[0] = vp.x;
            pc.org[1] = vp.y;
            pc.scale = float(scale);
            pc.fogcol = w.st.fogcol;
            pc.aref = w.st.aref;
            pc.fix = w.st.fix;
            pc.eq = w.st.eq | (tex >= 0 && texs[size_t(tex)].usual ? EQ_USUAL : 0);
            pc.whole = tex >= 0 ? texs[size_t(tex)].whole : 1.0f;
            if (memcmp(&pc, &pc_now, sizeof(pc)))
            {
                vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
                pc_now = pc;
            }
            if (passed)
                ask(cmd, kind_name(w), false);
            if (w.st.sprite)
                vkCmdDraw(cmd, 4, w.count, 0, w.first);
            else
                vkCmdDrawIndexed(cmd, w.count, 1, w.first, 0, 0);
            ask(cmd, "", true);
            if (reads)
                bound = VK_NULL_HANDLE;                     /* the table goes back to its place */
        }
        if (target >= 0)
            vkCmdEndRendering(cmd);
        if (msaa > 1)                      /* the card has mixed the samples of a pixel by now: nothing may wait */
            settle_all(cmd, u32(std::max(target, 0)));
        if (times)
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, times, si * 4 + 1);
    }

    static VkImageBlit whole(u32 sw, u32 sh, u32 dw, u32 dh)
    {
        VkImageBlit b = {};
        b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = {int32_t(sw), int32_t(sh), 1};
        b.dstOffsets[1] = {int32_t(dw), int32_t(dh), 1};
        return b;
    }
    /* a pipeline that draws one triangle over the whole of what the viewport and the scissor leave */
    VkPipeline screen_pipe(VkShaderModule frag, VkPipelineLayout l, VkFormat cf, const VkPipelineColorBlendAttachmentState &ba, bool in_picture)
    {
        VkPipelineShaderStageCreateInfo st[2] = {};
        for (int i = 0; i < 2; i++)
        {
            st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            st[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
            st[i].module = i ? frag : mods[3];
            st[i].pName = "main";
        }
        const VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = in_picture ? VkSampleCountFlagBits(msaa) : VK_SAMPLE_COUNT_1_BIT;
        const VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &ba;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        ri.colorAttachmentCount = 1;
        ri.pColorAttachmentFormats = &cf;
        ri.depthAttachmentFormat = in_picture ? VK_FORMAT_D32_SFLOAT : VK_FORMAT_UNDEFINED;
        VkGraphicsPipelineCreateInfo gp = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.pNext = &ri;
        gp.stageCount = 2;
        gp.pStages = st;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dy;
        gp.layout = l;
        VkPipeline p;
        VK(vkCreateGraphicsPipelines(dev, pcache, 1, &gp, nullptr, &p));
        return p;
    }
    static void area(VkCommandBuffer cmd, u32 w, u32 h)
    {
        const VkViewport v = {0, 0, float(w), float(h), 0, 1};
        const VkRect2D sc = {{0, 0}, {w, h}};
        vkCmdSetViewport(cmd, 0, 1, &v);
        vkCmdSetScissor(cmd, 0, 1, &sc);
    }

    /* ---- how the card rounds a blend ---- */
    void put_table(CardSum how)
    {
        const BlendTable b = make_blend_table(how);
        wait(serial);
        memcpy(rdbuf.p, b.t.data(), b.t.size() * 2);
        VkCommandBuffer cmd = slot[si].cmd;
        to(cmd, table.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy r = {};
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        r.imageExtent = {BlendTable::W, BlendTable::H, 1};
        after_copies(cmd);
        vkCmdCopyBufferToImage(cmd, rdbuf.b, table.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        to(cmd, table.i, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        submit();
        wait(serial);
        open_slot();
    }
    /* probe.frag drawn with the table in hand: how many of its 99,072 values are not the GS's */
    long probe(const VkPipeline pipe[2])
    {
        const u32 w = BlendTable::W, h = BlendTable::ROWS;
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        VkCommandBuffer cmd = slot[si].cmd;
        to(cmd, color[0].i, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo a = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        a.imageView = color[0].v;
        a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        a.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo r = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        r.renderArea = {{0, 0}, {w, h}};
        r.layerCount = 1;
        r.colorAttachmentCount = 1;
        r.pColorAttachments = &a;
        vkCmdBeginRendering(cmd, &r);
        area(cmd, w, h);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scan_layout, 0, 1, &table_set, 0, nullptr);
        for (int32_t second = 0; second < 2; second++)
        {
            const int32_t pc[2] = {second, 0};
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe[second]);
            vkCmdPushConstants(cmd, scan_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), pc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        vkCmdEndRendering(cmd);
        to(cmd, color[0].i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        copy_out(cmd, color[0].i, w, h, rdbuf.b);
        submit();
        wait(serial);
        open_slot();
        const u16 *p = reinterpret_cast<const u16 *>(rdbuf.p);
        long bad = 0;
        for (int y = 0; y < int(h); y++)
            for (int x = 0; x < int(w); x++, p += 4)
            {
                const int s[3] = {(x + y * 53) & 255, (x * 37 + y * 29 + 11) & 255, (x * 91 + y * 7 + 5) & 255};
                const int d[3] = {(x * 35 + y * 17 + 9) & 254, (x + y * 61) & 255, (x * 13 + y * 3 + 77) & 255};
                for (int k = 0; k < 3; k++)
                {
                    const int v = (s[k] * y + d[k] * (128 - y)) >> 7;
                    bad += from_half(p[k]) != (k ? 1 + v / 1024.0 : 1 + (v & 254) / 2048.0);
                }
            }
        return bad;
    }
    void choose_sum()
    {
        VkPipelineColorBlendAttachmentState ba = {};
        ba.colorWriteMask = 0xF;
        VkPipeline pipe[2];
        for (int i = 0; i < 2; i++)
        {
            ba.blendEnable = i;
            ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC1_COLOR;
            ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
            ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            pipe[i] = screen_pipe(mods[5], scan_layout, FRAME, ba, false);
        }
        const long all = long(BlendTable::W) * BlendTable::ROWS * 3;
        const char *e = getenv("MH2HW_SUM");
        const int told_ = e && e[0] ? atoi(e) : -1;
        long bad[SUM_COUNT] = {all, all};
        for (int k = 0; k < SUM_COUNT; k++)
        {
            if (told_ >= 0 && told_ < SUM_COUNT && told_ != k)
                continue;
            put_table(CardSum(k));
            bad[k] = probe(pipe);
            sum = CardSum(k);
            if (bad[k] * 1000 < all)                /* as good as exact */
                break;
        }
        if ((told_ < 0 || told_ >= SUM_COUNT) && bad[SUM_NEAREST] < all && bad[SUM_CUT] <= bad[SUM_NEAREST])
            put_table(sum = SUM_CUT);
        if (told_ >= SUM_COUNT)
        {
            put_table(sum = sum == SUM_CUT ? SUM_NEAREST : SUM_CUT);
            bad[sum] = probe(pipe);
        }
        for (VkPipeline p : pipe)
            vkDestroyPipeline(dev, p, nullptr);
        log("our own renderer: the card's blend is taken as %s%s: %ld of %ld made-up values are not the GS's", sum_name[sum], told_ >= 0 ? " (as told)" : "", bad[sum], all);
    }

    void make_scan()
    {
        VkPipelineColorBlendAttachmentState ba = {};
        ba.colorWriteMask = 0xF;
        scan_pipe = screen_pipe(mods[4], scan_layout, VK_FORMAT_R8G8B8A8_UNORM, ba, false);
        sharp_pipe = screen_pipe(mods[9], scan_layout, VK_FORMAT_R8G8B8A8_UNORM, ba, false);
    }
    /* A planted end (MH2HW_FAULT lost, hang): said to have been lost, or a draw over the finished picture's image that takes the card many seconds. */
    void plant_end(VkCommandBuffer cmd)
    {
        (void)cmd;
    }
    /* the frame's 512 columns drawn 640 wide (scan.frag), and the copy to the processor's memory */
    void scan(VkCommandBuffer cmd, u32 target, VkBuffer out)
    {
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        const VkImage from = mid_t >= 0 ? mcolor.i : color[target].i;
        to(cmd, from, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        if (times)
        {
            vkCmdResetQueryPool(cmd, times, si * 4 + 2, 2);
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, times, si * 4 + 2);
        }
        to(cmd, shot.i, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo a = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        a.imageView = shot.v;
        a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        a.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo r = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        r.renderArea = {{0, 0}, {shot_w, shot_h}};
        r.layerCount = 1;
        r.colorAttachmentCount = 1;
        r.pColorAttachments = &a;
        vkCmdBeginRendering(cmd, &r);
        const struct { float step; int32_t last, each; } pc = {float(FW) / 640.0f, int32_t(FW * scale) - 1, int32_t(scale / shown)};
        const struct { int32_t w, h, sw, sh; float a; int32_t each; } pcs = {int32_t(FW * scale), int32_t(FH * scale), int32_t(shot_w), int32_t(shot_h), set.fit_a, int32_t(scale / shown)};
        area(cmd, shot_w, shot_h);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, fitted ? sharp_pipe : scan_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scan_layout, 0, 1, mid_t >= 0 ? &mid_set : &frame_set[target], 0, nullptr);
        if (fitted)
            vkCmdPushConstants(cmd, scan_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pcs), &pcs);
        else
            vkCmdPushConstants(cmd, scan_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        to(cmd, shot.i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        to(cmd, from, c, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        copy_out(cmd, shot.i, shot_w, shot_h, out);
        if (times)
        {
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, times, si * 4 + 3);
            slot[si].scanned = true;
        }
    }
    /* before a copy into or out of memory the processor shares: the copies before it. The processor has waited for them; this says so to the checking layer too. */
    static void after_copies(VkCommandBuffer cmd)
    {
        const VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    }
    void copy_out(VkCommandBuffer cmd, VkImage i, u32 w, u32 h, VkBuffer out)
    {
        after_copies(cmd);
        VkBufferImageCopy r = {};
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        r.imageExtent = {w, h, 1};
        vkCmdCopyImageToBuffer(cmd, i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out, 1, &r);
        const VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    }

    /* A frame at the original's size in the GS's words (512 x 448 of 32 bits), after everything decoded so far. Above 1x each word is the mean of all its finer pixels: halved step by
     * step, since the card's filter mixes no more than four. */
    void frame_words(u32 target, u8 *out)
    {
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        record();
        VkCommandBuffer cmd = slot[si].cmd;
        settle_all(cmd, target);
        to(cmd, color[target].i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkImage from = color[target].i;
        for (u32 x = scale; from != one.i;)
        {
            const u32 y = x > 1 ? x / 2 : 1;
            const VkImage next = y == 1 ? one.i : half[y == 2 ? 0 : 1].i;
            const VkImageBlit b = whole(FW * x, FH * x, FW * y, FH * y);
            to(cmd, next, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            vkCmdBlitImage(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, next, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, x > 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
            to(cmd, next, c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            from = next;
            x = y;
        }
        to(cmd, color[target].i, c, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        copy_out(cmd, one.i, FW, FH, rdbuf.b);
        submit();
        wait(serial);
        open_slot();
        d->restart();
        static std::vector<u8> word;      /* a half of the frame as the GS's 8 bits: red, green and blue, the alpha */
        if (word.empty())
        {
            word.resize(3 << 16);
            for (u32 h = 0; h < 3u << 16; h++)
            {
                const int k = int(h >> 16), v = int(floor(from_half(u16(h)) * (k == 0 ? 2048 : k == 1 ? 1024 : 255) + 0.5)) - (k == 0 ? 2048 : k == 1 ? 1024 : 0);
                word[h] = u8(std::max(0, std::min(255, v)) & (k ? 255 : 254));
            }
        }
        const u16 *p = reinterpret_cast<const u16 *>(rdbuf.p);
        for (size_t i = 0; i < size_t(FW) * FH; i++, p += 4)
        {
            out[i * 4] = word[p[0]];
            out[i * 4 + 1] = word[1u << 16 | p[1]];
            out[i * 4 + 2] = word[1u << 16 | p[2]];
            out[i * 4 + 3] = word[2u << 16 | p[3]];
        }
    }
    void keep_still(const Decoder::ReadReq &r, u32 target, const std::vector<u8> &words)
    {
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        if (r.x || r.w != FW || r.y + r.h > FH)
            return;
        if (r.y)                                /* the next rows of the one begun, or nothing of it */
        {
            still_rows = r.y == still_rows && int(target) == still_of && d->n_kicks == still_kicks ? still_rows + r.h : 0;
            return;
        }
        still_words = words;                    /* (all of the frame's: the rows to come are these if nothing is drawn) */
        still_rows = r.h;
        still_of = int(target);
        still_kicks = d->n_kicks;
        if (!still.i)
        {
            still = image(FW * scale, FH * scale, FRAME, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
            view(still, FRAME);
            still_set = tex_set(fixed_pool, still.v);
        }
        VkCommandBuffer cmd = slot[si].cmd;
        to(cmd, color[target].i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        to(cmd, still.i, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy all = {};
        all.srcSubresource = all.dstSubresource = {c, 0, 0, 1};
        all.extent = {FW * scale, FH * scale, 1};
        vkCmdCopyImage(cmd, color[target].i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, still.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &all);
        to(cmd, still.i, c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        to(cmd, color[target].i, c, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }
    /* Is the texture that frame: its colours word for word, and one alpha for all of them, whichever (the game makes it whole)? */
    bool is_still(const TexInfo &t, const u32 *texel) const
    {
        if (still_rows < FH || t.w != FW || t.h < FH)
            return false;
        const u32 *const w = reinterpret_cast<const u32 *>(still_words.data()), alpha = texel[0] >> 24;
        for (size_t i = 0; i < size_t(FW) * FH; i++)
            if ((texel[i] & 0xFFFFFF) != (w[i] & 0xFFFFFF) || texel[i] >> 24 != alpha)
                return false;
        return true;
    }
    /* the frame kept drawn into the texture's image, of which the alpha is there already */
    void put_still(VkCommandBuffer cmd, const Img &into, u32 h)
    {
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        if (!still_pipe)
        {
            VkPipelineColorBlendAttachmentState ba = {};
            ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            still_pipe = screen_pipe(mods[4], scan_layout, VK_FORMAT_R8G8B8A8_UNORM, ba, false);
        }
        to(cmd, into.i, c, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo a = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        a.imageView = into.v;
        a.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo r = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        r.renderArea = {{0, 0}, {FW * scale, h}};
        r.layerCount = 1;
        r.colorAttachmentCount = 1;
        r.pColorAttachments = &a;
        vkCmdBeginRendering(cmd, &r);
        area(cmd, FW * scale, FH * scale);
        const struct { float step; int32_t last, each; } pc = {1.0f, int32_t(FW * scale) - 1, 1};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, still_pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scan_layout, 0, 1, &still_set, 0, nullptr);
        vkCmdPushConstants(cmd, scan_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        to(cmd, into.i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        n_still++;
    }
    void read_start(const Decoder::ReadReq &r)
    {
        n_reads++;
        if (mid)
            mid->whole = false;       /* a step the game reads the frame in has no in-between pictures, as with today's renderer */
        rd.assign(size_t(r.w) * r.h * 4, 0);
        rd_at = 0;
        const int t = r.bp == 0 ? 0 : r.bp == 0x70 * 32 ? 1 : -1;
        if (t < 0 || r.psm != 0 || r.bw != FW / 64)
        {
            if (r.bp < 0x150 * 32 || !d->read_mem(r, rd.data()))
                d->unsup[U_READ]++;
            return;
        }
        if (life != FINE)       /* no card, no frame: black */
            return;
        std::vector<u8> f(size_t(FW) * FH * 4);
        frame_words(u32(t), f.data());
        if (stills && scale > 1)
            keep_still(r, u32(t), f);
        for (u32 y = 0; y < r.h && r.y + y < FH; y++)
            for (u32 x = 0; x < r.w && r.x + x < FW; x++)
                memcpy(&rd[(size_t(y) * r.w + x) * 4], &f[(size_t(r.y + y) * FW + r.x + x) * 4], 4);
    }

    /* ---- the in-between pictures ---- */
    /* Before the first draws of a step: do they clear the frame they go into, its colour and its depth? What a step draws over is put aside, for its in-between pictures begin with it. */
    void look_start()
    {
        Mids &m = *mid;
        bool c[2] = {}, z[2] = {};
        for (const Draw &w : now->draws)
        {
            const u32 t = w.st.target;
            Spr s;
            if (!w.count || (!w.st.cwrite && !w.st.zwrite))
                continue;
            m.drawn[t] = true;
            if (m.looked || m.bare[t] || (c[t] && z[t]))
                continue;
            if (whole_clear(w, &s))
            {
                c[t] = c[t] || w.st.cwrite;
                z[t] = z[t] || w.st.zwrite;
            }
            else
                m.bare[t] = true;
        }
        if (m.looked)
            return;
        m.looked = true;
        for (int t = 0; t < 2; t++)
            if (m.drawn[t] && !(c[t] && z[t]))
                m.bare[t] = true;
        if (!m.bare[0] && !m.bare[1])
            return;
        const int t = m.bare[0] ? 0 : 1;
        if (!scolor.i)
        {
            const VkImageUsageFlags u = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            scolor = make_image(FW * scale, FH * scale, FRAME, u, 1);
            sdepth = make_image(FW * scale, FH * scale, VK_FORMAT_D32_SFLOAT, u, 1);
            for (Img *i : {&scolor, &sdepth})
                give(*i);
        }
        VkCommandBuffer cmd = slot[si].cmd;
        put_across(cmd, color[t].i, scolor.i, false);
        put_across(cmd, depth.i, sdepth.i, true);
        m.kept = t;
        m.pend0[0] = pend[t][0];
        m.pend0[1] = pend[t][1];
        m.n_kept++;
    }
    /* a frame or a depth copied whole. The one put aside is only ever copied: back false into it, true out of it */
    void put_across(VkCommandBuffer cmd, VkImage from, VkImage into, bool z, bool back = false)
    {
        const VkImageAspectFlags a = z ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        const VkImageLayout drawn_in = z ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        const VkImage frame = back ? into : from;
        const VkImageLayout l = back ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        to(cmd, frame, a, drawn_in, l);
        if (!back)
            to(cmd, into, a, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy r = {};
        r.srcSubresource = r.dstSubresource = {a, 0, 0, 1};
        r.extent = {FW * scale, FH * scale, 1};
        vkCmdCopyImage(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, into, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        to(cmd, frame, a, l, drawn_in);
        if (!back)
            to(cmd, into, a, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    }
    void give(Img &im)                            /* memory of its own */
    {
        VkMemoryRequirements r;
        vkGetImageMemoryRequirements(dev, im.i, &r);
        VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize = r.size;
        a.memoryTypeIndex = mem_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0);
        VK(vkAllocateMemory(dev, &a, nullptr, &im.m));
        VK(vkBindImageMemory(dev, im.i, im.m, 0));
    }
    /* The reading of picture k is begun: the stream is in its view. own: the second pass's. */
    void begin_reading(size_t k, bool own)
    {
        Mids &m = *mid;
        Reading &r = *m.again[k];
        mi = (mi + 1) % MID_SLOTS;
        open_at(SLOTS + mi, r.again);
        s_laps.lap(L_CARD);
        r.slot = si;
        r.stop = false;
        r.slow = slow_one && k == 1;
        r.at = &m.at;
        r.first = d.get();
        r.own = own;
        r.by_key = (own && check_look != 2) || keyed;
        if (crews)
            m.crew.ask(&r, crews);
        else
            r.read();
        s_laps.lap(L_AGAIN);
    }
    /* What is read is given to the card, in the order of the alphas; all: what is not read yet is waited for. */
    void hand_out(bool all)
    {
        Mids &m = *mid;
        for (; m.given < m.begun; m.given++)
        {
            Reading &r = *m.again[m.given];
            if (r.none)
                continue;
            if (!m.crew.done(&r))
            {
                if (!all)
                    return;
                /* one that does not come is left out, and the window goes on showing the picture before it: the game is never held for it */
                const double since = now_ms();
                while (!m.crew.wait(&r, s_look_ms))
                {
                    look_if_due();
                    if (late_ms > 0 && now_ms() - since > late_ms)
                        r.stop = true;
                }
                r.stop = false;
                s_laps.lap(L_READING);
            }
            if (r.cut && !show_cut)
            {
                m.n_left++;
                continue;
            }
            const double t = now_ms();
            give_picture(r, m.given);
            const double ms = now_ms() - t;
            m.ms_make += ms;
            m.ms_worst = std::max(m.ms_worst, ms);
            m.ms_read += r.ms;
            m.ms_read_worst = std::max(m.ms_read_worst, r.ms);
        }
    }
    /* One of them, over what the step began with, and the finished picture's copy started. */
    void give_picture(Reading &r, size_t k)
    {
        Mids &m = *mid;
        si = r.slot;
        Slot &s = slot[si];
        while (r.full && s.vtx.n < 256u << 20)
        {
            const VkDeviceSize nv = s.vtx.n * 2, ni = s.idx.n * 2, ns = s.spr.n * 2;
            drop(s.vtx);
            drop(s.idx);
            drop(s.spr);
            s.vtx = buffer(nv, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            s.idx = buffer(ni, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            s.spr = buffer(ns, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            m.n_grown++;
            into(s, r.again);
            r.read();
        }
        now = &r.again;
        mpend[0] = mpend[1] = Tiles();
        if (m.kept == mid_t && !no_start)
        {
            put_across(s.cmd, scolor.i, mcolor.i, false, true);
            put_across(s.cmd, sdepth.i, mdepth.i, true, true);
            mpend[0] = m.pend0[0];
            mpend[1] = m.pend0[1];
        }
        if (r.own && check_look)
            check_textures(r);
        {
            const std::lock_guard<std::mutex> one(d->makes);
            take_textures(s);
        }
        s_laps.lap(L_TEX);
        draws(s);
        s_laps.lap(L_DRAWS);
        const u64 id = ++rb_count;
        Read &b = rb[id % MH2GS_READBACKS];
        wait(b.serial);
        room_for(b);
        scan(s.cmd, u32(mid_t), b.b.b);
        b.id = id;
        b.serial = serial + 1;
        submit();
        m.ids[k] = id;
        m.st.mids++;
        s_laps.lap(L_SEND);
        notify(id, int(k));
        s_laps.lap(L_TELL);
    }
    /* (a test) The same stream read by a decoder that has a memory of its own, as it was at the step's start: does each draw mean the same texture? */
    void check_textures(Reading &r)
    {
        Mids &m = *mid;
        if (!exact)
        {
            exact.reset(new Decoder(set.vram_mb));
            exact->sums = true;
        }
        exact->state_take(exact_at.data(), exact_at.size());
        exact->begin(false);
        exact->ups.clear();
        std::vector<u8> v(slot[si].vtx.n), i(slot[si].idx.n), p(slot[si].spr.n);
        exact->vb = reinterpret_cast<Vtx *>(v.data());
        exact->ib = reinterpret_cast<u32 *>(i.data());
        exact->sb = reinterpret_cast<Spr *>(p.data());
        exact->cap_v = r.again.cap_v;
        exact->cap_i = r.again.cap_i;
        exact->cap_s = r.again.cap_s;
        for (const View::Piece &p1 : r.view.all)
            exact->gif(p1.path, p1.p, p1.n);
        if (check_look >= 3)
        {
            const std::lock_guard<std::mutex> one(d->makes);
            exact_id.resize(exact->texs.size(), -1);
            for (const Decoder::NewTex &x : exact->new_tex)
                exact_id[x.id] = d->take_over(*exact, x, check_look == 4);
        }
        exact->new_tex.clear();
        exact->new_texels.clear();
        std::vector<Draw> &a = r.again.draws;
        const std::vector<Draw> &b = exact->draws;
        /* by the vertices: two draws may be one where two textures are the same, and the other way round */
        size_t k = 0, l = 0;
        u64 wrong = 0;
        for (; k < a.size(); k++)
        {
            if (!a[k].count)
                continue;
            while (l < b.size() && (b[l].st.sprite != a[k].st.sprite || b[l].first + b[l].count <= a[k].first))
                l++;
            if (l >= b.size())
                break;
            m.n_looks++;
            const int32_t ta = a[k].st.texid, tb = b[l].st.texid;
            wrong += (ta < 0) != (tb < 0) || (ta >= 0 && d->texs[size_t(ta)].key != exact->texs[size_t(tb)].key);
            if (check_look >= 3 && ta >= 0 && tb >= 0)
                a[k].st.texid = exact_id[size_t(tb)];
        }
        m.n_looks += a.size() - k;
        wrong += a.size() - k;
        if (wrong && !m.n_wrong)
            log("our own renderer: a picture of the second pass's with another texture: %llu of %zu draws (its VSync %llu)", (unsigned long long)wrong, a.size(), (unsigned long long)n_vsync);
        m.n_wrong += wrong;
        /* the pass sends the step's uploads again: what it sends must be the same */
        u64 other = d->ups.size() > exact->ups.size() ? d->ups.size() - exact->ups.size() : exact->ups.size() - d->ups.size();
        for (size_t u = 0; u < std::min(d->ups.size(), exact->ups.size()); u++)
        {
            const Decoder::Up &x = d->ups[u], &y = exact->ups[u];
            if (x.to == y.to && x.size == y.size && x.hash == y.hash)
                continue;
            if (!other++ && m.n_ups_steps < 8)
                log("our own renderer: the second pass uploads something else than the step did, at VSync %llu: upload %zu of %zu, block 0x%x, format 0x%x, %u x %u", (unsigned long long)n_vsync, u, d->ups.size(), u32(x.to & 0xFFFF),
                    u32(x.to >> 24 & 0x3F), u32(x.size & 0xFFF), u32(x.size >> 32 & 0xFFF));
        }
        m.n_ups += exact->ups.size();
        m.n_ups_other += other;
        m.n_ups_steps += other != 0;
    }
    /* After the game's own picture is on its way: the step's in-between pictures, in the order of their alphas. pw: from the second pass where its moment is there in time, else from the
     * matcher's vertices, as today's renderer decides it. */
    void mid_pictures(bool pw)
    {
        Mids &m = *mid;
        const u32 keep = si;
        const size_t n = m.alphas.size();
        double t = now_ms();
        const bool ok = pw ? true : m.vw->wait_plan();
        m.ms_plan += now_ms() - t;
        s_laps.lap(L_PLAN);
        m.st.chains++;
        if (!ok)
        {
            m.st.cuts++;
            m.busy = 0;
        }
        else if (!pw)
        {
            const Mh2Interp::Result &q = m.plan.res;
            m.st.verts += q.verts;
            m.st.v_interpolated += q.v_interpolated;
            m.st.v_gated += q.v_gated;
            m.st.v_unmatched += q.v_unmatched;
        }
        d->sort_looks();
        /* the frame the step drew in last (mid_scan of today's renderer) */
        mid_t = u32(d->reg[0x4C + last_ctx(m.seg)] & 0x1FF) == 0x70;
        if (m.drawn[0] && m.drawn[1])
            m.n_both++;
        m.ids.assign(ok ? n : 0, 0);                /* none at a cut */
        std::vector<char> skipk(n, 0);
        bool pw_bok = true, pw_bok_known = false, pw_late_after_first = false;
        int pw_st[16] = {};
        while (m.again.size() < n)
            m.again.emplace_back(new Reading);
        m.begun = m.given = 0;
        /* while this thread waits for a moment or for vertices, the pictures that are read by then go out */
        struct Between
        {
            Between(Ren *r) { s_between_user = r; s_between = [](void *u) { Ren *const o = static_cast<Ren *>(u); if (o->inside || o->mid->held) return; o->inside = true;
                                                                            s_laps.lap(L_WAIT);
                                                                            try { o->hand_out(false); } catch (...) { o->mid->held = std::current_exception(); }
                                                                            o->inside = false; }; }
            ~Between() { static_cast<Ren *>(s_between_user)->inside = false; s_between = nullptr; }
        } so{this};
        m.held = nullptr;
        bool every = pw;
        for (size_t k = 0; k < n; k++)
        {
            View &pwstep = m.again[k]->view;
            bool pwC = false;
#define MH2GS_TAKE_PASS_PICTURE
#include "../gs/mh2gs_shared.inc"
            if (!pw)
            {
                skipk[k] = !ok;
                m.src_n[k < 6 ? k : 5][!ok ? 3 : 4]++;
            }
            s_laps.lap(L_TAKE);
            if (m.held)
                std::rethrow_exception(m.held);
            every = every && pwC;
            m.again[k]->none = skipk[k] != 0;
            if (!skipk[k])
            {
                if (!pwC)
                {
                    const std::vector<u8> *const pic = unmoved ? nullptr : mh2gs_pic(*m.vw, m.pic_data, m.nvs, k);
                    s_laps.lap(L_VERTS);
                    if (m.held)
                        std::rethrow_exception(m.held);
                    pwstep.of(m.seg, pic ? pic->data() : m.seg.data.data());
                }
                begin_reading(k, pwC);
            }
            m.begun = k + 1;
            hand_out(false);
        }
        m.calm = every ? m.calm + 1 : 0;
        m.vw->spared = bool(m.vw->put_off);
        inside = true;
        hand_out(true);
        inside = false;
        mid_t = -1;
        now = d.get();
        si = keep;
        open = true;
        const bool pwb = !pw && m.alt_on && m.pw_b_only;
#define MH2GS_TAKE_PASS_COUNT
#include "../gs/mh2gs_shared.inc"
        m.halt();
    }

    /* ---- a VSync ---- */
    u64 vsync(bool readback)
    {
        bool chain = false, pw = false, pwb = false;
        s_laps.start();
        if (mid && mid->active)
        {
            Mids &m = *mid;
            m.nvs++;
            m.ids.clear();
            m.cap.finish(m.seg);
            chain = m.seg.p1_kicks > 0;
            m.n_tainted += chain && !m.whole;
            const bool make = chain && m.whole && m.have_prev && !m.alphas.empty();
            if (make)
                m.start();
            m.th_pending = m.alt_on && m.th_on;
            if (m.th_pending && !make)      /* no in-between picture is made from the pass in this step */
            {
                th_assemble(m, false);
                m.th_pending = false;
            }
            pw = m.th_pending && !m.pw_b_only;
            pwb = m.th_pending && m.pw_b_only;
        }
        s_laps.lap(L_FINISH);
        const u64 id = vsync_own(readback);
        s_laps.lap(L_OWNSEND);
        if (mid && mid->active)
        {
            Mids &m = *mid;
            if (id)
                notify(id, -1);
            s_laps.lap(L_TELL);
            if (pwb)
            {
                if (!m.pwb_nowait)
                    notify(0, -4);
                th_assemble(m);
                m.pwb_late_step = m.th_late_now;
            }
            m.th_pending = false;
            if (m.busy || m.vw->put_off)
                mid_pictures(pw);
            if (chain)
            {
                s_laps.lap(L_FIN);
                mid_remember(m, m.seg);
                s_laps.lap(L_REMEMBER);
            }
        }
        d->step();
        if (mid)
        {
            mid->next(*d);
            if (check_look)
            {
                exact_at.resize(d->state_bytes());
                mid->whole = mid->whole && d->state_put(exact_at.data());
            }
        }
        if (tex_bytes > tex_keep)
            forget_textures();
        return id;
    }
    u64 vsync_own(bool readback)
    {
        const int sh = d->shown();
        if (fault >= F_LOST)
            plant_end(slot[si].cmd);
        bool work = record();
        if (work)
            n_pic++;
        s_laps.lap(L_OWN);
        u64 id = 0;
        if (readback && sh >= 0)
        {
            const bool same = sh == last_shown && !drawn[sh] && last_id && last_id + MH2GS_READBACKS - 2 > rb_count && !memcmp(last_priv, d->priv, sizeof(last_priv));
            if (same)
                id = last_id;     /* nothing has changed: the picture given last is this one */
            else
            {
                id = ++rb_count;
                Read &r = rb[id % MH2GS_READBACKS];
                wait(r.serial);
                room_for(r);
                scan(slot[si].cmd, u32(sh), r.b.b);
                r.id = id;
                r.serial = serial + 1;
                drawn[sh] = false;
                last_shown = sh;
                last_id = id;
                memcpy(last_priv, d->priv, sizeof(last_priv));
                n_scan++;
                work = true;
            }
        }
        if (work)
        {
            submit();
            open_slot();
            d->restart();
        }
        if (n_vsync % 3600 == 0)
            keep_cache();
        for (int i = 0; i < U_COUNT; i++)
            if (d->unsup[i] && !told[i])
            {
                told[i] = 1;
                log("our own renderer: NOT SUPPORTED: %s (at its VSync %llu)", unsup_name[i], (unsigned long long)n_vsync);
            }
        return id;
    }
    bool get(u64 id, mh2gs_frame *out, bool may_wait, bool *gone)
    {
        Read &r = rb[id % MH2GS_READBACKS];
        *gone = r.id != id || !id;
        if (*gone || (!may_wait && finished() < r.serial))
            return false;
        wait(r.serial);
        out->pixels = r.b.p;
        out->width = r.w;
        out->height = r.h;
        out->stride = r.w * 4;
        out->mode_width = 640;
        out->mode_height = FH;
        return true;
    }

    /* ---- save states ---- */
    size_t state_size() const { return d->block_bytes(); }
    int64_t state_get(u8 *out, size_t cap)
    {
        if (cap < state_size())
            return MH2GS_STATE_TOO_SMALL;
        std::vector<u8> frames(size_t(Decoder::FRAME_BYTES) * 2);
        for (u32 t = 0; t < 2; t++)
            frame_words(t, &frames[size_t(Decoder::FRAME_BYTES) * t]);
        return d->block_put(out, frames.data()) ? int64_t(state_size()) : int64_t(MH2GS_STATE_BUSY);
    }
    int state_set(const u8 *in, size_t len)
    {
        if (const int bad = mh2gs_block::check(in, len, u32(state_size() - mh2gs_block::META)))
            return bad;
        flush();
        wait(serial);
        std::vector<u8> frames(size_t(Decoder::FRAME_BYTES) * 2);
        d->block_take(in, len, frames.data());
        const VkImageAspectFlags c = VK_IMAGE_ASPECT_COLOR_BIT;
        const u8 *f = frames.data();
        for (u32 t = 0; t < 2; t++)
        {
            for (size_t i = 0; i < size_t(FW) * FH; i++, f += 4)
            {
                u16 *p = reinterpret_cast<u16 *>(rdbuf.p) + i * 4;
                p[0] = to_half(1 + (f[0] & 254) / 2048.0);
                p[1] = to_half(1 + f[1] / 1024.0);
                p[2] = to_half(1 + f[2] / 1024.0);
                p[3] = to_half(digits11(f[3] / 255.0));
            }
            VkCommandBuffer cmd = slot[si].cmd;
            to(cmd, one.i, c, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy r = {};
            r.imageSubresource = {c, 0, 0, 1};
            r.imageExtent = {FW, FH, 1};
            after_copies(cmd);
            vkCmdCopyBufferToImage(cmd, rdbuf.b, one.i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
            to(cmd, one.i, c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            to(cmd, color[t].i, c, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            const VkImageBlit b = whole(FW, FH, FW * scale, FH * scale);
            vkCmdBlitImage(cmd, one.i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, color[t].i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_NEAREST);
            to(cmd, color[t].i, c, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            submit();
            wait(serial);
            open_slot();
            pend[t][0] = pend[t][1] = Tiles();
            drawn[t] = true;
        }
        d->restart();
        d->step();
        if (mid)
        {
            mid->forget();
            mid->next(*d);
            mid->whole = false;
        }
        return 0;
    }

    void summary()
    {
        u64 verts = 0;
        const double k = n_pic ? 1.0 / double(n_pic) : 0;
        log("our own renderer: %llu VSyncs, %llu pictures drawn, %llu given out; %.0f draws a picture; %.2f ms a picture recorded and sent (worst %.1f); waited %.2f ms a picture for the card",
            (unsigned long long)n_vsync, (unsigned long long)n_pic, (unsigned long long)n_scan, double(n_draw) * k, ms_draw * k, ms_draw_worst, ms_wait * k);
        if (packs)
            log("our own renderer: textures drawn from the packs: %llu of %llu made; files that could not be used: %llu", (unsigned long long)n_replaced, (unsigned long long)d->n_tex_decode, (unsigned long long)packs->c.bad);
        if (dump)
            log("our own renderer: the game's textures written to files: %llu, there already %llu, failed %llu", (unsigned long long)dump->written.load(), (unsigned long long)dump->there.load(), (unsigned long long)dump->failed.load());
        log("our own renderer: %zu shader pipelines, %.0f ms in all, worst %.1f; %llu textures made, %.0f MB of card memory, let go %llu times; buffers full %llu times; reads by the game %llu",
            pipes.size(), pipe_ms, pipe_worst, (unsigned long long)d->n_tex_decode, double(tex_bytes) / 1048576.0, (unsigned long long)n_forgot, (unsigned long long)n_flush, (unsigned long long)n_reads);
        log("our own renderer: %zu pipelines before the first picture, %.0f ms; the card failed and came back %zu times", n_first, first_ms, back_at.size());
        if (getenv("MH2HW_KEYS"))       /* for mh2hw_first.hpp */
        {
            std::string l;
            for (const auto &x : pipes)
            {
                char b[16];
                snprintf(b, sizeof(b), " %04x", x.first);
                l += b;
                if (l.size() > 480)
                {
                    log("our own renderer: keys:%s", l.c_str());
                    l.clear();
                }
            }
            log("our own renderer: keys:%s", l.c_str());
        }
        if (n_still)
            log("our own renderer: %llu times a frame the game had read back was shown again at the size it was drawn in", (unsigned long long)n_still);
        if (!d->read_eq.empty())
        {
            std::string l;
            for (const auto &x : d->read_eq)
            {
                char b[40];
                snprintf(b, sizeof(b), " 0x%02x%s%s %llu", x.first & 255, x.first & EQ_WRAPS ? " wrapping" : "", x.first & EQ_BY_SIGN ? " by the alpha's sign" : "", (unsigned long long)x.second);
                l += b;
            }
            log("our own renderer: blends that the card's blender does not have, by their equation and how often they were asked for:%s; %llu copies of the frame made for them", l.c_str(), (unsigned long long)n_under);
        }
        if (n_timed)
            log("our own renderer: the card's own time %.3f ms a submission (%llu of them), worst %.2f; %.1f sums brought back to 255 a picture", ms_card / double(n_timed), (unsigned long long)n_timed,
                ms_card_worst, double(n_clamp) * k);
        if (n_scan_timed)
            log("our own renderer: the card's own time for the finished picture and its copy %.3f ms (%llu of them), worst %.2f", ms_scan / double(n_scan_timed), (unsigned long long)n_scan_timed, ms_scan_worst);
        if (!kinds.empty())
        {
            std::vector<std::pair<std::string, Kind>> l(kinds.begin(), kinds.end());
            std::sort(l.begin(), l.end(), [](const std::pair<std::string, Kind> &a, const std::pair<std::string, Kind> &b) { return a.second.passed > b.second.passed; });
            const double f = k / double(FW * scale) / double(FH * scale);
            for (const auto &x : l)
                log("our own renderer: a picture's draws: %6.1f draws, shaded %.3f of the frame, reached it %.3f: %s", double(x.second.draws) * k, double(x.second.shaded) * f, double(x.second.passed) * f, x.first.c_str());
        }
        if (mid)
        {
            const Mids &m = *mid;
            const double kk = m.st.mids ? 1.0 / double(m.st.mids) : 0;
            log("our own renderer: in-between frames: %llu in %llu steps, %llu steps a cut; %.2f ms each on the host's thread to draw and send (worst %.1f), %.2f to read (worst %.1f) on %zu threads, %.2f ms a step waiting for the matcher; "
                "%.3f ms of the card's own time for the draws (worst %.2f)",
                (unsigned long long)m.st.mids, (unsigned long long)m.st.chains, (unsigned long long)m.st.cuts, m.ms_make * kk, m.ms_worst, m.ms_read * kk, m.ms_read_worst, crews,
                m.st.chains ? m.ms_plan / double(m.st.chains) : 0, n_mid_timed ? ms_mid / double(n_mid_timed) : 0, ms_mid_worst);
            if (mid->n_put_off)
                log("our own renderer: the matcher waited in %llu steps and was asked in %llu of them", (unsigned long long)mid->n_put_off, (unsigned long long)mid->n_asked);
            u64 key = 0, memory = 0, old = 0;
            for (const auto &r : m.again)
            {
                key += r->again.n_by_key;
                memory += r->again.n_by_memory;
                old += r->again.n_by_old;
                verts += r->again.n_vertices;
            }
            log("our own renderer: in-between frames: %llu steps begin over an older frame, %llu draw in both frames, larger buffers %llu times, %llu left out because their reading was late, %llu steps in which the game read the frame or that were not read whole",
                (unsigned long long)m.n_kept, (unsigned long long)m.n_both, (unsigned long long)m.n_grown, (unsigned long long)m.n_left, (unsigned long long)m.n_tainted);
            log("our own renderer: the second pass's textures: %llu found by their registers, %llu the step itself did not look up and made from the memory, %llu of those from what the step wrote over later",
                (unsigned long long)key, (unsigned long long)memory, (unsigned long long)old);
            if (check_look)
            {
                log("our own renderer: the second pass's draws held against a reading with a memory of its own: %llu, another texture in %llu", (unsigned long long)m.n_looks, (unsigned long long)m.n_wrong);
                log("our own renderer: the second pass's uploads held against the step's own: %llu, %llu are other ones, in %llu pictures of %llu", (unsigned long long)m.n_ups, (unsigned long long)m.n_ups_other,
                    (unsigned long long)m.n_ups_steps, (unsigned long long)m.st.mids);
            }
#define g door
#define MH2GS_TAKE_PASS_SOURCES
#include "../gs/mh2gs_shared.inc"
            if (m.alt_on)
#define MH2GS_TAKE_PASS_WAITS
#include "../gs/mh2gs_shared.inc"
#undef g
        }
        if (s_laps.on && n_pic)
        {
            double sum = 0;
            for (int i = 0; i < L_COUNT; i++)
                sum += s_laps.sum[i];
            log("our own renderer: the processor's time on the host's thread, %.2f ms a picture of the game's own (waits for other threads' work %.2f of it):", sum * k,
                (s_laps.sum[L_PLAN] + s_laps.sum[L_WAIT] + s_laps.sum[L_VERTS] + s_laps.sum[L_READING] + s_laps.sum[L_WORKER]) * k);
            for (int i = 0; i < L_COUNT; i++)
                log("our own renderer: the processor's time: %6.3f ms, longest %6.2f: %s", s_laps.sum[i] * k, s_laps.most[i], lap_name[i]);
            if (mid)
                log("our own renderer: a picture's vertices: %.0f read a step, %.0f an in-between picture; %.0f KB of stream a step", double(d->n_vertices) * k,
                    mid->st.mids ? double(verts) / double(mid->st.mids) : 0, double(n_stream) * k / 1024);
        }
        u64 all = 0;
        for (int i = 0; i < U_COUNT; i++)
        {
            all += d->unsup[i];
            if (d->unsup[i])
                log("our own renderer: not supported: %s, %llu times", unsup_name[i], (unsigned long long)d->unsup[i]);
        }
        if (!all)
            log("our own renderer: everything the game asked for is supported (0 counted)");
    }
    void close()
    {
        if (life == FINE)
            try
            {
                wait(serial);
                for (u32 i = 0; i < ALL_SLOTS; i++)
                    count_kinds(i);
                keep_cache();
            }
            catch (const Fail &f) { fail(f); }
        summary();
        unmake();
    }
};

Ren *g;

/* The card's next life: tried at once and then a few times a second, for 20 seconds; the card it was for the first ten, then any. A card that fails more than three times in a
 * minute is not asked again. */
void try_again()
{
    const double t = now_ms();
    Ren *const o = g;
    if (o->life != AWAY || t < o->next_try)
        return;
    int lately = 0;
    for (const double b : o->back_at)
        lately += t - b < 60000;
    if (lately >= 3 || t - o->failed_at > 20000)
    {
        o->life = GONE;
        o->log("our own renderer: the card %s: no more pictures", lately >= 3 ? "failed four times within a minute" : "could not be started again in 20 seconds");
        return;
    }
    const std::string name = o->props.deviceName;
    o->unmake();
    std::unique_ptr<Ren> n(new Ren);
    n->follow(*o);
    if (t - o->failed_at >= 10000)
        n->set.card.clear();
    int r = -4;
    try { r = n->make(t - o->failed_at < 10000 ? name : std::string()); }
    catch (const Fail &f) { n->log("our own renderer: not yet: %s (%ld)", f.what, f.v); }
    catch (const std::exception &e) { n->log("our own renderer: not yet: %s", e.what()); }
    if (r)
    {
        n->unmake();
        o->d = std::move(n->d);       /* back to the one that waits */
        o->mid = std::move(n->mid);
        o->adopt();
        o->rd = std::move(n->rd);
        o->blind();
        o->next_try = now_ms() + 300;
        return;
    }
    n->d->no_textures = false;
    n->d->forget_textures();
    n->d->restart();
    n->back_at.push_back(now_ms());
    n->log("our own renderer: the card is back after %.0f ms (%s), at VSync %llu", now_ms() - n->failed_at, n->props.deviceName, (unsigned long long)n->n_vsync);
    delete o;
    g = n.release();
}
#define LIVE (g && g->life == FINE)
#define GUARD(body) try { body } catch (const Fail &f_) { g->fail(f_); } catch (const std::exception &e_) { g->fail(Fail{e_.what(), 0}); }
}

extern "C" MH2GS_API int mh2gs_abi_version(void) { return MH2GS_ABI_VERSION; }

extern "C" MH2GS_API int mh2gs_init(const mh2gs_config *cfg)
{
    if (!cfg || cfg->abi_version != MH2GS_ABI_VERSION)
        return -1;
    const u32 mb = cfg->vram_mb ? cfg->vram_mb : 4;
    if (mb < 4 || mb > 64 || (mb & (mb - 1)))
        return -6;
    if (g)
        g->unmake();
    delete g;
    g = new Ren;
    int r = -4;
    try { r = g->init(*cfg, mb); }
    catch (const Fail &f) { g->log("our own renderer: %s (%ld)", f.what, f.v); }
    catch (const std::exception &e) { g->log("our own renderer: %s", e.what()); }
    if (r)
    {
        g->unmake();
        delete g;
        g = nullptr;
    }
    return r;
}

/* The core's second pass: its records, and what comes outside its windows. */
#define g door
#define MH2GS_TAKE_PASS_ADD
#include "../gs/mh2gs_shared.inc"
#define MH2GS_TAKE_PASS_ENTRIES
#define mh2gs_pass_moment_wait pass_moment_wait
#include "../gs/mh2gs_shared.inc"
#undef mh2gs_pass_moment_wait
#undef g
/* the host asks every half millisecond while a moment is not there: meanwhile the pictures that are read go to the card */
extern "C" MH2GS_API int mh2gs_pass_moment_wait(uint32_t al, uint32_t us)
{
    between();
    return pass_moment_wait(al, us);
}

extern "C" MH2GS_API void mh2gs_gif(uint32_t path, const void *data, size_t bytes)
{
    if (!g)
        return;
    s_laps.start();
#define MH2GS_TAKE_PASS_GIF
#include "../gs/mh2gs_shared.inc"
    s_laps.lap(L_ASIDE);
    g->d->gif(path, static_cast<const u8 *>(data), bytes & ~size_t(15));      /* with the card away too: what the game uploads it sends once */
    s_laps.lap(L_READ);
    g->n_stream += bytes;
    if (g->mid && g->mid->active)
        g->mid->cap.gif(path, data, bytes);
    s_laps.lap(L_CAPTURE);
}

extern "C" MH2GS_API void mh2gs_priv_write(uint32_t addr, uint64_t value)
{
    if (!g)
        return;
#define MH2GS_TAKE_PASS_PRIV
#include "../gs/mh2gs_shared.inc"
    g->d->write_priv(addr, value);
    if (g && g->mid && g->mid->active)
        g->mid->cap.priv(addr, value);
}

extern "C" MH2GS_API uint64_t mh2gs_vsync(uint32_t field, int readback)
{
    (void)field;
    if (!g)
        return 0;
    g->n_vsync++;
    if (g->life == AWAY)
        try_again();
    if (LIVE)
        GUARD(return g->vsync(readback != 0);)
    g->d->restart();
    g->d->step();
    if (g->mid)       /* the card is away: the next step has none before it */
    {
        g->mid->forget();
        g->mid->next(*g->d);
        g->mid->whole = false;
    }
    return 0;
}

extern "C" MH2GS_API int mh2gs_get_frame(uint64_t id, mh2gs_frame *out)
{
    bool gone = false;
    if (LIVE && out)
        GUARD(return g->get(id, out, true, &gone);)
    return 0;
}

extern "C" MH2GS_API int mh2gs_frame_poll(uint64_t id, mh2gs_frame *out)
{
    bool gone = false;
    if (LIVE && out)
        GUARD(const bool ok = g->get(id, out, false, &gone); return gone ? -1 : ok;)
    return -1;
}

extern "C" MH2GS_API void mh2gs_read_fifo(void *dst, uint32_t qwords)
{
    const size_t want = size_t(qwords) * 16;
    size_t n = 0;
    if (g && g->rd_at < g->rd.size())
    {
        n = std::min(want, g->rd.size() - g->rd_at);
        memcpy(dst, &g->rd[g->rd_at], n);
        g->rd_at += n;
    }
    memset(static_cast<u8 *>(dst) + n, 0, want - n);
}

extern "C" MH2GS_API void mh2gs_shutdown(void)
{
    if (g)
        g->close();
    s_door.mid = nullptr;
    delete g;
    g = nullptr;
}

extern "C" MH2GS_API void mh2gs_interp_status_get(mh2gs_interp_status *out)
{
    if (g && g->mid)
        *out = g->mid->st;
    else
    {
        memset(out, 0, sizeof(*out));
        out->state = 4;   /* could not be made */
    }
}
extern "C" MH2GS_API void mh2gs_interp_set_alphas(const double *alphas, uint32_t n)
{
    if (g && g->mid && (alphas || !n))
        g->mid->alphas.assign(alphas, alphas + std::min<u32>(n, MH2GS_MAX_MIDS));
}
extern "C" MH2GS_API uint32_t mh2gs_interp_mids(uint64_t *ids, uint32_t cap)
{
    if (!g || !g->mid || !ids)
        return 0;
    const u32 n = std::min<u32>(cap, u32(g->mid->ids.size()));
    std::copy(g->mid->ids.begin(), g->mid->ids.begin() + n, ids);
    return n;
}
extern "C" MH2GS_API void mh2gs_interp_stop(void)
{
    if (!g || !g->mid || !g->mid->active)
        return;
    g->mid->forget();
    g->mid->active = false;
    g->mid->st.state = 3;
}
extern "C" MH2GS_API int mh2gs_interp_resume(void)
{
    if (!g || !g->mid || g->mid->active)
        return 0;
    Mids::forget_pass(*g->mid);
    g->mid->active = true;   /* what comes until the next VSync is not a whole step (Mids::whole is false since forget) */
    g->mid->whole = false;
    g->mid->st.state = 1;
    return 1;
}
extern "C" MH2GS_API void mh2gs_set_notify(mh2gs_notify_fn fn, void *user)
{
    s_notify = fn;
    s_notify_user = user;
}
/* The labels: what the matcher pairs the game's draws by. */
#define MIDS (g && g->mid && g->mid->active)
extern "C" MH2GS_API void mh2gs_camera(const float *m)
{
    if (MIDS && m)
        g->mid->cap.camera(m);
}
extern "C" MH2GS_API void mh2gs_model(uint32_t handle, uint32_t flags, uint32_t prog, const float *world, const float *cam, uint32_t site, uint32_t owner)
{
    if (MIDS && (!handle || (world && cam)))
        g->mid->cap.model(handle, flags, prog, world, cam, site, owner);
}
extern "C" MH2GS_API void mh2gs_anchor(uint32_t id, const float *point, const float *cam)
{
    if (MIDS && (!id || (point && cam)))
        g->mid->cap.anchor(id, point, cam);
}

extern "C" MH2GS_API size_t mh2gs_state_size(void) { return LIVE ? g->state_size() : 0; }
extern "C" MH2GS_API int64_t mh2gs_state_get(void *dst, size_t cap)
{
    if (LIVE)
        GUARD(return g->state_get(static_cast<u8 *>(dst), cap);)
    return MH2GS_STATE_NO_RENDERER;
}
extern "C" MH2GS_API int mh2gs_state_set(const void *src, size_t len)
{
    if (LIVE)
        GUARD(return g->state_set(static_cast<const u8 *>(src), len);)
    return MH2GS_STATE_NO_RENDERER;
}

/* How the card is: 0 fine, 1 away (it failed, and is being started again; the pictures go on when it is back), 2 gone for good. *times: how often it came back. */
/* The size of the finished pictures from the next VSync on: the picture's own in the window, filtered to it by the sharp filter (its edge A), or, A 0, as the window's device would (between
 * the four nearest), and that only when the picture gets smaller by it; or 0, 0: as they are drawn. */
extern "C" MH2GS_API void mh2hw_fit(uint32_t w, uint32_t h, float a)
{
    if (!g)
        return;
    try { g->fit(w, h, a); }
    catch (const Fail &f) { g->fail(f); }
}
extern "C" MH2GS_API int mh2hw_health(uint32_t *times)
{
    if (times)
        *times = g ? uint32_t(g->back_at.size()) : 0;
    return g ? int(g->life) : 0;
}

