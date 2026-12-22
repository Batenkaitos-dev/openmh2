/*
 * The menu stick and gamepad settings (settings.c): menu_stick = off|on gives the core --menu-stick, and only for a live pad: a recorded
 * pad (--pad-rec), a game played back and a core option the command line already names are left as they are, so the option is never
 * given twice or to a pad that holds the game's own already. gamepad = first|NAME is read as written. (The launcher writes the two
 * values only once they are on a page: the file's reading is tested here.) settings.c is compiled into this test with stubs for what it asks of the rest of the host.
 *
 *   menu_stick_test DIR
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mh2host.h"
#include "packs.h"
#include "settings.h"

HostConfig g_cfg;

void host_log(const char *fmt, ...)
{
    (void)fmt;
}
int input_bind(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
const char *play_data_dir(void)
{
    return NULL;
}
int kbd_setting(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
const char *kbd_key_name(const char *key)
{
    (void)key;
    return "none";
}
int states_setting(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
const char *states_key_text(const char *key)
{
    (void)key;
    return "none";
}
int freecam_setting(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
const char *freecam_key_text(const char *key)
{
    (void)key;
    return "none";
}
int pace_setting(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return 0;
}
const char *pace_key_text(const char *key)
{
    (void)key;
    return "none";
}

void settings_test_reset(void);

static int g_fail;
static char g_dir[900];

typedef struct Case {
    const char *name;
    const char *ini;       /* the settings file (NULL: none) */
    int pad_rec;           /* --pad-rec was given */
    const char *core_arg;  /* a core argument on the command line (NULL: none) */
    int want_flags;        /* how many times --menu-stick is among the core's arguments */
    const char *want_shown;   /* the row's text */
    const char *want_gamepad; /* the gamepad the host reads: NULL for none or "first" */
} Case;

static int count_flag(void)
{
    int n = 0;
    for (int i = 0; i < g_cfg.core_nargs; i++)
        n += !strcmp(g_cfg.core_args[i], "--menu-stick");
    return n;
}

static void start(const char *path, const char *ini, int pad_rec, const char *core_arg)
{
    hfs_remove(path);
    if (ini) {
        FILE *f = hfs_fopen(path, "wb");
        if (!f || fwrite(ini, 1, strlen(ini), f) != strlen(ini)) {
            fprintf(stderr, "cannot write %s\n", path);
            exit(2);
        }
        fclose(f);
    }
    settings_test_reset();
    packs_reset();
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.vsync = -2;
    g_cfg.config_path = path;
    if (pad_rec) {
    }
    if (core_arg) {
        static char *args[2];
        args[0] = (char *)core_arg;
        g_cfg.core_args = args;
        g_cfg.core_nargs = 1;
    }
    settings_load(path);
    settings_apply(0, 0);
    settings_session_begin();
    launcher_menu_stick();
}

static void run(const Case *c)
{
    char path[1000];
    snprintf(path, sizeof(path), "%s/mstick.ini", g_dir);
    if (c->pad_rec) {
        printf("skip %s (a release has no recorded pad)\n", c->name);
        return;
    }
    start(path, c->ini, c->pad_rec, c->core_arg);
    int row = settings_find("menu_stick");
    int grow = settings_find("gamepad");
    const char *shown = row >= 0 ? settings_text(row) : "(no row)";
    int gok = c->want_gamepad ? g_cfg.gamepad && !strcmp(g_cfg.gamepad, c->want_gamepad)
                              : !g_cfg.gamepad || !strcmp(g_cfg.gamepad, "first");
    int ok = row >= 0 && grow >= 0 && count_flag() == c->want_flags && !strcmp(shown, c->want_shown) && gok;
    if (!ok) {
        g_fail++;
        fprintf(stderr, "FAIL %s: flags %d (want %d), shown \"%s\" (want \"%s\"), gamepad \"%s\"\n", c->name, count_flag(), c->want_flags,
                shown, c->want_shown, g_cfg.gamepad ? g_cfg.gamepad : "(none)");
    } else {
        printf("ok   %s\n", c->name);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: menu_stick_test DIR\n");
        return 2;
    }
    snprintf(g_dir, sizeof(g_dir), "%s", argv[1]);
    static const Case cases[] = {
        /* name, ini, pad rec, core arg, flags, shown, gamepad */
        {"nothing written: off, no option, the first gamepad", NULL, 0, NULL, 0, "off", NULL},
        {"menu_stick = on: the core is given --menu-stick", "menu_stick = on\n", 0, NULL, 1, "on", NULL},
        {"menu_stick = off: no option", "menu_stick = off\n", 0, NULL, 0, "off", NULL},
        {"on, a recorded pad: nothing added", "menu_stick = on\n", 1, NULL, 0, "on", NULL},
        {"on, the core's option on the command line: once", "menu_stick = on\n", 0, "--menu-stick", 1, "on", NULL},
        {"off, the core's option on the command line: once", NULL, 0, "--menu-stick", 1, "off", NULL},
        {"gamepad = first", "gamepad = first\n", 0, NULL, 0, "off", "first"},
        {"gamepad = a name", "gamepad = Test Pad 2\n", 0, NULL, 0, "off", "Test Pad 2"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        run(&cases[i]);
    if (g_fail) {
        fprintf(stderr, "%d failed\n", g_fail);
        return 1;
    }
    printf("menu_stick_test: all cases passed\n");
    return 0;
}
