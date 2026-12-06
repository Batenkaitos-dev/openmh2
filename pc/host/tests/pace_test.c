/*
 * The plain game's pause keys (pace.c): the pause on Pause (Pause/Break) and the step on Period by default, Space no longer
 * the pause, a key the player chose kept, and both off while the keyboard types or the free camera is on. Window events are made by
 * hand; no window, no SDL init, no core (the IPC header is a zeroed block here).
 *   host_pace_test
 */
#include <stdio.h>
#include <string.h>

#include "mh2host.h"

HostConfig g_cfg;
static Mh2IpcHeader g_hdr;
Mh2IpcHeader *g_ipc = &g_hdr;

static int g_typing, g_freecam, g_notes;
static char g_last[200];

void host_log(const char *fmt, ...)
{
    (void)fmt;
}
void present_note(const char *msg)
{
    g_notes++;
    snprintf(g_last, sizeof(g_last), "%s", msg);
}
void present_set_pace(const char *line)
{
    (void)line;
}
void audio_mute_by(int who, int on)
{
    (void)who;
    (void)on;
}
int kbd_typing(void)
{
    return g_typing;
}
int freecam_active(void)
{
    return g_freecam;
}
int freecam_paused(void)
{
    return 0;
}
uint64_t gs_last_vblank(void)
{
    return 0;
}

static int bad;

static void Check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "host_pace: %s\n", what);
        bad++;
    }
}

static int Press(SDL_Scancode sc, int repeat)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = sc;
    e.key.down = true;
    e.key.repeat = repeat != 0;
    return pace_key(&e);
}

int main(void)
{
    /* the defaults: Pause pauses, Period steps */
    Check(!strcmp(pace_key_text("pace_key_pause"), "Pause"), "the pause's default key is not Pause");
    Check(!strcmp(pace_key_text("pace_key_step"), SDL_GetScancodeName(SDL_SCANCODE_PERIOD)), "the step default key is not Period");

    /* Space is no longer the pause: the key is not taken and nothing is paused */
    Check(Press(SDL_SCANCODE_SPACE, 0) == 0, "Space was taken as a pace key");
    Check(!pace_paused(), "Space paused the game");

    /* Period before the pause: taken, says to pause first */
    g_notes = 0;
    Check(Press(SDL_SCANCODE_PERIOD, 0) == 1, "Period was not taken");
    Check(g_notes == 1 && strstr(g_last, "pause first") != NULL, "Period before the pause did not say to pause first");

    /* Pause pauses; a repeat of the held key does not resume; Period steps while paused (the core in the pause) */
    Check(Press(SDL_SCANCODE_PAUSE, 0) == 1 && pace_paused(), "Pause did not pause");
    Check(Press(SDL_SCANCODE_PAUSE, 1) == 1 && pace_paused(), "a repeat of Pause resumed");
    mh2ipc_store(&g_ipc->pace_state, MH2IPC_PACE_HELD);
    pace_update();   /* the host reads the core's words: the pause has begun */
    const uint32_t g0 = mh2ipc_load(&g_ipc->pace_grant);
    Check(Press(SDL_SCANCODE_PERIOD, 0) == 1, "Period was not taken in the pause");
    Check(mh2ipc_load(&g_ipc->pace_grant) == g0 + 1, "Period did not grant one VBlank in the pause");

    /* the typing mode and the free camera keep both keys off */
    g_typing = 1;
    Check(Press(SDL_SCANCODE_PAUSE, 0) == 0 && pace_paused(), "Pause was taken while the keyboard types");
    Check(Press(SDL_SCANCODE_PERIOD, 0) == 0, "Period was taken while the keyboard types");
    g_typing = 0;
    g_freecam = 1;
    Check(Press(SDL_SCANCODE_PAUSE, 0) == 0 && pace_paused(), "Pause was taken with the free camera on");
    g_freecam = 0;

    /* Pause again resumes */
    Check(Press(SDL_SCANCODE_PAUSE, 0) == 1 && !pace_paused(), "Pause did not resume");

    /* a key the player chose is kept (mh2.ini: pace_key_pause = Space) */
    Check(pace_setting("pace_key_pause", "Space") == 0, "pace_key_pause = Space was refused");
    Check(Press(SDL_SCANCODE_PAUSE, 0) == 0 && !pace_paused(), "Pause paused with the key set to Space");
    Check(Press(SDL_SCANCODE_SPACE, 0) == 1 && pace_paused(), "Space did not pause with the key set to Space");
    Check(Press(SDL_SCANCODE_SPACE, 0) == 1 && !pace_paused(), "Space did not resume with the key set to Space");
    Check(pace_setting("pace_key_pause", "none") == 0 && !strcmp(pace_key_text("pace_key_pause"), "none"), "none was refused");

    if (bad) {
        fprintf(stderr, "host_pace: %d failed\n", bad);
        return 1;
    }
    printf("host_pace: all passed\n");
    return 0;
}
