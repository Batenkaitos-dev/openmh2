/*
 * The window and the presentation: the GS thread submits each scanned-out picture,
 * and the main thread draws the latest one with SDL's renderer, at 4:3 and
 * letterboxed into the window (at 16:9 while widescreen is on and no movie plays). F11 or Alt+Enter: borderless fullscreen,
 * with VSync on there (a window's compositor shows whole pictures, so VSync
 * stays off in a window), unless --vsync or the setting vsync says on or off.
 * The core's VBlanks pace the game, never the display.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hfr.h"
#include "mh2host.h"
#include "scale.h"

uint32_t g_present_event;
#define HFR_QUEUE 12
#define HF_AHEAD 3   /* frames the window's device has before their time (hf_ahead) */

static struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_Mutex *mu;
    unsigned char *pixels;   /* the latest picture, RGBA8, width * 4 a row */
    uint32_t width, height;
    size_t cap;
    int fresh;
    int shown;
    int movie;   /* the latest picture is a movie one */
    int have;                       /* a picture has arrived (the window can be drawn again with it) */
    /* the picture's scaling to the window (scale.h): smooth (the GPU's bilinear filter), sharp (the processor's cubic filter,
     * into a texture of the picture's size in the window) or whole (nearest, a whole multiple of the picture's width) */
    int sc_mode, sc_strength, sc_workers;
    unsigned char *sc_src;          /* sharp: a copy of the picture being filtered (the GS thread goes on) */
    size_t sc_srccap;
    uint32_t sc_w, sc_h;
    int sc_new;                     /* the copy is a picture not yet filtered */
    unsigned char *sc_out;          /* the filtered picture, RGBA8 */
    size_t sc_outcap;
    SDL_Texture *sc_tex;
    int sc_dw, sc_dh;               /* its size */
    int typing;                     /* the USB keyboard types (keyboard.c) */
    char freecam[160];              /* the freecam's line (freecam.c), empty: it is off */
    char pace[60];                  /* the pause's or fast-forward's words (pace.c), empty: none */
    int dirty;                      /* the window is drawn again with the picture it has */
    char fctitle[100];              /* what the title says of it: FREECAM, FREECAM (PAUSED, 3 steps), PHOTO */
    char typing_note[100];          /* its line over the picture */
    char title_status[200];         /* a status of the host's, in the title */
    char note[200];                 /* a note for a few seconds (the save states'), over the picture and in the title */
    Uint64 note_until;
    int note_in_title;
    /* 60, 120 and 144 (hfr.h): the GS thread queues pictures with the time each is for, and the
     * main thread shows, for each refresh, the picture of greatest time not over that refresh's time plus half a period */
    struct {
        int on;
        int rate;                    /* the rate chosen */
        struct Slot {
            unsigned char *px;
            size_t cap;
            uint32_t w, h;
            uint64_t tau;
            int used, real;
            int busy;                /* the main thread reads px (hf_ahead): neither written nor taken for another frame */
            int tex;                 /* its frame is in ahead[tex - 1]; 0: in none */
        } slot[HFR_QUEUE];
        int early;                   /* frames go to the window's device before their time (present_ahead) */
        struct {
            SDL_Texture *t;
            int used;
        } ahead[HF_AHEAD];
        int given;                   /* the frame chosen is in pr.texture already */
        SDL_AtomicU32 fit;           /* the scaling is the renderer's: the picture's size in the window, its width in the upper half (present_fit); 0: this program scales */
        double refresh_ns;           /* the display's refresh period */
        int divider;                 /* one picture every divider-th refresh */
        int display_index, hz_given;   /* the window's display (its place in SDL's list; -1 none); the rate given (MH2_DISPLAY_HZ), not read */
        uint32_t display_last;       /* the window's display at the last look at the rate (SDL's display id; 0 none) */
        double hz_read;              /* the rate the window's display reports */
        double grid_ref;             /* the time of a refresh (the return of a present that waited), ns of SDL_GetTicksNS; 0: none yet */
        double next;                 /* the refresh the next present is for */
        double pick_at;              /* when to choose and draw it */
        uint64_t shown_tau;
        uint64_t t_check;            /* the next look at the display's refresh rate */
        double last_ret;             /* the return time of the last present (the statistics) */
        double t0;                   /* before the present now going on */
        int blocking;                /* the last present waited for a refresh */
        int vs_dirty;                /* apply_vsync again (the rate changed) */
        uint64_t n_present, n_blocked;
        uint64_t n_old_q, n_old_pick;   /* pictures older than the one shown, dropped at the queue and at the choice (hfr_queue_take, hfr_pick) */
    } hf;
} pr;

static void apply_vsync(bool fullscreen)
{
    /* auto: on in fullscreen; at 60, 120 and 144 also in a window (the timed presenter waits for the refresh in its own loop) */
    int on = g_cfg.vsync < 0 ? (fullscreen || pr.hf.on) : g_cfg.vsync;
    if (pr.renderer)
        SDL_SetRenderVSync(pr.renderer, on ? 1 : 0);
}

static void set_fullscreen(bool on)
{
    if (!pr.window)
        return;
    SDL_SetWindowFullscreen(pr.window, on);
    apply_vsync(on);
    host_log("%s", on ? "fullscreen" : "windowed");
    if (on)
        SDL_HideCursor();
    else
        SDL_ShowCursor();
}

/* Before a message box: a box over a fullscreen window may not be seen. */
void present_leave_fullscreen(void)
{
    if (pr.window && (SDL_GetWindowFlags(pr.window) & SDL_WINDOW_FULLSCREEN))
        set_fullscreen(false);
}


int present_init(void)
{
    g_present_event = SDL_RegisterEvents(1);
    pr.mu = SDL_CreateMutex();
    SDL_WindowFlags wflags = SDL_WINDOW_RESIZABLE;
    int win_w = 960, win_h = 720;
    pr.window = SDL_CreateWindow(MH2_WINDOW_TITLE, win_w, win_h, wflags);
    if (!pr.window) {
        host_log("SDL_CreateWindow: %s", SDL_GetError());
        return -1;
    }
    pr.renderer = SDL_CreateRenderer(pr.window, NULL);
    if (!pr.renderer) {
        host_log("SDL_CreateRenderer: %s", SDL_GetError());
        return -1;
    }
    host_log("renderer: %s", SDL_GetRendererName(pr.renderer));
    pr.sc_mode = SCALE_SMOOTH;
    pr.sc_strength = 2;
    if (g_cfg.scaling && *g_cfg.scaling) {
        int m = scale_mode_of(g_cfg.scaling);
        if (m < 0)
            host_log("scaling: %s is not smooth, sharp or whole: smooth", g_cfg.scaling);
        else
            pr.sc_mode = m;
    }
    if (g_cfg.sharpness && *g_cfg.sharpness) {
        int s = scale_strength_of(g_cfg.sharpness);
        if (s < 0)
            host_log("sharpness: %s is not low, medium or high: medium", g_cfg.sharpness);
        else
            pr.sc_strength = s;
    }
    pr.sc_workers = SDL_GetNumLogicalCPUCores() - 1;
    if (pr.sc_workers > 3)
        pr.sc_workers = 3;
    if (pr.sc_workers < 0)
        pr.sc_workers = 0;
    if (pr.sc_mode != SCALE_SMOOTH)
        host_log("scaling: %s%s%s", g_cfg.scaling, pr.sc_mode == SCALE_SHARP ? ", sharpness " : "",
                 pr.sc_mode == SCALE_SHARP ? (pr.sc_strength == 1 ? "low" : pr.sc_strength == 2 ? "medium" : "high") : "");
    apply_vsync(false);
    SDL_SetRenderDrawColor(pr.renderer, 0, 0, 0, 255);
    SDL_RenderClear(pr.renderer);
    SDL_RenderPresent(pr.renderer);
    if (g_cfg.fullscreen)
        set_fullscreen(true);
    return 0;
}

/* The window's title: the host's status, and "typing" while the keyboard is the game's USB keyboard. */
static void retitle(void)
{
    char t[400];
    int n = snprintf(t, sizeof(t), "%s", MH2_WINDOW_TITLE);
    if (pr.title_status[0])
        n += snprintf(t + n, sizeof(t) - (size_t)n, " - %s", pr.title_status);
    if (pr.typing)
        n += snprintf(t + n, sizeof(t) - (size_t)n, " - %s", pr.typing_note);
    if (pr.freecam[0])
        n += snprintf(t + n, sizeof(t) - (size_t)n, " - %s", pr.fctitle[0] ? pr.fctitle : "FREECAM");
    if (pr.pace[0])
        n += snprintf(t + n, sizeof(t) - (size_t)n, " - %s", pr.pace);
    pr.note_in_title = pr.note[0] && SDL_GetTicks() < pr.note_until;
    if (pr.note_in_title)
        snprintf(t + n, sizeof(t) - (size_t)n, " - %s", pr.note);
    if (pr.window)
        SDL_SetWindowTitle(pr.window, t);
}

void present_set_typing(int on, const char *toggle_key)
{
    pr.typing = on;
    snprintf(pr.typing_note, sizeof(pr.typing_note), "USB keyboard: typing (%s plays)", toggle_key);
    retitle();
}

/* The freecam's line, over the picture's bottom right while it is on, and FREECAM in the title. */
void present_set_freecam(const char *line, const char *title)
{
    snprintf(pr.freecam, sizeof(pr.freecam), "%s", line ? line : "");
    snprintf(pr.fctitle, sizeof(pr.fctitle), "%s", title ? title : "");
    retitle();
}

/* The pause's or fast-forward's words (pace.c): top left over the picture, and in the title. The picture is drawn again with them. */
void present_set_pace(const char *line)
{
    snprintf(pr.pace, sizeof(pr.pace), "%s", line ? line : "");
    pr.dirty = 1;
    retitle();
}

/* The window's device was started again (the driver's reset) and its textures are gone, or it is lost: then the renderer is made again, tried once a second from
 * present_draw. The picture in hand is given to it once more, so a paused game has its picture too. */
void present_device_reset(int lost)
{
    if (pr.texture)
        SDL_DestroyTexture(pr.texture);
    if (pr.sc_tex)
        SDL_DestroyTexture(pr.sc_tex);
    pr.texture = pr.sc_tex = NULL;
    SDL_LockMutex(pr.mu);
    for (int i = 0; i < HFR_QUEUE; i++)
        pr.hf.slot[i].tex = 0;
    pr.hf.given = 0;
    for (int i = 0; i < HF_AHEAD; i++) {
        if (pr.hf.ahead[i].t)
            SDL_DestroyTexture(pr.hf.ahead[i].t);
        pr.hf.ahead[i].t = NULL;
        pr.hf.ahead[i].used = 0;
    }
    SDL_UnlockMutex(pr.mu);
    if (lost && pr.renderer) {
        SDL_DestroyRenderer(pr.renderer);
        pr.renderer = NULL;
    }
    if (!pr.renderer) {
        static Uint64 next;
        if (!pr.window || SDL_GetTicks() < next)
            return;
        next = SDL_GetTicks() + 1000;
        pr.renderer = SDL_CreateRenderer(pr.window, NULL);
        if (!pr.renderer)
            return;
        apply_vsync((SDL_GetWindowFlags(pr.window) & SDL_WINDOW_FULLSCREEN) != 0);
    }
    host_log("the window's graphics device was started again (%s)", SDL_GetRendererName(pr.renderer));
    SDL_LockMutex(pr.mu);
    pr.fresh |= pr.have;
    SDL_UnlockMutex(pr.mu);
    pr.dirty = 1;
}

/* The window changed (shown again, resized), or a line did: draw the picture it has once more. */
void present_dirty(void)
{
    pr.dirty = 1;
}

/* The freecam looks with the mouse: relative mode (the pointer hidden and held), or the pointer again. */
void present_relative_mouse(int on)
{
    if (pr.window)
        SDL_SetWindowRelativeMouseMode(pr.window, on != 0);
}

/* A note (a save state's result): over the picture and in the title for four seconds. */
void present_note(const char *msg)
{
    snprintf(pr.note, sizeof(pr.note), "%s", msg);
    pr.note_until = SDL_GetTicks() + 4000;
    pr.dirty = 1;
    retitle();
}


static void draw_osd_line(float x, float y, float scale, const char *text)
{
    SDL_FRect bg = {x - 2 * scale, y - 2 * scale, (float)strlen(text) * 8.0f * scale + 4 * scale, 12.0f * scale};
    SDL_SetRenderDrawBlendMode(pr.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(pr.renderer, 0, 0, 0, 170);
    SDL_RenderFillRect(pr.renderer, &bg);
    SDL_SetRenderScale(pr.renderer, scale, scale);
    SDL_SetRenderDrawColor(pr.renderer, 255, 255, 120, 255);
    SDL_RenderDebugText(pr.renderer, x / scale, y / scale, text);
    SDL_SetRenderScale(pr.renderer, 1.0f, 1.0f);
}
void present_toggle_fullscreen(void)
{
    if (pr.window)
        set_fullscreen(!(SDL_GetWindowFlags(pr.window) & SDL_WINDOW_FULLSCREEN));
}

/* ---- 120 and 144 frames per second ---- */

#ifdef _WIN32
#include <windows.h>
typedef HANDLE(WINAPI *AvSetFn)(LPCWSTR, LPDWORD);
#ifndef PROCESS_POWER_THROTTLING_EXECUTION_SPEED
#define PROCESS_POWER_THROTTLING_EXECUTION_SPEED 0x1
#endif
#ifndef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 0x4
#endif
#endif

/* The two threads that keep the game's time (the GS thread, which makes the pictures, and the main thread, which shows them) run first on a busy
 * machine: a thread at the normal priority waits a time slice (up to 15 ms) when another program uses all the cores, and a picture that is
 * ready on time is shown a refresh late. Raised priority; on Windows also the "Games" class of the multimedia scheduler (a share of the
 * time reserved for it), and the process is excluded from the power throttling that gives a window that is not in front a coarse timer
 * and the efficiency cores (Windows 11). MH2_RT=0 (development builds) leaves it all as it is. */
void host_realtime_thread(void)
{
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH);
#ifdef _WIN32
    static int process_done;
    if (!process_done) {
        process_done = 1;
        typedef struct {
            ULONG Version;
            ULONG ControlMask;
            ULONG StateMask;
        } Throttle;
        typedef BOOL(WINAPI * SetProcInfo)(HANDLE, int, LPVOID, DWORD);
        HMODULE k = GetModuleHandleW(L"kernel32.dll");
        SetProcInfo fn = k ? (SetProcInfo)(void *)GetProcAddress(k, "SetProcessInformation") : NULL;
        if (fn) {
            Throttle t = {1, PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0};
            fn(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &t, sizeof(t));
        }
    }
    HMODULE av = LoadLibraryW(L"avrt.dll");
    AvSetFn set = av ? (AvSetFn)(void *)GetProcAddress(av, "AvSetMmThreadCharacteristicsW") : NULL;
    if (set) {
        DWORD idx = 0;
        set(L"Games", &idx);
    }
#endif
}

static double hf_now(void)
{
    return (double)SDL_GetTicksNS();
}

/* The display's refresh period: the window's display, or 60 Hz when SDL cannot say. Main thread. */
static void hf_refresh_update(void)
{
    double hz = 0;
    pr.hf.display_last = 0;
    if (pr.window) {
        SDL_DisplayID d = SDL_GetDisplayForWindow(pr.window);
        pr.hf.display_last = (uint32_t)d;
        const SDL_DisplayMode *m = d ? SDL_GetCurrentDisplayMode(d) : NULL;
        if (m && m->refresh_rate > 20.0f)
            hz = (double)m->refresh_rate;
        int nd = 0, idx = -1;
        SDL_DisplayID *ids = SDL_GetDisplays(&nd);
        for (int i = 0; ids && i < nd; i++)
            if (ids[i] == d)
                idx = i;
        SDL_free(ids);
        pr.hf.display_index = idx;
    }
    if (hz <= 0)
        hz = 60.0;
    pr.hf.hz_read = hz;
    pr.hf.hz_given = hz != pr.hf.hz_read;
    SDL_LockMutex(pr.mu);
    pr.hf.refresh_ns = 1e9 / hz;
    pr.hf.divider = pr.hf.rate > 0 && pr.hf.rate <= 60 ? 1 : hfr_divider(hz, pr.hf.rate > 0 ? pr.hf.rate : 120);   /* 60: every refresh looks for the picture of its time */
    SDL_UnlockMutex(pr.mu);
    pr.hf.t_check = SDL_GetTicksNS() + 2000000000ull;
}

/* Every frame that leaves its slot does it here: the texture it had is free again. The mutex is held. */
static void slot_clear(struct Slot *sl)
{
    if (sl->tex)
        pr.hf.ahead[sl->tex - 1].used = 0;
    sl->tex = 0;
    sl->used = 0;
}

/* The timed presenter on (RATE 60, 120 or 144) or off (0: one picture as it comes, at 30). */
void present_hfr(int rate)
{
    if (!pr.mu)
        return;
    SDL_LockMutex(pr.mu);
    pr.hf.rate = rate;
    pr.hf.on = rate >= 60;
    if (!pr.hf.on)
        for (int i = 0; i < HFR_QUEUE; i++)
            slot_clear(&pr.hf.slot[i]);
    pr.hf.pick_at = 0;
    pr.hf.t_check = 0;
    pr.hf.vs_dirty = 1;   /* the main thread applies VSync again */
    SDL_UnlockMutex(pr.mu);
}

/* The refresh grid for the GS thread plan: the time of a refresh (ns of SDL_GetTicksNS), the display period and the divider. 0: no present has waited for a refresh yet. */
int present_grid(double *ref_ns, double *refresh_ns, int *divider)
{
    if (!pr.mu)
        return 0;
    SDL_LockMutex(pr.mu);
    int ok = pr.hf.grid_ref > 0;
    *ref_ns = pr.hf.grid_ref;
    *refresh_ns = pr.hf.refresh_ns > 0 ? pr.hf.refresh_ns : 1e9 / 60.0;
    *divider = pr.hf.divider > 0 ? pr.hf.divider : 1;
    SDL_UnlockMutex(pr.mu);
    return ok;
}

/* The display refresh rate as last read (Hz). */
double present_refresh_hz(void)
{
    return pr.hf.refresh_ns > 0 ? 1e9 / pr.hf.refresh_ns : 60.0;
}

/* The frame rate's lines (gs.c): the window's display (its place in SDL's list, -1 none), the rate in use and the rate read there, whether
 * it was given (not read), and the divider; and the pictures older than the one shown that were dropped, at the queue and at the choice. */
void present_display(int *index, double *hz, double *hz_read, int *given, int *divider)
{
    *index = pr.hf.display_index;
    *hz = present_refresh_hz();
    *hz_read = pr.hf.hz_read;
    *given = pr.hf.hz_given;
    *divider = pr.hf.divider > 0 ? pr.hf.divider : 1;
}

void present_drops(uint64_t *at_queue, uint64_t *at_choice)
{
    *at_queue = pr.hf.n_old_q;
    *at_choice = pr.hf.n_old_pick;
}

/* A picture for the time TAU_NS (SDL_GetTicksNS): the real one of a game frame, or an in-between one. A real picture takes away the in-between ones of times after it. */
void present_queue(const void *pixels, uint32_t width, uint32_t height, uint32_t stride, uint64_t tau_ns, int real)
{
    if (!pr.mu || !width || !height)
        return;
    SDL_LockMutex(pr.mu);
    if (!pr.hf.on) {
        SDL_UnlockMutex(pr.mu);
        return;
    }
    {   /* a picture not later than the one shown would take the window back in time: dropped, and the picture shown stays */
        int take = hfr_queue_take(tau_ns, pr.hf.shown_tau);
        if (take <= 0) {
            pr.hf.n_old_q += take < 0;
            SDL_UnlockMutex(pr.mu);
            return;
        }
    }
    if (real)
        for (int i = 0; i < HFR_QUEUE; i++)
            if (pr.hf.slot[i].used && pr.hf.slot[i].tau > tau_ns)
                slot_clear(&pr.hf.slot[i]);
    int k = -1;
    for (int i = 0; i < HFR_QUEUE && k < 0; i++)
        if (!pr.hf.slot[i].used && !pr.hf.slot[i].busy)
            k = i;
    if (k < 0)   /* full: the oldest goes */
        for (int i = 0; i < HFR_QUEUE; i++)
            if (!pr.hf.slot[i].busy && (k < 0 || pr.hf.slot[i].tau < pr.hf.slot[k].tau))
                k = i;
    struct Slot *sl = &pr.hf.slot[k];
    slot_clear(sl);
    size_t need = (size_t)width * height * 4;
    if (need > sl->cap) {
        unsigned char *p = realloc(sl->px, need);
        if (!p) {
            SDL_UnlockMutex(pr.mu);
            return;
        }
        sl->px = p;
        sl->cap = need;
    }
    for (uint32_t y = 0; y < height; y++)
        memcpy(sl->px + (size_t)y * width * 4, (const unsigned char *)pixels + (size_t)y * stride, (size_t)width * 4);
    sl->w = width;
    sl->h = height;
    sl->tau = tau_ns;
    sl->real = real;
    sl->used = 1;
    const int wake = pr.hf.early;
    SDL_UnlockMutex(pr.mu);
    if (wake) {   /* the main thread gives it to the window's device now, not when its wait is over */
        SDL_Event e;
        memset(&e, 0, sizeof(e));
        e.type = g_present_event;
        SDL_PushEvent(&e);
    }
}

/* Frames go to the window's device before their time (ON; our own renderer's). At 4x a frame is 18 MB: handed over at its choice, 2.4 ms before its refresh on a display of 165 Hz, it came a
 * refresh late every time, and the window showed 82 frames a second of the 165 that were made. */
void present_ahead(int on)
{
    pr.hf.early = on;
}

int present_fit(uint32_t *w, uint32_t *h, float *edge)
{
    const uint32_t v = SDL_GetAtomicU32(&pr.hf.fit);
    *w = v >> 16;
    *h = v & 0xFFFF;
    *edge = pr.sc_mode == SCALE_SHARP ? (float)scale_edge(pr.sc_strength) : 0.0f;
    return v != 0;
}

/* Has a frame of W x H come filtered to its size in the window? */
static int fitted(uint32_t w, uint32_t h)
{
    return w && (w << 16 | h) == SDL_GetAtomicU32(&pr.hf.fit);
}

/* The largest area of the window with the picture's shape, centred: 4:3 (a TV's), or 16:9 while the widescreen setting is on and no movie is shown (the movies keep their 4:3, pillarboxed
 * in the wide window). WHOLE: its corners on whole pixels. */
static SDL_FRect picture_area(int movie, int whole)
{
    int ow = 0, oh = 0;
    SDL_GetCurrentRenderOutputSize(pr.renderer, &ow, &oh);
    SDL_FRect dst = {0, 0, (float)ow, (float)oh};
    const int aw = g_cfg.widescreen && !movie ? 16 : 4, ah = g_cfg.widescreen && !movie ? 9 : 3;
    if (ow * ah > oh * aw) {
        dst.w = (float)oh * (float)aw / (float)ah;
        dst.x = ((float)ow - dst.w) / 2.0f;
    } else {
        dst.h = (float)ow * (float)ah / (float)aw;
        dst.y = ((float)oh - dst.h) / 2.0f;
    }
    if (whole) {
        dst.x = (float)(int)(dst.x + 0.5f);
        dst.y = (float)(int)(dst.y + 0.5f);
        dst.w = (float)(int)(dst.w + 0.5f);
        dst.h = (float)(int)(dst.h + 0.5f);
    }
    return dst;
}

#ifdef _WIN32
#define COBJMACROS
#include <d3d11.h>
#include <dxgi1_3.h>
#endif


/* What the window's device was told so far begins now. SDL copies into a texture with commands that Direct3D keeps until the next present, and the copy would begin only then. */
static void device_flush(void)
{
#ifdef _WIN32
    ID3D11Device *d = SDL_GetPointerProperty(SDL_GetRendererProperties(pr.renderer), SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, NULL);
    ID3D11DeviceContext *c = NULL;
    if (d)
        ID3D11Device_GetImmediateContext(d, &c);
    if (c) {
        ID3D11DeviceContext_Flush(c);
        ID3D11DeviceContext_Release(c);
    }
#endif
}


static SDL_Texture *frame_texture(SDL_Texture *t, uint32_t w, uint32_t h)
{
    if (t && (t->w != (int)w || t->h != (int)h)) {
        SDL_DestroyTexture(t);
        t = NULL;
    }
    if (!t) {
        t = SDL_CreateTexture(pr.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, (int)w, (int)h);
        if (t) {
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        }
    }
    return t;
}

/* The next frame that the window's device does not have yet goes into a texture of its own; the choice (hf_pick) then only draws it. Not a frame that the sharp scaling has to filter on the
 * processor first. Main thread; the mutex NOT held: the copy takes over a millisecond, and the GS thread goes on. */
static void hf_ahead(void)
{
    if (!pr.hf.early || !pr.hf.on || !pr.renderer)
        return;
    int k = -1, a = -1;
    SDL_LockMutex(pr.mu);
    for (int i = 0; i < HF_AHEAD && a < 0; i++)
        if (!pr.hf.ahead[i].used)
            a = i;
    if (a >= 0)
        for (int i = 0; i < HFR_QUEUE; i++) {
            const struct Slot *s = &pr.hf.slot[i];
            if (s->used && !s->tex && s->tau > pr.hf.shown_tau && (pr.sc_mode != SCALE_SHARP || fitted(s->w, s->h)) && (k < 0 || s->tau < pr.hf.slot[k].tau))
                k = i;
        }
    if (k >= 0)
        pr.hf.slot[k].busy = 1;
    SDL_UnlockMutex(pr.mu);
    if (k < 0)
        return;
    struct Slot *sl = &pr.hf.slot[k];
    const uint64_t tau = sl->tau;
    SDL_Texture *t = pr.hf.ahead[a].t = frame_texture(pr.hf.ahead[a].t, sl->w, sl->h);
    const int ok = t && SDL_UpdateTexture(t, NULL, sl->px, (int)sl->w * 4);
    if (ok)
        device_flush();
    SDL_LockMutex(pr.mu);
    sl->busy = 0;
    if (ok && sl->used && sl->tau == tau) {   /* (a real frame may have taken it away meanwhile) */
        sl->tex = a + 1;
        pr.hf.ahead[a].used = 1;
    }
    SDL_UnlockMutex(pr.mu);
}

/* The main loop wait for events, in ms: it ends in time for the next picture. */
int present_wait_ms(void)
{
    if (!pr.hf.on || !pr.hf.pick_at)
        return 4;
    double d = (pr.hf.pick_at - hf_now()) / 1e6 - 1.3;
    return d < 0 ? 0 : d > 4 ? 4 : (int)d;
}

/* Is it time to choose and draw a picture? Chooses it: the picture goes into pr.pixels (swapped, not copied) and fresh is set. Called
 * with the mutex NOT held; returns 1 when present_draw goes on to draw (a new picture, or a redraw that was asked for). */
static int hf_pick(void)
{
    double now = hf_now();
    /* the window's display looked at once a pick (a call that goes on to choose a picture): moved to another display, its rate is read at once */
    /* The last stretch before a choice is waited for here: the loop of the window's events waits in whole milliseconds, so it would go round from 2.3 ms to 1.3 ms before the choice, 165 times a
     * second. Most of the stretch is slept (MH2_PASS_SPIN=1, development: as before). */
    enum { spin = 0 };
    const int sleeps = pr.hf.early || !spin;
    const double last = sleeps ? 2.3e6 : 1.3e6;
    const int picks = !pr.hf.pick_at || pr.hf.pick_at - now < last;
    const uint32_t disp = picks && pr.window ? (uint32_t)SDL_GetDisplayForWindow(pr.window) : pr.hf.display_last;
    if (hfr_refresh_due(now, (double)pr.hf.t_check, pr.hf.refresh_ns, disp, pr.hf.display_last))
        hf_refresh_update();
    const double rd = pr.hf.refresh_ns, R = rd * pr.hf.divider;
    const double margin = 2.5e6 < 0.4 * R ? 2.5e6 : 0.4 * R;
    if (!pr.hf.pick_at) {
        pr.hf.next = now + R;
        pr.hf.pick_at = pr.hf.next - margin;
    }
    if (now < pr.hf.pick_at) {
        if (!hfr_look(now, pr.hf.pick_at, last)) {   /* (a redraw that was asked for waits for the choice too) */
            if (pr.hf.pick_at - now > 2.0e6)
                hf_ahead();
            return 0;
        }
        if (sleeps && pr.hf.pick_at - now > 0.4e6) {
            SDL_DelayNS((Uint64)(pr.hf.pick_at - now - 0.3e6));
            now = hf_now();
        }
        if (now < pr.hf.pick_at)   /* with the precise timer, which keeps the processor busy */
            SDL_DelayPrecise((Uint64)(pr.hf.pick_at - now));
    }
    SDL_LockMutex(pr.mu);
    uint64_t qt[HFR_QUEUE];
    int qu[HFR_QUEUE];
    for (int i = 0; i < HFR_QUEUE; i++) {
        qt[i] = pr.hf.slot[i].tau;
        qu[i] = pr.hf.slot[i].used;
    }
    uint32_t drop = 0;
    int older = 0;
    const int chosen = hfr_pick(qt, qu, HFR_QUEUE, pr.hf.next + R / 2.0, pr.hf.shown_tau, &drop, &older);   /* never one older than the picture shown */
    pr.hf.n_old_pick += (uint64_t)older;
    for (int i = 0; i < HFR_QUEUE; i++)
        if (drop >> i & 1u) {
            slot_clear(&pr.hf.slot[i]);
        }
    int draw = 0;
    if (chosen >= 0) {
        struct Slot *sl = &pr.hf.slot[chosen];
        if (sl->tau != pr.hf.shown_tau) {
            unsigned char *tp = pr.pixels;
            size_t tc = pr.cap;
            pr.pixels = sl->px;
            pr.cap = sl->cap;
            sl->px = tp;
            sl->cap = tc;
            pr.width = sl->w;
            pr.height = sl->h;
            pr.movie = 0;
            pr.fresh = 1;
            pr.hf.shown_tau = sl->tau;
            draw = 1;
            pr.hf.given = sl->tex != 0;
            if (sl->tex) {   /* the device has it: the two textures change places */
                SDL_Texture *t = pr.hf.ahead[sl->tex - 1].t;
                pr.hf.ahead[sl->tex - 1].t = pr.texture;
                pr.texture = t;
            }
        }
        slot_clear(sl);
    }
    draw = draw || (pr.dirty && pr.texture);
    SDL_UnlockMutex(pr.mu);
    if (!draw) {   /* nothing new for this refresh: the grid goes on by the clock */
        pr.hf.next += R;
        if (pr.hf.next + R / 2.0 < now)
            pr.hf.next = now + R;
        pr.hf.pick_at = pr.hf.next - margin;
        if (pr.hf.grid_ref > 0) {   /* the plan stays on this beat (hfr_beat) */
            SDL_LockMutex(pr.mu);
            pr.hf.grid_ref = pr.hf.next;
            SDL_UnlockMutex(pr.mu);
        }
    }
    return draw;
}

/* After a present: one that waited for the refresh (longer than a quarter of the period) tells the time of a refresh; the next is a period on. */
static void hf_presented(double t0, double t1)
{
    const double R = pr.hf.refresh_ns * pr.hf.divider;
    const double margin = 2.5e6 < 0.4 * R ? 2.5e6 : 0.4 * R;
    int blocked = t1 - t0 > 0.25 * R;
    SDL_LockMutex(pr.mu);
    hfr_beat(t1, blocked, R, 1, &pr.hf.next, &pr.hf.grid_ref);
    pr.hf.pick_at = pr.hf.next - margin;
    SDL_UnlockMutex(pr.mu);
    pr.hf.n_present++;
    pr.hf.n_blocked += blocked;
    pr.hf.blocking = blocked;
    pr.hf.last_ret = t1;
}

void present_submit(const void *pixels, uint32_t width, uint32_t height, uint32_t stride, uint64_t vblank, int movie)
{
    (void)vblank;
    if (!pr.mu || !width || !height)
        return;
    if (pr.hf.on) {   /* a movie picture (or anything the GS thread shows at once): the real picture, now */
        present_queue(pixels, width, height, stride, SDL_GetTicksNS(), 1);
        return;
    }
    SDL_LockMutex(pr.mu);
    size_t need = (size_t)width * height * 4;
    if (need > pr.cap) {
        unsigned char *p = realloc(pr.pixels, need);
        if (!p) {
            SDL_UnlockMutex(pr.mu);
            return;
        }
        pr.pixels = p;
        pr.cap = need;
    }
    for (uint32_t y = 0; y < height; y++)
        memcpy(pr.pixels + (size_t)y * width * 4, (const unsigned char *)pixels + (size_t)y * stride, (size_t)width * 4);
    pr.width = width;
    pr.height = height;
    pr.movie = movie;
    int pending = pr.fresh;   /* a picture waits to be drawn: its event is in the queue, one is enough (unpaced, hundreds a second) */
    pr.fresh = 1;
    SDL_UnlockMutex(pr.mu);
    if (pending)
        return;
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = g_present_event;
    SDL_PushEvent(&e);
}



void present_draw(void)
{
    if (!pr.renderer && pr.window)
        present_device_reset(1);
    if (!pr.renderer)
        return;
    if (pr.hf.vs_dirty) {
        pr.hf.vs_dirty = 0;
        apply_vsync(pr.window && (SDL_GetWindowFlags(pr.window) & SDL_WINDOW_FULLSCREEN));
    }
    if (pr.hf.on && !hf_pick())
        return;
    SDL_LockMutex(pr.mu);
    if (pr.note[0] && !pr.dirty && SDL_GetTicks() >= pr.note_until) {   /* the note has run out: the picture is drawn without it */
        pr.note[0] = 0;
        pr.dirty = 1;
    }
    if (!pr.fresh && !(pr.dirty && pr.have)) {
        SDL_UnlockMutex(pr.mu);
        return;
    }
    int fresh = pr.fresh;
    pr.fresh = 0;
    pr.dirty = 0;
    if (fresh)
        pr.have = 1;
    if (pr.sc_mode != SCALE_WHOLE && pr.hf.early) {   /* our own renderer filters: it is told the size, and what comes in that size is drawn as it is */
        const SDL_FRect a = picture_area(0, 1);
        SDL_SetAtomicU32(&pr.hf.fit, a.w >= 64 && a.h >= 64 ? (uint32_t)a.w << 16 | (uint32_t)a.h : 0);
    }
    const int one = pr.sc_mode != SCALE_WHOLE && pr.hf.early && !pr.movie && fitted(pr.width, pr.height);
    int sharp = pr.sc_mode == SCALE_SHARP && !one;
    if (sharp) {   /* the filter runs outside the lock, on a copy */
        if (fresh) {
            size_t n = (size_t)pr.width * pr.height * 4;
            if (n > pr.sc_srccap) {
                free(pr.sc_src);
                pr.sc_src = malloc(n);
                pr.sc_srccap = pr.sc_src ? n : 0;
            }
            if (pr.sc_src) {
                memcpy(pr.sc_src, pr.pixels, n);
                pr.sc_w = pr.width;
                pr.sc_h = pr.height;
                pr.sc_new = 1;
            }
        }
    } else {
        pr.texture = frame_texture(pr.texture, pr.width, pr.height);
        if (pr.texture && fresh && !pr.hf.given)
            SDL_UpdateTexture(pr.texture, NULL, pr.pixels, (int)pr.width * 4);
        pr.hf.given = 0;
    }
    uint32_t w = pr.width, h = pr.height;
    int movie = pr.movie;
    SDL_UnlockMutex(pr.mu);
    if (sharp ? !pr.sc_w : !pr.texture)
        return;
    SDL_SetRenderDrawColor(pr.renderer, 0, 0, 0, 255);
    SDL_RenderClear(pr.renderer);
    SDL_FRect dst = picture_area(movie, sharp || one);
    if (pr.sc_mode == SCALE_WHOLE) {   /* the largest whole multiple of the picture's width that fits; where not even one does, the fit, filtered */
        int rw = 0, rh = 0, ow = 0, oh = 0;
        const int aw = g_cfg.widescreen && !movie ? 16 : 4, ah = g_cfg.widescreen && !movie ? 9 : 3;
        SDL_GetCurrentRenderOutputSize(pr.renderer, &ow, &oh);
        if (scale_whole_size(ow, oh, (int)w, aw, ah, &rw, &rh)) {
            dst.w = (float)rw;
            dst.h = (float)rh;
            dst.x = (float)((ow - rw) / 2);
            dst.y = (float)((oh - rh) / 2);
            SDL_SetTextureScaleMode(pr.texture, SDL_SCALEMODE_NEAREST);
        } else {
            SDL_SetTextureScaleMode(pr.texture, SDL_SCALEMODE_LINEAR);
        }
    }
    if (sharp) {   /* the picture filtered to the window's size, drawn one to one */
        int dw = (int)dst.w, dh = (int)dst.h;
        int ok = dw > 0 && dh > 0;
        if (ok && (pr.sc_new || !pr.sc_tex || pr.sc_dw != dw || pr.sc_dh != dh)) {
            size_t n = (size_t)dw * (size_t)dh * 4;
            if (n > pr.sc_outcap) {
                free(pr.sc_out);
                pr.sc_out = malloc(n);
                pr.sc_outcap = pr.sc_out ? n : 0;
            }
            if (pr.sc_tex && (pr.sc_tex->w != dw || pr.sc_tex->h != dh)) {
                SDL_DestroyTexture(pr.sc_tex);
                pr.sc_tex = NULL;
            }
            if (!pr.sc_tex) {
                pr.sc_tex = SDL_CreateTexture(pr.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, dw, dh);
                if (pr.sc_tex) {
                    SDL_SetTextureBlendMode(pr.sc_tex, SDL_BLENDMODE_NONE);
                    SDL_SetTextureScaleMode(pr.sc_tex, SDL_SCALEMODE_NEAREST);
                }
            }
            ok = pr.sc_out && pr.sc_tex &&
                 !scale_resample(pr.sc_src, (int)pr.sc_w, (int)pr.sc_h, pr.sc_out, dw, dh, pr.sc_strength, pr.sc_workers) &&
                 SDL_UpdateTexture(pr.sc_tex, NULL, pr.sc_out, dw * 4);
            if (ok) {
                pr.sc_new = 0;
                pr.sc_dw = dw;
                pr.sc_dh = dh;
            }
        }
        if (ok) {
            SDL_RenderTexture(pr.renderer, pr.sc_tex, NULL, &dst);
        } else {   /* the filter or its texture failed: smooth from now on, with the picture the renderer has */
            host_log("scaling: the sharp filter failed (%s): smooth", SDL_GetError());
            pr.sc_mode = SCALE_SMOOTH;
            SDL_LockMutex(pr.mu);
            pr.fresh = 1;
            SDL_UnlockMutex(pr.mu);
        }
    } else {
        SDL_RenderTexture(pr.renderer, pr.texture, NULL, &dst);
    }
    if (pr.note[0] && SDL_GetTicks() < pr.note_until) {   /* top centre */
        float sc = dst.w >= 1200.0f ? 2.0f : 1.0f;
        draw_osd_line(dst.x + (dst.w - (float)strlen(pr.note) * 8.0f * sc) / 2.0f, dst.y + 6 + 16 * sc, sc, pr.note);
    } else if (pr.note_in_title) {
        retitle();   /* the note has run out: the title loses it */
    }
    if (pr.freecam[0]) {   /* bottom right */
        float sc = dst.w >= 1200.0f ? 2.0f : 1.0f;
        draw_osd_line(dst.x + dst.w - 6 - (float)strlen(pr.freecam) * 8.0f * sc, dst.y + dst.h - 16 * sc, sc, pr.freecam);
    }
    if (pr.pace[0]) {   /* top left */
        float sc = dst.w >= 1200.0f ? 2.0f : 1.0f;
        draw_osd_line(dst.x + 6, dst.y + 6, sc, pr.pace);
    }
    if (pr.typing) {   /* top right: the other lines are at the left */
        float sc = dst.w >= 1200.0f ? 2.0f : 1.0f;
        draw_osd_line(dst.x + dst.w - 6 - (float)strlen(pr.typing_note) * 8.0f * sc, dst.y + 6, sc, pr.typing_note);
    }
    double hf_t0 = pr.hf.on ? hf_now() : 0;
    SDL_RenderPresent(pr.renderer);
    if (pr.hf.on) {
        hf_presented(hf_t0, hf_now());
        hf_ahead();
    }
    if (!pr.shown++)
        host_log("first frame shown (%ux%u)", w, h);
}

void present_shutdown(void)
{
    for (int i = 0; i < HFR_QUEUE; i++)
        free(pr.hf.slot[i].px);
    for (int i = 0; i < HF_AHEAD; i++)
        if (pr.hf.ahead[i].t)
            SDL_DestroyTexture(pr.hf.ahead[i].t);
    if (pr.texture)
        SDL_DestroyTexture(pr.texture);
    if (pr.sc_tex)
        SDL_DestroyTexture(pr.sc_tex);
    free(pr.sc_src);
    free(pr.sc_out);
    scale_free();
    if (pr.renderer)
        SDL_DestroyRenderer(pr.renderer);
    if (pr.window)
        SDL_DestroyWindow(pr.window);
    if (pr.mu)
        SDL_DestroyMutex(pr.mu);
    free(pr.pixels);
    memset(&pr, 0, sizeof(pr));
}
