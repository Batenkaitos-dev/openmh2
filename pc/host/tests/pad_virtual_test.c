/*
 * The host's own read_pad (pc/host/input.c, compiled in here) under SDL3 virtual devices. No window, no GPU: SDL_INIT_EVENTS | SDL_INIT_GAMEPAD,
 * as the host starts headless.
 *
 * Case 1: a standard gamepad. The D-pad's buttons must give the PS2 pad's D-pad bits, the left stick must give lx/ly and no D-pad bit.
 * Case 1b: a standard gamepad that also has a hat: the hat is never read, the D-pad's buttons are.
 * Case 2: a gamepad whose D-pad exists only as a hat SDL's mapping does not name: the host reads the hat as the D-pad.
 * Case 3: a device SDL does not take as a gamepad (a plain joystick): nothing arrives, the face buttons included.
 * Case 5: a joystick SDL does not know, with a gamecontrollerdb.txt in a folder of the test's own: it is a gamepad and its buttons read.
 * Case 4: the setting gamepad: a name picks that gamepad, a name nothing has and first pick the first one, and a named gamepad plugged
 *         in later takes over.
 *
 *   host_pad_virtual_test        the three cases
 *   host_pad_virtual_test ctl    the control: the D-pad's binding is taken out of case 1, which must then fail
 *   host_pad_virtual_test listctl the control of the list: it names another GUID than the joystick's, which case 5 must notice
 *   host_pad_virtual_test hatctl the control of the hat: input.c reads the hat as centred (this file's own variable), which case 2 must notice
 */
#include <stdio.h>
#include <string.h>
#include "mh2host.h"

/* what input.c needs from the rest of the host */
HostConfig g_cfg;
Mh2IpcHeader *g_ipc;
void host_log(const char *fmt, ...) { (void)fmt; }
int kbd_typing(void) { return 0; }
void freecam_pad_filter(uint16_t *buttons) { (void)buttons; }
int freecam_controls(void) { return 0; }
int freecam_game_pad(void) { return 0; }
void camstick_apply(Mh2IpcPad *pad) { (void)pad; }
const char *play_data_dir(void) { return NULL; }   /* (case 5 gives load_mappings its own folder) */

/* hatctl: the joystick's hat reads as centred inside input.c (the macro is undone below, so that the test itself still reads the real hat) */
static int g_nohat;
#define SDL_GetJoystickHat(j, h) (g_nohat ? (Uint8)SDL_HAT_CENTERED : SDL_GetJoystickHat(j, h))
#include "input.c"
#undef SDL_GetJoystickHat

static int g_fail;
static void expect(const char *what, long got, long want)
{
    printf("  %-58s %ld (want %ld) %s\n", what, got, want, got == want ? "ok" : "FAIL");
    if (got != want)
        g_fail++;
}

static void pump(void)
{
    SDL_PumpEvents();
    SDL_UpdateJoysticks();
    SDL_UpdateGamepads();
    SDL_Event e;
    while (SDL_PollEvent(&e))
        input_event(&e);
}

static int count_gamepads(void)
{
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_free(ids);
    return n;
}

/* the open gamepad has this name */
static int pad_is(const char *name)
{
    return input_gamepad() != NULL && !strcmp(SDL_GetGamepadName(input_gamepad()), name);
}

static int count_joysticks(void)
{
    int n = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&n);
    SDL_free(ids);
    return n;
}

int main(int argc, char **argv)
{
    if (!SDL_Init(SDL_INIT_EVENTS | SDL_INIT_GAMEPAD)) {
        printf("SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    Mh2IpcPad p;
    if (argc > 1 && !strcmp(argv[1], "hatctl"))
        g_nohat = 1;

    printf("case 1: a standard gamepad\n");
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    SDL_JoystickID id1 = SDL_AttachVirtualJoystick(&d);
    pump();
    expect("gamepads SDL lists", count_gamepads(), 1);
    input_init();
    expect("the host opened it", input_gamepad() != NULL, 1);
    if (argc > 1 && !strcmp(argv[1], "ctl"))
        for (size_t i = 0; i < sizeof(k_bind) / sizeof(k_bind[0]); i++)
            if (k_bind[i].bit == PAD_DOWN)
                k_bind[i].pad = PADB_NONE;   /* the control: the D-pad's down binding removed */
    SDL_Joystick *j = SDL_GetGamepadJoystick(input_gamepad());
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    pump();
    read_pad(&p, NULL);
    expect("at rest: buttons", p.buttons, 0);
    expect("at rest: lx", p.lx, 0x80);
    expect("at rest: ly", p.ly, 0x80);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
    pump();
    read_pad(&p, NULL);
    expect("D-pad down: buttons == PAD_DOWN", p.buttons, PAD_DOWN);
    expect("D-pad down: ly stays 0x80", p.ly, 0x80);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_DOWN, false);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTY, SDL_JOYSTICK_AXIS_MAX);
    pump();
    read_pad(&p, NULL);
    expect("left stick down: buttons (no D-pad bit)", p.buttons, 0);
    expect("left stick down: ly", p.ly, 0xFF);
    SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTY, 0);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_EAST, true);
    SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_SOUTH, true);
    pump();
    read_pad(&p, NULL);
    expect("east + south: Circle | Cross", p.buttons, PAD_CIRCLE | PAD_CROSS);
    input_shutdown();
    SDL_DetachVirtualJoystick(id1);
    pump();

    printf("case 1b: a standard gamepad that also has a hat: the hat is never read\n");
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.nhats = 1;
    d.name = "Standard pad with a hat";
    SDL_JoystickID id1b = SDL_AttachVirtualJoystick(&d);
    pump();
    input_init();
    expect("the host opened it", input_gamepad() != NULL, 1);
    if (input_gamepad()) {
        j = SDL_GetGamepadJoystick(input_gamepad());
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_LEFT);
        pump();
        read_pad(&p, NULL);
        expect("the hat left alone: buttons", p.buttons, 0);
        SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_UP, true);
        pump();
        read_pad(&p, NULL);
        expect("hat left + the D-pad's up button: buttons == PAD_UP only", p.buttons, PAD_UP);
    }
    input_shutdown();
    SDL_DetachVirtualJoystick(id1b);
    pump();

    printf("case 2: a gamepad whose D-pad is only a hat (no D-pad button in its mapping)\n");
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.nhats = 1;
    d.name = "Hat pad";   /* (SDL keeps one mapping for a GUID: this device must not share case 1's) */
    d.button_mask = (1u << SDL_GAMEPAD_BUTTON_SOUTH) | (1u << SDL_GAMEPAD_BUTTON_EAST) | (1u << SDL_GAMEPAD_BUTTON_WEST) |
                    (1u << SDL_GAMEPAD_BUTTON_NORTH) | (1u << SDL_GAMEPAD_BUTTON_START) | (1u << SDL_GAMEPAD_BUTTON_BACK);
    SDL_JoystickID id2 = SDL_AttachVirtualJoystick(&d);
    pump();
    expect("gamepads SDL lists", count_gamepads(), 1);
    input_init();
    expect("the host opened it", input_gamepad() != NULL, 1);
    if (input_gamepad()) {
        j = SDL_GetGamepadJoystick(input_gamepad());
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_DOWN);
        SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_EAST, true);
        pump();
        read_pad(&p, NULL);
        expect("hat down + east: buttons == D-pad down | Circle", p.buttons, PAD_DOWN | PAD_CIRCLE);
        expect("hat down: the D-pad down pressure is full", p.pressure[3], 0xFF);
        expect("the joystick's hat itself reads down", SDL_GetJoystickHat(j, 0), SDL_HAT_DOWN);
        SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_LEFTUP);
        pump();
        read_pad(&p, NULL);
        expect("hat up-left + east: buttons == up | left | Circle", p.buttons, PAD_UP | PAD_LEFT | PAD_CIRCLE);
        SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_CENTERED);
        pump();
        read_pad(&p, NULL);
        expect("hat centred + east: buttons == Circle only", p.buttons, PAD_CIRCLE);
    }
    input_shutdown();
    SDL_DetachVirtualJoystick(id2);
    pump();

    printf("case 3: a plain joystick (SDL has no gamepad mapping for it)\n");
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK;
    d.naxes = 4;
    d.nbuttons = 12;
    d.nhats = 1;
    SDL_JoystickID id3 = SDL_AttachVirtualJoystick(&d);
    pump();
    expect("joysticks SDL lists", count_joysticks(), 1);
    expect("gamepads SDL lists", count_gamepads(), 0);
    input_init();
    expect("the host opened it", input_gamepad() != NULL, 0);
    SDL_Joystick *raw = SDL_OpenJoystick(id3);
    if (raw) {
        SDL_SetJoystickVirtualButton(raw, 1, true);
        SDL_SetJoystickVirtualHat(raw, 0, SDL_HAT_DOWN);
        pump();
        read_pad(&p, NULL);
        expect("button 1 + hat down: buttons", p.buttons, 0);
        SDL_CloseJoystick(raw);
    }
    input_shutdown();
    SDL_DetachVirtualJoystick(id3);
    pump();

    printf("case 4: the gamepad setting names the gamepad that plays\n");
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.name = "Pad A";
    SDL_JoystickID ia = SDL_AttachVirtualJoystick(&d);
    pump();
    g_cfg.gamepad = "Pad B";
    input_init();
    expect("gamepad = Pad B, only Pad A there: the first one opens", pad_is("Pad A"), 1);
    d.name = "Pad B";
    SDL_JoystickID ib = SDL_AttachVirtualJoystick(&d);
    pump();
    expect("Pad B plugged in later: it takes over", pad_is("Pad B"), 1);
    input_shutdown();
    g_cfg.gamepad = "No such pad";
    input_init();
    expect("a name no gamepad has: the first one", pad_is("Pad A"), 1);
    input_shutdown();
    g_cfg.gamepad = "first";
    input_init();
    expect("gamepad = first: the first one", pad_is("Pad A"), 1);
    input_shutdown();
    g_cfg.gamepad = "Pad B";
    input_init();
    expect("gamepad = Pad B, both there: Pad B", pad_is("Pad B"), 1);
    input_shutdown();
    g_cfg.gamepad = NULL;
    input_init();
    expect("no setting: the first one", pad_is("Pad A"), 1);
    input_shutdown();
    SDL_DetachVirtualJoystick(ia);
    SDL_DetachVirtualJoystick(ib);
    pump();
    printf("case 5: a joystick SDL does not know, and a gamecontrollerdb.txt the player added (listctl: the list names another GUID)\n");
    {
        char dir[1100], file[1200], guid[40], other[40], line[400];
        const char *base = SDL_GetBasePath();
        snprintf(dir, sizeof(dir), "%spad_virtual_db_%s/", base ? base : "", argc > 1 ? argv[1] : "main");   /* (one folder for each of the test's runs: ctest runs them side by side) */
        SDL_CreateDirectory(dir);
        snprintf(file, sizeof(file), "%sgamecontrollerdb.txt", dir);
        SDL_RemovePath(file);
        expect("no file in the folder: nothing is read", load_mappings(dir), -1);
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_UNKNOWN;
        d.naxes = 6;
        d.nbuttons = 12;
        d.nhats = 1;
        d.name = "List pad";
        SDL_JoystickID id5 = SDL_AttachVirtualJoystick(&d);
        pump();
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id5), guid, sizeof(guid));
        snprintf(other, sizeof(other), "%s", guid);
        other[0] = other[0] == '0' ? '1' : '0';
        static const char body[] = "List pad,a:b1,b:b2,x:b0,y:b3,start:b9,back:b8,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,leftx:a0,lefty:a1,rightx:a2,righty:a3,platform:%s,\n";
        snprintf(line, sizeof(line), "%s,", other);
        snprintf(line + strlen(line), sizeof(line) - strlen(line), body, SDL_GetPlatform());
        SDL_SaveFile(file, line, strlen(line));
        expect("a list that names another GUID: mappings added", load_mappings(dir), 1);
        pump();
        expect("a list that names another GUID: gamepads SDL lists", count_gamepads(), 0);
        snprintf(line, sizeof(line), "%s,", argc > 1 && !strcmp(argv[1], "listctl") ? other : guid);
        snprintf(line + strlen(line), sizeof(line) - strlen(line), body, SDL_GetPlatform());
        SDL_SaveFile(file, line, strlen(line));
        expect("the list that names this GUID: mappings added", load_mappings(dir), 1);
        pump();
        expect("the list that names this GUID: gamepads SDL lists", count_gamepads(), 1);
        input_init();
        expect("the host opened it", input_gamepad() != NULL, 1);
        if (input_gamepad()) {
            j = SDL_GetGamepadJoystick(input_gamepad());
            SDL_SetJoystickVirtualButton(j, 1, true);
            SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_DOWN);
            pump();
            read_pad(&p, NULL);
            expect("button 1 (a:b1) + hat down (dpdown:h0.4): Cross | D-pad down", p.buttons, PAD_CROSS | PAD_DOWN);
        }
        input_shutdown();
        SDL_DetachVirtualJoystick(id5);
        pump();
        SDL_RemovePath(file);
        SDL_RemovePath(dir);
    }
    SDL_Quit();
    printf(g_fail ? "PAD TEST: %d FAILED\n" : "PAD TEST OK\n", g_fail);
    return g_fail ? 1 : 0;
}
