/*
 * The launcher's UI base (the launcher design, 2 and 9): a window with SDL's renderer, a font through stb_truetype, the
 * rows of the game's Option screens (a label, a value between two arrows, the selected row larger), a help area, and the
 * input of a keyboard, a pad and a mouse as a few events. The picture is 640 x 448 in logical coordinates, letterboxed
 * into the window, which is drawn in physical pixels so that the text is sharp at any size.
 */
#ifndef MH2_LAUNCHER_UI_H
#define MH2_LAUNCHER_UI_H

#include <stdint.h>

#define UI_W 640
#define UI_H 448
#define UI_LOG_LINES 17   /* the lines of a scrolling text that fit above the help */
#define UI_MAXROWS 64     /* the most rows of a page */

/* The colours of the drawing, each as "R, G, B" (a text colour is named for what it draws; the palette test, host_launcher_palette,
 * reads every one of them from here and works out the contrast of each text against what it is drawn on). The sizes and the places
 * are the numbers at the top of launcher_ui.c. */
#define UI_RGB_CLEAR 0, 0, 0              /* the window outside the page */
#define UI_RGB_PAGE 12, 15, 24            /* the page: what every text below but the question's is drawn on */
#define UI_RGB_BAND 18, 23, 37            /* the header's and the footer's band: what the title, the subtitle, the warning, the help and the hint are drawn on */
#define UI_RGB_RULE 52, 66, 96            /* the rules between the bands and the page (not text) */
#define UI_RGB_TITLE 236, 240, 250        /* ui_header: the title */
#define UI_RGB_SUB 184, 194, 214          /* ui_header_sub: what follows the title */
#define UI_RGB_HEAD_WARN 255, 176, 48     /* ui_header_warn: the warning in the subtitle's place */
#define UI_RGB_BRAND 140, 150, 174        /* ui_header: the product's name at the right end */
#define UI_RGB_BAR 24, 44, 78             /* ui_rows: the bar under the selected row: what its text is drawn on (the selected row, a warning, Defaults, a typed value, a summary) */
#define UI_RGB_ROW 236, 240, 250          /* ui_rows: a row (on the page) */
#define UI_RGB_ROW_SEL 120, 188, 255      /* the selected row (on the bar) */
#define UI_RGB_ROW_DIM 140, 150, 174      /* an unavailable row (on the page) */
#define UI_RGB_ROW_DIM_SEL 140, 150, 174  /* the selected one: it has the bar's outline only, so its text stays on the page */
#define UI_RGB_ROW_GREEN 124, 214, 70     /* the Defaults row (on the page) */
#define UI_RGB_ROW_GREEN_SEL 124, 214, 70 /* the selected one (on the bar) */
#define UI_RGB_ROW_WARN 255, 176, 48      /* a warning row (on the page) */
#define UI_RGB_ROW_WARN_SEL 255, 176, 48  /* the selected one (on the bar) */
#define UI_RGB_EDIT 236, 240, 250         /* ui_rows: a value being typed (on the bar) */
#define UI_RGB_HELP 184, 194, 214         /* ui_help */
#define UI_RGB_PARA 184, 194, 214         /* ui_para (text 2) */
#define UI_RGB_LOG 184, 194, 214          /* ui_lines: the log (text 2) */
#define UI_RGB_HINT 140, 150, 174         /* ui_pad_hint */
#define UI_RGB_LINE 236, 240, 250         /* ui_line, shade 0 (text) */
#define UI_RGB_LINE_DIM 184, 194, 214     /* ui_line, shade 1 (text 2) */
#define UI_RGB_LINE_WARN 255, 176, 48     /* ui_line, shade 2 */
#define UI_RGB_BAR_LABEL 236, 240, 250    /* ui_bar: the words at its right (text) */
#define UI_RGB_ARROW 100, 188, 50         /* the arrows of a row (not text) */
#define UI_RGB_STRIPE 0, 130, 240         /* the selected row's stripe at the bar's left (azure; not text) */
#define UI_RGB_TICK 184, 194, 214         /* a pack's tick box, outlined (not text) */
#define UI_RGB_TICK_DIM 140, 150, 174     /* ... when the row is unavailable */
#define UI_RGB_TICK_ON 100, 188, 50       /* the square in a box that is ticked (not text) */
#define UI_RGB_CHANGED 100, 188, 50       /* the square beside a setting that is not its default (not text) */
#define UI_RGB_TRACK 52, 66, 96           /* the scroll track of a page whose rows do not all fit (not text) */
#define UI_RGB_THUMB 140, 150, 174        /* its thumb: the rows in view (not text) */
#define UI_RGB_BAR_BACK 24, 44, 78        /* ui_bar: the bar's empty part: the bar's surface (not text) */
#define UI_RGB_BAR_FILL 100, 188, 50      /* its filled part (not text) */
#define UI_RGB_BAR_LINE 52, 66, 96        /* its outline: the line (not text) */
#define UI_RGB_BOX 20, 26, 42             /* ui_message: the box: what the question's words are drawn on */
#define UI_RGB_BOX_LINE 84, 102, 140      /* its outline (not text) */
#define UI_RGB_BOX_TEXT 236, 240, 250     /* the question (text) */
#define UI_RGB_BTN 236, 240, 250          /* a button's label (text, on the box) */
#define UI_RGB_BTN_SEL 120, 188, 255      /* the chosen button's label (selected text, on the bar under it) */
#define UI_RGB_BTN_LINE 52, 66, 96        /* a button's outline (not text) */
#define UI_RGB_BTN_BAR 24, 44, 78         /* the chosen button's box: the bar */
#define UI_RGB_BTN_UNDER 0, 130, 240      /* the chosen button's underline (azure; not text) */
#define UI_RGB_VEIL 0, 0, 0               /* the veil over the page under a question (not text) */
#define UI_A_VEIL 150                     /* ... at this alpha */

#define UI_NOTE_Y 68            /* a page's note: the middle of its line, and where the rows begin under it */
#define UI_NOTE_ROWS_TOP 82
/* Where launcher.c places the free parts of the making, the build and the first-run pages (y of the middle of a line or a bar, or of
 * a paragraph's first line; UI_*_ROWS_TOP: where the rows begin under them). */
#define UI_MK_READ_Y 80        /* the making page: where it reads from */
#define UI_MK_STATUS_Y 110      /* the file or movie, or that it is done */
#define UI_MK_DONE_V_Y 140      /* the size, when it is done */
#define UI_MK_BAR_Y 182
#define UI_MK_NOTE_Y 212
#define UI_MK_ROWS_TOP 248
#define UI_BD_INTRO_Y 74        /* the build page: the paragraph */
#define UI_BD_STATUS_Y 146
#define UI_BD_DONE_V_Y 176
#define UI_BD_BAR_Y 218
#define UI_BD_NOTE_Y 248
#define UI_BD_ROWS_TOP 284
#define UI_FIRST_INTRO_Y 74     /* the first-run pages: the paragraph */
#define UI_FIRST_ROWS_TOP 150

/* A row: a label at the left and, for a setting, its value between two arrows. */
enum {
    UR_ARROWS = 1,   /* the value has arrows (it can be changed) */
    UR_DIM = 2,      /* unavailable: half grey */
    UR_GREEN = 4,    /* the Defaults row */
    UR_GAP = 8,      /* a half row of space before it */
    UR_NOLEFT = 16,  /* the left arrow is not drawn (the first choice) */
    UR_NORIGHT = 32, /* the right arrow is not drawn (the last choice) */
    UR_WARN = 64,    /* a warning shade (the banner of a missing archive) */
    UR_EDIT = 128,   /* the value is being typed: drawn from the left, with a caret, and no arrows */
    UR_SUMMARY = 256, /* the value is a page's summary (Home): it shrinks, then takes two lines, then ends with "..." */
    UR_TICK = 512,   /* a tick box before the label (a pack's row) */
    UR_ON = 1024,    /* ... and the box is ticked */
    UR_CLOSE = 4096, /* on a page's first row: the page's rows stand 28 apart, not 30 (Home's ten rows with a build kit) */
    UR_CHANGED = 2048, /* a setting that is not its default: a green square before its value (the Defaults row puts it back) */
};
typedef struct UiRow {
    const char *label;
    const char *value;   /* NULL: none */
    unsigned flags;
} UiRow;

typedef enum {
    UE_NONE,
    UE_UP, UE_DOWN, UE_LEFT, UE_RIGHT, UE_PGUP, UE_PGDN,
    UE_CONFIRM, UE_CANCEL,
    UE_QUIT,    /* the window was closed */
    UE_HOVER,   /* the mouse is over row ROW */
    UE_CLICK,   /* row ROW was clicked */
    UE_ARROW,   /* an arrow of row ROW was clicked: DIR -1 or +1 */
    UE_WHEEL,   /* the wheel over row ROW: DIR */
    UE_TEXT,       /* typed letters (TEXT), while ui_text_input is on */
    UE_BACKSPACE,  /* the key that takes the last letter back */
} UiEventType;
typedef struct UiEvent {
    int type, row, dir;
    char text[40];
} UiEvent;

/* Opens the window (960 x 672, resizable, at least 640 x 448), its renderer and the font. 0, or -1 (SDL's message in
 * ui_error). A software renderer is used when MH2_LAUNCHER_SOFTWARE is set in the environment, or when there is no other. */
int ui_open(int fullscreen);
const char *ui_error(void);
/* Destroys the window and the renderer: the game's window is made after. */
void ui_close(void);
/* The next event (waiting up to WAIT_MS), as the table says (the launcher design, 9); 1 if there is one. Every connected
 * gamepad moves the launcher: the D-pad, the left stick (the larger axis, on at 64 of 127, off under 40), the shoulder
 * buttons as Page Up and Down. A direction held repeats: after 400 ms, then every 100 ms. */
int ui_poll(UiEvent *e, int wait_ms);
int ui_fullscreen(void);
const char *ui_renderer(void);   /* the name of SDL's renderer in use (software, direct3d11, opengl...) */
/* Typing: on while a row is being edited (letters come as UE_TEXT; the keys the player set for confirm and cancel are letters
 * too, so they stop meaning those; Return and Escape still do). */
void ui_text_input(int on);
/* The window (for the system's file dialogs). */
void *ui_window(void);

/* One picture: begin, the page, end (which shows it). */
void ui_begin(void);
void ui_header(const char *title);
/* The Home page: the title, and after it in smaller type what the project runs. */
void ui_header_sub(const char *title, const char *sub);
void ui_header_warn(const char *title, const char *warn);   /* the subtitle's place, in the warning shade */
float ui_header_warn_room(const char *title, const char *warn);   /* the width left between the warning's end and the header rule */
/* The product's name for the header's right end, on the pages ui_header draws with a plain title (not Home, not the step pages): set
 * before the header is drawn; NULL or "" draws none. */
void ui_brand(const char *name);
/* The rows from y = 60, 30 apart; SEL is drawn on a bar with an azure stripe (the same size as the others). A page whose rows do not all fit
 * gets a scroll track at the right. */
void ui_rows(const UiRow *rows, int n, int sel);
/* A page whose rows pass the help shows the ones that fit: from row FIRST (ui_rows_from, before ui_rows). ui_rows_fit: how many
 * rows fit from FIRST; ui_rows_scroll: the first row to show so that SEL is in view, moving from FIRST as little as it can. Both
 * count from the same top as the next ui_rows (ui_rows_top). The events' ROW is always the index in ROWS. */
int ui_rows_fit(const UiRow *rows, int n, int first);
int ui_rows_scroll(const UiRow *rows, int n, int sel, int first);
void ui_rows_from(int first);
void ui_rows_top(float y);   /* the next ui_rows starts at Y instead of 70 (a page with text above its rows) */
void ui_help(const char *text);   /* the help area: two lines at the bottom */
void ui_pad_buttons(int *confirm, int *cancel);   /* the gamepad buttons that confirm and go back (SDL_GamepadButton; -1: none) */
void ui_pad_hint(const char *text);   /* one line at the foot, drawn only while a pad was the last thing used */
/* Free text at x = 60, centred on Y: SHADE 0 plain, 1 dim, 2 warning. */
void ui_line(float y, int shade, const char *text);
/* A paragraph at x = 50 from Y: wrapped to the help's width, at most 4 lines. */
void ui_para(float y, const char *text);
/* A progress bar across the page at Y (FRAC 0 to 1), LABEL at its right. */
void ui_bar(float y, float frac, const char *label);
/* A scrolling text: N lines of LINES from FIRST, as many as fit; returns how many fit. */
int ui_lines(const char *const *lines, int n, int first);
/* A box over the page: TEXT and a row of BUTTONS, SEL highlighted. */
void ui_message(const char *text, const char *const *buttons, int nb, int sel);
void ui_end(void);
/* How many texts of the last picture ended with "..." because they did not fit (the test's check that a summary fits). */
int ui_cuts(void);
/* The last picture's pixels as an FNV-1a hash (and a PNG when PATH is given): the headless test's. 0, or -1. */
int ui_readback(uint64_t *hash, const char *png_path);
/* A logical point as the window's coordinates, for synthesized mouse events (the test). */
void ui_window_point(float x, float y, float *wx, float *wy);
int ui_rows_visible(void);   /* how many rows the last page drew */
void ui_set_size(int w, int h);   /* the window's size (the test) */
void ui_bounce(int dir);   /* an arrow jumps: -1 left, +1 right */

#endif
