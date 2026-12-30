/*
 * The launcher's UI base (launcher_ui.h; the launcher design, 2, 3 and 9).
 *
 * The layout, the colours and the behaviour are numbers read from the game's Option screens (the rows from (60, 70), 30 apart,
 * the selected row 1.35 times larger in azure, a value centred in a column from x = 290, 320 wide, between two green arrows,
 * the page's own header and footer bands); nothing of the game's art is used: the background is flat, the
 * arrows are two triangles, the font is Noto Sans through stb_truetype.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launcher_font.h"
#include "launcher_ui.h"
#include "mh2host.h"
#include "third_party/stb/stb_truetype.h"

/* ---------------------------------------------------------------- the look's numbers
 *
 * Every size and every place the drawing uses, in the logical units of UI_W x UI_H (the colours, which the palette test reads too,
 * are UI_RGB_* in launcher_ui.h; the places launcher.c lays out itself are UI_MK_*, UI_BD_* and UI_FIRST_* there). A number that is not
 * the drawing's (a loop's bound, a buffer's size, the pad's thresholds) is no token. */
typedef struct UiRgb {
    int r, g, b;
} UiRgb;

#define UI_OUTLINE_W 1       /* the line of an outline */

/* the column: the title, the help, the hint, a paragraph and the log start at its left edge and end inside its right edge; the page's colour
 * fills the window and the bands run from edge to edge, the header's to the top and the footer's to the bottom */
#define UI_COL_X 48
#define UI_COL_W 544
#define UI_HEAD_H 50         /* the header band is 0 to here, its rule (UI_RULE_H high) is from here */
#define UI_FOOT_Y 364        /* the footer's rule is from here, its band below it */
#define UI_RULE_H 1

/* the header: the title, and what follows it */
#define UI_HEAD_X UI_COL_X
#define UI_HEAD_Y 25
#define UI_SZ_TITLE 24
#define UI_SZ_SUB 15
#define UI_SUB_Y 28
#define UI_SUB_GAP 16        /* between the title's end and what follows it */
#define UI_SZ_BRAND 13       /* the name at the right end of the column */
#define UI_BRAND_Y 29

/* the rows: 30 apart from UI_ROWS_TOP (or the page's own top), UI_ROW_GAP more before a row with UR_GAP, none below ROWS_BOTTOM */
#define UI_ROWS_TOP 60
#define ROWS_BOTTOM 356
#define UI_ROW_H 30
#define UI_ROW_H_CLOSE 28   /* the rows of a page whose first row has UR_CLOSE: ten and a gap fit */
#define UI_ROW_GAP 15
#define UI_SZ_ROW 18
#define UI_BAR_TOP 1         /* the selected row's bar: from this far under the row's top, UI_BAR_H high, over the column; a stripe at its left */
#define UI_BAR_ROW_H 28
#define UI_STRIPE_W 3
#define UI_ROW_LABEL_X 60
#define UI_TICK_SIZE 12      /* a pack's tick box at UI_ROW_LABEL_X, the square in it, and the label after it */
#define UI_TICK_ON_SIZE 6
#define UI_TICK_LABEL_X 80
#define UI_LABEL_W_ARROWS 215   /* the room of a label: a row with arrows, a row with a value, a row alone */
#define UI_LABEL_W_VALUE 240
#define UI_LABEL_W_ALONE 540
#define UI_VALUE_CX 437      /* the value, centred (the Home page's summary: SUM_CX) */
#define UI_VALUE_W 230
#define UI_EDIT_X 330        /* a value being typed: from here, UI_EDIT_W wide */
#define UI_EDIT_W 260
#define UI_CHANGED_X 275     /* the square beside a setting that is not its default, and its size */
#define UI_CHANGED_SIZE 5
#define UI_ARROW_L_BASE 304  /* the left arrow: its base, its tip */
#define UI_ARROW_L_TIP 291
#define UI_ARROW_R_BASE 570
#define UI_ARROW_R_TIP 583
#define UI_ARROW_HALF 8      /* half the height of an arrow */
#define UI_ARROW_LEN 13      /* its length, base to tip */
#define UI_ARROW_BOUNCE_DIV 2
#define UI_CP_ARROW 0x110000 /* the glyph atlas keeps the arrows as two glyphs past the last letter: the left, the right */
#define UI_TRACK_X 604       /* the scroll track of a page whose rows do not all fit: from the rows' top to ROWS_BOTTOM */
#define UI_TRACK_W 3
#define UI_THUMB_MIN 4
#define SUM_CX UI_VALUE_CX   /* a Home summary: the room right of the label */
#define SUM_W 280
#define UI_SUM_MIN 18        /* the smallest size of a one-line summary */
#define UI_SUM_TWO_1 15      /* the sizes of a two-line summary */
#define UI_SUM_TWO_2 14
#define UI_SUM_LINE_DY 7.25f /* a two-line summary's lines, from the row's middle */

/* the foot: the help (three lines), the pad's hint, a paragraph, a free line, a progress bar, the log */
#define UI_HELP_X UI_COL_X
#define UI_HELP_Y 379
#define UI_HELP_STEP 18
#define UI_HELP_W UI_COL_W
#define UI_HELP_LINES 3
#define UI_SZ_HELP 15
#define UI_HINT_X UI_COL_X
#define UI_HINT_Y 434
#define UI_SZ_HINT 13
#define UI_PARA_X UI_COL_X
#define UI_PARA_STEP 18
#define UI_PARA_W UI_COL_W
#define UI_PARA_LINES 4
#define UI_SZ_PARA 15
#define UI_LINE_X UI_COL_X   /* a free line: from the column's left edge, as a paragraph */
#define UI_LINE_W UI_COL_W
#define UI_SZ_LINE 18
#define UI_SZ_LINE_DIM 15
#define UI_BAR_X UI_COL_X    /* the progress bar: from the column's left edge, its words at its right, inside the column */
#define UI_BAR_W 400
#define UI_BAR_H 18
#define UI_BAR_UP 9          /* the bar's top, above its centre line */
#define UI_BAR_LABEL_X 460   /* 12 right of the bar's end */
#define UI_SZ_BAR 18
#define UI_LOG_X UI_COL_X
#define UI_LOG_Y 64
#define UI_LOG_STEP 17
#define UI_LOG_W UI_COL_W
#define UI_SZ_LOG 13

/* the box over the page (ui_message) and its buttons */
#define UI_MSG_X 90
#define UI_MSG_W 460
#define UI_MSG_TEXT_W 400
#define UI_MSG_CX 320
#define UI_MSG_LINES 8
#define UI_MSG_STEP 26
#define UI_MSG_TOP 46
#define UI_MSG_BOTTOM 52
#define UI_MSG_FIRST 36      /* the first line's middle, from the box's top */
#define UI_SZ_MSG 18
#define UI_MSG_MAXBTN 4
#define UI_BTN_HALF 70       /* the buttons are 2 x UI_BTN_HALF apart */
#define UI_BTN_UP 30         /* their middle, above the box's bottom */
#define UI_BTN_W 112         /* a button: a box this wide and UI_BTN_H high about its place (inside its zone for the mouse) */
#define UI_BTN_H 30
#define UI_BTN_PAD 6         /* a label wider than the box less this on each side widens the box, never past its zone (2 x UI_BTN_HIT_W) */
#define UI_BTN_UNDER_H 3     /* the chosen button's underline, at the foot of its box */
#define UI_BTN_HIT_W 70      /* a button's zone for the mouse: half its width and half its height */
#define UI_BTN_HIT_H 20

/* the mouse: a row's zone, and the zones of its arrows */
#define UI_ROW_HIT_X0 48
#define UI_ROW_HIT_X1 592
#define UI_ARROW_HIT_L0 280
#define UI_ARROW_HIT_L1 330
#define UI_ARROW_HIT_R0 544
#define UI_ARROW_HIT_R1 594   /* (the row's zone ends at 592: row_at tests it first, so the arrow's zone ends there too) */

/* ---------------------------------------------------------------- the font */

#define NFACE 6
typedef struct Face {
    stbtt_fontinfo info;
    unsigned char *data;   /* a system font's file (freed at the end); the embedded font's is not ours */
    int ok, tried;
} Face;

#define UI_PADS 8
#define PAD_ON 64         /* the stick turns a direction on at 64 of 127 ... */
#define PAD_OFF 40        /* ... and off under 40 */
#define REPEAT_FIRST 400  /* a held direction repeats after 400 ms ... */
#define REPEAT_NEXT 100   /* ... then every 100 ms */
#define HOLD_STICK 1000   /* hold_key of the stick (the D-pad's are SDL's button numbers) */
#define HOLD_HAT 1001     /* hold_key of a hat that stands for the D-pad (see pad_has_dpad) */
static void pad_open(SDL_JoystickID id);
static void pad_close(SDL_JoystickID id);

#define ATLAS 1024
#define NGLYPH 8192
typedef struct Glyph {
    uint32_t cp;
    int px;
    short x, y, w, h, xoff, yoff;
    float adv;
    char used;
} Glyph;

static struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    struct {   /* every gamepad that is open */
        SDL_Gamepad *g;
        SDL_JoystickID id;
        int x, y;   /* the left stick, in 127ths (-127 to 127) */
        int sdir;   /* the direction the stick has turned on (UE_UP...), 0 none */
    } pads[UI_PADS];
    int pad_last;                /* a pad was the last thing used: the hint line is drawn */
    int help_lines;              /* the lines the help drew in this picture (ui_pad_hint gives way to a third) */
    int hold_dir, hold_key;      /* the direction held (UE_UP... or 0) and the D-pad button or the stick that holds it */
    SDL_JoystickID hold_pad;
    Uint64 hold_next;            /* the time of its next repeat on the UI's clock */
    SDL_Texture *atlas;
    SDL_Surface *surf;
    int atlas_dirty, ax, ay, arow, nglyph;
    float atlas_scale;
    Face face[NFACE];
    int nface;
    unsigned char sys_tried[8];
    Glyph *gl;
    int w, h;                 /* the output's size in pixels */
    float scale, ox, oy;      /* logical to physical */
    float density;
    int fullscreen;
    int key_confirm, key_cancel, pad_confirm, pad_cancel;
    int text_mode;
    float row_top;
    int bounce_l, bounce_r;
    int cuts;   /* the texts of this picture that had to end with "..." (ui_cuts) */
    /* the last page's rows, for the mouse: the rows drawn are FIRST and the NROWS after it */
    int first, next_first, nrows;
    /* the buttons of the box over the page (ui_message), for the mouse */
    int nbtn;
    float btn_x[UI_MSG_MAXBTN], btn_y;
    float row_y[UI_MAXROWS], row_h;
    unsigned row_flags[UI_MAXROWS];
    float mouse_x, mouse_y;
    int mouse_in;
    char brand[48];   /* the name at the header's right end (ui_brand) */
    char err[256];
} ui;

const char *ui_error(void)
{
    return ui.err;
}

/* System fonts for glyphs the embedded one lacks (a path with Japanese letters): the first that has the glyph. */
static const char *const k_system_fonts[] = {
#ifdef _WIN32
    "C:\\Windows\\Fonts\\YuGothM.ttc", "C:\\Windows\\Fonts\\msgothic.ttc", "C:\\Windows\\Fonts\\meiryo.ttc",
    "C:\\Windows\\Fonts\\arialuni.ttf", "C:\\Windows\\Fonts\\seguisym.ttf",
#else
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
#endif
};

static int face_init(Face *f, const unsigned char *data)
{
    int off = stbtt_GetFontOffsetForIndex(data, 0);
    return off >= 0 && stbtt_InitFont(&f->info, data, off);
}

/* The face that has a glyph for CP (the embedded Noto first); -1 if none. */
static int face_for(uint32_t cp, int *gi)
{
    for (int i = 0; i < ui.nface || i == 0; i++) {
        if (ui.face[i].ok && (*gi = stbtt_FindGlyphIndex(&ui.face[i].info, (int)cp)) != 0)
            return i;
    }
    /* not yet looked for: the system's fonts, each opened once */
    for (size_t k = 0; k < sizeof(k_system_fonts) / sizeof(k_system_fonts[0]) && ui.nface < NFACE; k++) {
        int slot = ui.nface;
        Face *f = &ui.face[slot];
        if (k >= sizeof(ui.sys_tried) || ui.sys_tried[k])
            continue;
        ui.sys_tried[k] = 1;
        size_t len = 0;
        void *data = SDL_LoadFile(k_system_fonts[k], &len);
        if (!data)
            continue;
        f->data = data;
        if (!face_init(f, f->data)) {
            SDL_free(f->data);
            f->data = NULL;
            continue;
        }
        f->ok = 1;
        ui.nface++;
        if ((*gi = stbtt_FindGlyphIndex(&f->info, (int)cp)) != 0)
            return slot;
    }
    return -1;
}

static void atlas_clear(void)
{
    if (ui.gl)
        memset(ui.gl, 0, sizeof(Glyph) * NGLYPH);
    if (ui.surf)
        SDL_ClearSurface(ui.surf, 0, 0, 0, 0);
    ui.ax = ui.ay = ui.arow = ui.nglyph = 0;
    ui.atlas_dirty = 1;
}

/* An arrow of a row as an alpha bitmap of WPX x HPX pixels (DIR 0: the left arrow, its tip at the bitmap's left; 1: the right): each pixel's
 * share that the arrow covers, from 4 x 4 samples, so that its edges are smooth and the same on every renderer. malloc'ed; bitmap_free gives it back. */
static unsigned char *arrow_bake(int dir, int wpx, int hpx, int *w, int *h)
{
    unsigned char *bm = malloc((size_t)wpx * (size_t)hpx);
    if (!bm)
        return NULL;
    for (int y = 0; y < hpx; y++)
        for (int x = 0; x < wpx; x++) {
            int hit = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    float u = ((float)x + ((float)sx + 0.5f) / 4) / (float)wpx;   /* 0 at the left edge, 1 at the right */
                    float v = ((float)y + ((float)sy + 0.5f) / 4) / (float)hpx - 0.5f;
                    float t = dir ? 1 - u : u;   /* from the tip (0) to the base (1) */
                    hit += (v < 0 ? -v : v) <= t / 2;
                }
            bm[y * wpx + x] = (unsigned char)((hit * 255 + 8) / 16);
        }
    *w = wpx;
    *h = hpx;
    return bm;
}

static void bitmap_free(unsigned char *bm, int arrow)
{
    if (arrow)
        free(bm);
    else
        stbtt_FreeBitmap(bm, NULL);
}

/* The glyph of CP at PX pixels high, rasterised on first use into the atlas. An arrow is a glyph of UI_CP_ARROW and up, PX its size. */
static Glyph *glyph(uint32_t cp, int px)
{
    uint32_t h = (cp * 2654435761u ^ (uint32_t)px * 40503u) & (NGLYPH - 1);
    for (int tries = 0; tries < NGLYPH; tries++, h = (h + 1) & (NGLYPH - 1)) {
        Glyph *g = &ui.gl[h];
        if (g->used && g->cp == cp && g->px == px)
            return g;
        if (!g->used)
            break;
    }
    if (ui.nglyph > NGLYPH * 3 / 4)
        atlas_clear();
    int gi = 0, arrow = cp >= UI_CP_ARROW;
    uint32_t want = cp;
    float sc = 0;
    int w = 0, hh = 0, xo = 0, yo = 0, adv = 0, lsb = 0;
    unsigned char *bm;
    if (arrow) {   /* an arrow of the rows: PX is its width and its height in pixels, baked at the window's scale */
        bm = arrow_bake((int)(cp - UI_CP_ARROW), px / 4096, px % 4096, &w, &hh);
        if (!bm)
            return NULL;
    } else {
        int fi = face_for(cp, &gi);
        if (fi < 0) {
            fi = face_for('?', &gi);
            if (fi < 0)
                return NULL;
        }
        Face *f = &ui.face[fi];
        sc = stbtt_ScaleForPixelHeight(&f->info, (float)px);
        bm = stbtt_GetGlyphBitmap(&f->info, sc, sc, gi, &w, &hh, &xo, &yo);
        stbtt_GetGlyphHMetrics(&f->info, gi, &adv, &lsb);
    }
    if (w > 0 && hh > 0) {
        if (ui.ax + w + 1 > ATLAS) {
            ui.ax = 0;
            ui.ay += ui.arow + 1;
            ui.arow = 0;
        }
        if (ui.ay + hh + 1 > ATLAS || w > ATLAS) {
            atlas_clear();   /* the cache is full: start again (the glyphs asked for next are rasterised again) */
        }
        if (ui.ax + w + 1 > ATLAS || w > ATLAS || hh > ATLAS) {
            bitmap_free(bm, arrow);
            return NULL;
        }
    }
    uint32_t key = h;
    Glyph *g = &ui.gl[key];
    for (int tries = 0; g->used && tries < NGLYPH; tries++) {   /* the table was cleared above, or has room */
        key = (key + 1) & (NGLYPH - 1);
        g = &ui.gl[key];
    }
    g->used = 1;
    g->cp = want;
    g->px = px;
    g->w = (short)w;
    g->h = (short)hh;
    g->xoff = (short)xo;
    g->yoff = (short)yo;
    g->adv = (float)adv * sc;
    if (w > 0 && hh > 0) {
        g->x = (short)ui.ax;
        g->y = (short)ui.ay;
        Uint32 *dst = ui.surf->pixels;
        int pitch = ui.surf->pitch / 4;
        for (int yy = 0; yy < hh; yy++)
            for (int xx = 0; xx < w; xx++) {
                unsigned char c = bm[yy * w + xx];
                unsigned char *p = (unsigned char *)&dst[(ui.ay + yy) * pitch + ui.ax + xx];
                p[0] = p[1] = p[2] = 255;
                p[3] = c;
            }
        ui.ax += w + 1;
        if (hh > ui.arow)
            ui.arow = hh;
        ui.atlas_dirty = 1;
    }
    bitmap_free(bm, arrow);
    ui.nglyph++;
    return g;
}

static uint32_t next_cp(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = p[0];
    int n = 1;
    if (c >= 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        c = ((c & 7) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu);
        n = 4;
    } else if (c >= 0xE0 && c < 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        c = ((c & 15) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
        n = 3;
    } else if (c >= 0xC0 && c < 0xE0 && (p[1] & 0xC0) == 0x80) {
        c = ((c & 31) << 6) | (p[1] & 0x3Fu);
        n = 2;
    } else if (c >= 0x80) {
        c = '?';
    }
    *s += n;
    return c;
}

/* The line metrics of the embedded font at PX pixels: ascent and descent (negative), in pixels. */
static void metrics(int px, float *asc, float *desc)
{
    int a, d, g;
    stbtt_GetFontVMetrics(&ui.face[0].info, &a, &d, &g);
    float sc = stbtt_ScaleForPixelHeight(&ui.face[0].info, (float)px);
    *asc = (float)a * sc;
    *desc = (float)d * sc;
}

static int size_px(float size)
{
    int px = (int)(size * ui.scale + 0.5f);
    return px < 6 ? 6 : px;
}

/* The width of S at SIZE (logical units). */
static float text_width(const char *s, float size)
{
    int px = size_px(size);
    float w = 0;
    while (*s) {
        uint32_t cp = next_cp(&s);
        if (cp < 32)
            cp = ' ';
        Glyph *g = glyph(cp, px);
        if (g)
            w += g->adv;
    }
    return w / ui.scale;
}

static void upload(void)
{
    if (ui.atlas_dirty && ui.atlas) {
        SDL_UpdateTexture(ui.atlas, NULL, ui.surf->pixels, ui.surf->pitch);
        ui.atlas_dirty = 0;
    }
}

/* S at (X, CY): CY the middle of the line; ALIGN 0 left, 1 centred, 2 right. */
static void draw_text(float x, float cy, float size, int r, int g, int b, int a, int align, const char *s)
{
    int px = size_px(size);
    float asc, desc;
    metrics(px, &asc, &desc);
    float base = ui.oy + cy * ui.scale + (asc + desc) / 2;
    float wl = text_width(s, size);
    if (align == 1)
        x -= wl / 2;
    else if (align == 2)
        x -= wl;
    float pen = ui.ox + x * ui.scale;
    SDL_SetTextureColorMod(ui.atlas, (Uint8)r, (Uint8)g, (Uint8)b);
    SDL_SetTextureAlphaMod(ui.atlas, (Uint8)a);
    while (*s) {
        uint32_t cp = next_cp(&s);
        if (cp < 32)
            cp = ' ';
        Glyph *gl = glyph(cp, px);
        if (!gl)
            continue;
        upload();
        if (gl->w > 0) {
            SDL_FRect src = {gl->x, gl->y, gl->w, gl->h};
            SDL_FRect dst = {(float)(int)(pen + 0.5f) + gl->xoff, (float)(int)(base + 0.5f) + gl->yoff, gl->w, gl->h};
            SDL_RenderTexture(ui.ren, ui.atlas, &src, &dst);
        }
        pen += gl->adv;
    }
}

/* A text, opaque and with no shadow. */
static void text(float x, float cy, float size, int r, int g, int b, int align, const char *s)
{
    draw_text(x, cy, size, r, g, b, 255, align, s);
}

/* ---------------------------------------------------------------- shapes */

/* The nearest whole physical pixel (the coordinates are never negative). */
static float snap(float v)
{
    return (float)(int)(v + 0.5f);
}

/* A rectangle between whole physical pixels, X0 to X1 and Y0 to Y1. */
static void fill_px(float x0, float y0, float x1, float y1, int r, int g, int b, int a)
{
    SDL_FRect rc = {x0, y0, x1 - x0, y1 - y0};
    SDL_SetRenderDrawBlendMode(ui.ren, a < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ui.ren, (Uint8)r, (Uint8)g, (Uint8)b, (Uint8)a);
    SDL_RenderFillRect(ui.ren, &rc);
}

/* A rectangle in logical units: each edge rounded to a whole physical pixel, never truncated, so that a line is as thick everywhere on the
 * page (one pixel at least). */
static void fill(float x, float y, float w, float h, int r, int g, int b, int a)
{
    float x0 = snap(ui.ox + x * ui.scale), x1 = snap(ui.ox + (x + w) * ui.scale);
    float y0 = snap(ui.oy + y * ui.scale), y1 = snap(ui.oy + (y + h) * ui.scale);
    if (w > 0 && x1 <= x0)
        x1 = x0 + 1;
    if (h > 0 && y1 <= y0)
        y1 = y0 + 1;
    fill_px(x0, y0, x1, y1, r, g, b, a);
}

static void outline(float x, float y, float w, float h, int r, int g, int b)
{
    float t = UI_OUTLINE_W;
    fill(x, y, w, t, r, g, b, 255);
    fill(x, y + h - t, w, t, r, g, b, 255);
    fill(x, y, t, h, r, g, b, 255);
    fill(x + w - t, y, t, h, r, g, b, 255);
}

/* An arrow of a row: the left one (RIGHT 0) or the right, its bitmap's left edge at X (logical), its middle at CY, from the atlas. */
static void draw_arrow(int right, float x, float cy, int r, int g, int b)
{
    int wpx = (int)(UI_ARROW_LEN * ui.scale + 0.5f), hpx = (int)(2 * UI_ARROW_HALF * ui.scale + 0.5f);
    if (wpx < 2)
        wpx = 2;
    if (hpx < 3)
        hpx = 3;
    Glyph *gl = glyph(UI_CP_ARROW + (right ? 1 : 0), wpx * 4096 + hpx);
    if (!gl || gl->w <= 0)
        return;
    upload();
    SDL_SetTextureColorMod(ui.atlas, (Uint8)r, (Uint8)g, (Uint8)b);
    SDL_SetTextureAlphaMod(ui.atlas, 255);
    SDL_FRect src = {gl->x, gl->y, gl->w, gl->h};
    SDL_FRect dst = {snap(ui.ox + x * ui.scale), snap(ui.oy + (cy - UI_ARROW_HALF) * ui.scale), gl->w, gl->h};
    SDL_RenderTexture(ui.ren, ui.atlas, &src, &dst);
}

/* ---------------------------------------------------------------- the window */

static void geometry(void)
{
    SDL_GetRenderOutputSize(ui.ren, &ui.w, &ui.h);
    float sx = (float)ui.w / UI_W, sy = (float)ui.h / UI_H;
    ui.scale = sx < sy ? sx : sy;
    ui.ox = (float)(int)(((float)ui.w - UI_W * ui.scale) / 2);
    ui.oy = (float)(int)(((float)ui.h - UI_H * ui.scale) / 2);
    ui.density = SDL_GetWindowPixelDensity(ui.win);
    if (ui.density <= 0)
        ui.density = 1;
    float d = ui.atlas_scale - ui.scale;
    if (d > 0.01f * ui.scale || d < -0.01f * ui.scale) {   /* the text is baked at the size it is drawn */
        atlas_clear();
        ui.atlas_scale = ui.scale;
    }
}

int ui_open(int fullscreen)
{
    memset(&ui, 0, sizeof(ui));
    ui.err[0] = 0;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        snprintf(ui.err, sizeof(ui.err), "%s", SDL_GetError());
        return -1;
    }
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);   /* a pad is optional */
    SDL_WindowFlags wf = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (fullscreen)
        wf |= SDL_WINDOW_FULLSCREEN;
    ui.win = SDL_CreateWindow(MH2_WINDOW_TITLE, 960, 672, wf);
    if (!ui.win) {
        snprintf(ui.err, sizeof(ui.err), "%s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return -1;
    }
    SDL_SetWindowMinimumSize(ui.win, UI_W, UI_H);
    float mx, my;
    SDL_GetGlobalMouseState(&mx, &my);   /* centred on the display the mouse is on */
    SDL_Point pt = {(int)mx, (int)my};
    SDL_DisplayID d = SDL_GetDisplayForPoint(&pt);
    if (d && !fullscreen)
        SDL_SetWindowPosition(ui.win, SDL_WINDOWPOS_CENTERED_DISPLAY(d), SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    const char *soft = hfs_getenv("MH2_LAUNCHER_SOFTWARE");
    ui.ren = SDL_CreateRenderer(ui.win, soft && *soft ? "software" : NULL);
    if (!ui.ren)
        ui.ren = SDL_CreateRenderer(ui.win, "software");
    if (!ui.ren) {
        snprintf(ui.err, sizeof(ui.err), "%s", SDL_GetError());
        SDL_DestroyWindow(ui.win);
        ui.win = NULL;
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return -1;
    }
    SDL_SetRenderVSync(ui.ren, 1);
    ui.surf = SDL_CreateSurface(ATLAS, ATLAS, SDL_PIXELFORMAT_RGBA32);
    ui.atlas = SDL_CreateTexture(ui.ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, ATLAS, ATLAS);
    ui.gl = calloc(NGLYPH, sizeof(Glyph));
    if (!ui.surf || !ui.atlas || !ui.gl || !face_init(&ui.face[0], g_font_noto)) {
        snprintf(ui.err, sizeof(ui.err), "%s", ui.surf && ui.atlas ? "the font could not be read" : SDL_GetError());
        ui_close();
        return -1;
    }
    ui.face[0].ok = ui.face[0].tried = 1;
    ui.nface = 1;
    SDL_SetTextureBlendMode(ui.atlas, SDL_BLENDMODE_BLEND);
    atlas_clear();
    ui.fullscreen = fullscreen;
    /* the player's own buttons: Circle confirms, Cross cancels (the keys and the pad's, as input.c has them) */
    int k = 0, p = 0;
    ui.key_confirm = SDL_SCANCODE_L;
    ui.key_cancel = SDL_SCANCODE_K;
    ui.pad_confirm = SDL_GAMEPAD_BUTTON_EAST;
    ui.pad_cancel = SDL_GAMEPAD_BUTTON_SOUTH;
    if (input_button("circle", &k, &p) == 0) {
        ui.key_confirm = k;
        ui.pad_confirm = p;
    }
    if (input_button("cross", &k, &p) == 0) {
        ui.key_cancel = k;
        ui.pad_cancel = p;
    }
    input_load_mappings();   /* the player's list of gamepads, before the first one opens */
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    for (int i = 0; ids && i < n; i++)
        pad_open(ids[i]);   /* every gamepad moves the launcher */
    SDL_free(ids);
    geometry();
    ui.atlas_scale = ui.scale;
    return 0;
}

void ui_close(void)
{
    for (int i = 0; i < UI_PADS; i++)
        if (ui.pads[i].g)
            SDL_CloseGamepad(ui.pads[i].g);
    for (int i = 1; i < NFACE; i++)
        if (ui.face[i].data)
            SDL_free(ui.face[i].data);
    free(ui.gl);
    if (ui.atlas)
        SDL_DestroyTexture(ui.atlas);
    if (ui.surf)
        SDL_DestroySurface(ui.surf);
    if (ui.ren)
        SDL_DestroyRenderer(ui.ren);
    if (ui.win)
        SDL_DestroyWindow(ui.win);
    memset(&ui, 0, sizeof(ui));
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

int ui_fullscreen(void)
{
    return ui.fullscreen;
}

const char *ui_renderer(void)
{
    return ui.ren ? SDL_GetRendererName(ui.ren) : "none";
}

void ui_text_input(int on)
{
    ui.text_mode = on;
    if (!ui.win)
        return;
    if (on)
        SDL_StartTextInput(ui.win);
    else
        SDL_StopTextInput(ui.win);
}

void *ui_window(void)
{
    return ui.win;
}

static void toggle_fullscreen(void)
{
    ui.fullscreen = !ui.fullscreen;
    SDL_SetWindowFullscreen(ui.win, ui.fullscreen != 0);
}

void ui_window_point(float x, float y, float *wx, float *wy)
{
    *wx = (ui.ox + x * ui.scale) / ui.density;
    *wy = (ui.oy + y * ui.scale) / ui.density;
}

void ui_set_size(int w, int h)
{
    SDL_SetWindowSize(ui.win, w, h);
}

void ui_bounce(int dir)
{
    if (dir < 0)
        ui.bounce_l = 6;
    else
        ui.bounce_r = 6;
}

int ui_rows_visible(void)
{
    return ui.nrows;
}

/* ---------------------------------------------------------------- input */

/* The button of the box over the page under a window point, or -1. */
static int button_at(float wx, float wy)
{
    float x = (wx * ui.density - ui.ox) / ui.scale, y = (wy * ui.density - ui.oy) / ui.scale;
    for (int i = 0; i < ui.nbtn; i++)
        if (x >= ui.btn_x[i] - UI_BTN_HIT_W && x < ui.btn_x[i] + UI_BTN_HIT_W && y >= ui.btn_y - UI_BTN_HIT_H && y < ui.btn_y + UI_BTN_HIT_H)
            return i;
    return -1;
}

/* The row under a window point, or -1; PART: -1 the left arrow, 1 the right arrow, 0 elsewhere. */
static int row_at(float wx, float wy, int *part)
{
    float x = (wx * ui.density - ui.ox) / ui.scale, y = (wy * ui.density - ui.oy) / ui.scale;
    *part = 0;
    for (int i = 0; i < ui.nrows; i++)
        if (y >= ui.row_y[i] && y < ui.row_y[i] + ui.row_h && x >= UI_ROW_HIT_X0 && x < UI_ROW_HIT_X1) {
            if (ui.row_flags[i] & UR_ARROWS) {
                if (x >= UI_ARROW_HIT_L0 && x < UI_ARROW_HIT_L1)
                    *part = -1;
                else if (x >= UI_ARROW_HIT_R0 && x < UI_ARROW_HIT_R1)
                    *part = 1;
            }
            return ui.first + i;
        }
    return -1;
}

static int key_event(const SDL_KeyboardEvent *k, UiEvent *out)
{
    SDL_Scancode sc = k->scancode;
    if (sc == SDL_SCANCODE_F11 || (sc == SDL_SCANCODE_RETURN && (k->mod & SDL_KMOD_ALT))) {
        if (!k->repeat)
            toggle_fullscreen();
        return 0;
    }
    int t = UE_NONE;
    switch (sc) {
    case SDL_SCANCODE_UP: t = UE_UP; break;
    case SDL_SCANCODE_DOWN: t = UE_DOWN; break;
    case SDL_SCANCODE_LEFT: t = UE_LEFT; break;
    case SDL_SCANCODE_RIGHT: t = UE_RIGHT; break;
    case SDL_SCANCODE_PAGEUP: t = UE_PGUP; break;
    case SDL_SCANCODE_PAGEDOWN: t = UE_PGDN; break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: t = k->repeat ? UE_NONE : UE_CONFIRM; break;
    case SDL_SCANCODE_ESCAPE: t = k->repeat ? UE_NONE : UE_CANCEL; break;
    case SDL_SCANCODE_BACKSPACE: t = ui.text_mode ? UE_BACKSPACE : UE_NONE; break;
    default:
        if (ui.text_mode)
            break;
        if ((int)sc == ui.key_confirm)
            t = k->repeat ? UE_NONE : UE_CONFIRM;
        else if ((int)sc == ui.key_cancel)
            t = k->repeat ? UE_NONE : UE_CANCEL;
    }
    out->type = t;
    return t != UE_NONE;
}


/* The UI's clock in milliseconds: SDL's, and in a scripted run the one ui_tick moves. */
static Uint64 clock_ms(void)
{
    return SDL_GetTicks();
}

static int pad_slot(SDL_JoystickID id)
{
    for (int i = 0; i < UI_PADS; i++)
        if (ui.pads[i].g && ui.pads[i].id == id)
            return i;
    return -1;
}

/* Whether the gamepad's mapping names a D-pad button. When it names none, the joystick's first hat is its D-pad (input.c reads it so too). */
static int pad_has_dpad(SDL_Gamepad *g)
{
    return SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_DPAD_UP) || SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_DPAD_DOWN) ||
           SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_DPAD_LEFT) || SDL_GamepadHasButton(g, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
}

static void pad_open(SDL_JoystickID id)
{
    if (pad_slot(id) >= 0)
        return;
    for (int i = 0; i < UI_PADS; i++)
        if (!ui.pads[i].g) {
            SDL_Gamepad *g = SDL_OpenGamepad(id);
            if (g) {
                memset(&ui.pads[i], 0, sizeof(ui.pads[i]));
                ui.pads[i].g = g;
                ui.pads[i].id = id;
            }
            return;
        }
}

static void pad_close(SDL_JoystickID id)
{
    int i = pad_slot(id);
    if (i < 0)
        return;
    if (ui.hold_dir && ui.hold_pad == id)
        ui.hold_dir = 0;
    SDL_CloseGamepad(ui.pads[i].g);
    memset(&ui.pads[i], 0, sizeof(ui.pads[i]));
}

/* A direction was pressed (a D-pad button KEY, or the stick): it repeats while it is held. */
static void hold_start(SDL_JoystickID id, int key, int dir)
{
    ui.hold_pad = id;
    ui.hold_key = key;
    ui.hold_dir = dir;
    ui.hold_next = clock_ms() + REPEAT_FIRST;
}

static void hold_end(SDL_JoystickID id, int key)
{
    if (ui.hold_dir && ui.hold_pad == id && ui.hold_key == key)
        ui.hold_dir = 0;
}

/* The held direction's repeat, when it is due on the clock: one event (a pause of the clock longer than a step does not
 * make a burst). */
static int repeat_due(UiEvent *out)
{
    if (!ui.hold_dir)
        return 0;
    Uint64 now = clock_ms();
    if (now < ui.hold_next)
        return 0;
    ui.hold_next += REPEAT_NEXT;
    if (ui.hold_next <= now)
        ui.hold_next = now + REPEAT_NEXT;
    out->row = out->dir = 0;
    out->type = ui.hold_dir;
    ui.pad_last = 1;
    return 1;
}

/* The left stick of pad slot I as one direction at a time: the larger of its two axes, on at 64 of 127, off under 40
 * (integers only: SDL's -32768 to 32767 is scaled by *127/32767). 0: nothing new; -1: it went back; else the direction
 * it turned on (UE_UP, UE_DOWN, UE_LEFT, UE_RIGHT). While it is on, the other axis takes over only at 64 too. */
static int stick_dir(int i)
{
    int x = ui.pads[i].x, y = ui.pads[i].y;
    int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    int big = ax > ay ? ax : ay;
    int want = ax > ay ? (x < 0 ? UE_LEFT : UE_RIGHT) : (y < 0 ? UE_UP : UE_DOWN);
    int *cur = &ui.pads[i].sdir;
    if (*cur == 0) {
        if (big < PAD_ON)
            return 0;
    } else {
        if (big < PAD_OFF) {
            *cur = 0;
            return -1;
        }
        if (want == *cur || big < PAD_ON)
            return 0;
    }
    *cur = want;
    return want;
}

int ui_poll(UiEvent *out, int wait_ms)
{
    SDL_Event e;
    int first = 1;
    for (;;) {
        if (repeat_due(out))
            return 1;
        int w = wait_ms;
        if (ui.hold_dir && w > 0) {   /* wake for the held direction's next repeat */
            Uint64 now = clock_ms();
            int due = ui.hold_next > now ? (int)(ui.hold_next - now) : 1;
            if (due < w)
                w = due;
        }
        int got = first && w > 0 ? SDL_WaitEventTimeout(&e, w) : SDL_PollEvent(&e);
        first = 0;
        if (!got)
            return repeat_due(out);
        out->row = out->dir = 0;
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            out->type = UE_QUIT;
            return 1;
        case SDL_EVENT_KEY_DOWN:
            ui.pad_last = 0;
            if (key_event(&e.key, out))
                return 1;
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (ui.text_mode && e.text.text && e.text.text[0]) {
                out->type = UE_TEXT;
                snprintf(out->text, sizeof(out->text), "%s", e.text.text);
                return 1;
            }
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            pad_open(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            pad_close(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            int b = e.gbutton.button, t = UE_NONE, dpad = 1;
            if (b == SDL_GAMEPAD_BUTTON_DPAD_UP)
                t = UE_UP;
            else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN)
                t = UE_DOWN;
            else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT)
                t = UE_LEFT;
            else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                t = UE_RIGHT;
            else {
                dpad = 0;
                if (b == ui.pad_confirm || b == SDL_GAMEPAD_BUTTON_START)
                    t = UE_CONFIRM;
                else if (b == ui.pad_cancel || b == SDL_GAMEPAD_BUTTON_BACK)
                    t = UE_CANCEL;
                else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)   /* where nothing is bound to it */
                    t = UE_PGUP;
                else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
                    t = UE_PGDN;
            }
            if (t != UE_NONE) {
                if (dpad)
                    hold_start(e.gbutton.which, b, t);
                ui.pad_last = 1;
                out->type = t;
                return 1;
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            hold_end(e.gbutton.which, e.gbutton.button);
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            int i = pad_slot(e.gaxis.which);
            if (i < 0 || (e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX && e.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY))
                break;
            int v = (int)e.gaxis.value * 127 / 32767;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX)
                ui.pads[i].x = v;
            else
                ui.pads[i].y = v;
            int t = stick_dir(i);
            if (t < 0)
                hold_end(e.gaxis.which, HOLD_STICK);
            else if (t > 0) {
                hold_start(e.gaxis.which, HOLD_STICK, t);
                ui.pad_last = 1;
                out->type = t;
                return 1;
            }
            break;
        }
        case SDL_EVENT_JOYSTICK_HAT_MOTION: {   /* the D-pad of a gamepad whose mapping names none: a direction pressed repeats while it is held */
            int i = pad_slot(e.jhat.which);
            if (i < 0 || e.jhat.hat != 0 || pad_has_dpad(ui.pads[i].g))
                break;
            int t = e.jhat.value & SDL_HAT_UP ? UE_UP : e.jhat.value & SDL_HAT_DOWN ? UE_DOWN : e.jhat.value & SDL_HAT_LEFT ? UE_LEFT :
                    e.jhat.value & SDL_HAT_RIGHT ? UE_RIGHT : UE_NONE;
            if (t == UE_NONE) {
                hold_end(e.jhat.which, HOLD_HAT);
                break;
            }
            hold_start(e.jhat.which, HOLD_HAT, t);
            ui.pad_last = 1;
            out->type = t;
            return 1;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            int part;
            ui.mouse_x = e.motion.x;
            ui.mouse_y = e.motion.y;
            ui.mouse_in = 1;
            if (ui.nbtn) {   /* a box is over the page: its buttons are what the mouse reaches */
                int b = button_at(e.motion.x, e.motion.y);
                if (b >= 0) {
                    out->type = UE_HOVER;
                    out->row = b;
                    return 1;
                }
                break;
            }
            int r = row_at(e.motion.x, e.motion.y, &part);
            if (r >= 0) {
                out->type = UE_HOVER;
                out->row = r;
                return 1;
            }
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            int part;
            ui.pad_last = 0;
            if (e.button.button == SDL_BUTTON_RIGHT) {
                out->type = UE_CANCEL;
                return 1;
            }
            if (e.button.button != SDL_BUTTON_LEFT)
                break;
            ui.mouse_x = e.button.x;
            ui.mouse_y = e.button.y;
            if (ui.nbtn) {
                int b = button_at(e.button.x, e.button.y);
                if (b < 0)
                    break;
                out->type = UE_CLICK;
                out->row = b;
                out->dir = 0;
                return 1;
            }
            int r = row_at(e.button.x, e.button.y, &part);
            if (r < 0)
                break;
            out->row = r;
            out->type = part ? UE_ARROW : UE_CLICK;
            out->dir = part;
            return 1;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            int part;
            ui.pad_last = 0;
            int r = ui.mouse_in && !ui.nbtn ? row_at(ui.mouse_x, ui.mouse_y, &part) : -1;
            out->type = UE_WHEEL;
            out->row = r;
            out->dir = e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0;
            if (out->dir)
                return 1;
            break;
        }
        default:
            break;
        }
    }
}

/* ---------------------------------------------------------------- pages */

void ui_begin(void)
{
    geometry();
    SDL_SetRenderDrawBlendMode(ui.ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ui.ren, UI_RGB_PAGE, 255);   /* the page's colour fills the window */
    SDL_RenderClear(ui.ren);
    {   /* the bands, from edge to edge: the header's to the top of the window, the footer's to its bottom, each with its rule */
        float w = (float)ui.w, h = (float)ui.h;
        float hy0 = snap(ui.oy + UI_HEAD_H * ui.scale), hy1 = snap(ui.oy + (UI_HEAD_H + UI_RULE_H) * ui.scale);
        float fy0 = snap(ui.oy + UI_FOOT_Y * ui.scale), fy1 = snap(ui.oy + (UI_FOOT_Y + UI_RULE_H) * ui.scale);
        if (hy1 <= hy0)
            hy1 = hy0 + 1;
        if (fy1 <= fy0)
            fy1 = fy0 + 1;
        fill_px(0, 0, w, hy0, UI_RGB_BAND, 255);
        fill_px(0, hy0, w, hy1, UI_RGB_RULE, 255);
        fill_px(0, fy0, w, fy1, UI_RGB_RULE, 255);
        fill_px(0, fy1, w, h, UI_RGB_BAND, 255);
    }
    ui.nrows = 0;
    ui.nbtn = 0;
    ui.first = ui.next_first = 0;
    ui.row_top = 0;
    ui.cuts = 0;
    ui.help_lines = 0;
}

int ui_cuts(void)
{
    return ui.cuts;
}

static void header_title(const char *title)
{
    text(UI_HEAD_X, UI_HEAD_Y, UI_SZ_TITLE, UI_RGB_TITLE, 0, title);
}

void ui_header_sub(const char *title, const char *sub)
{
    header_title(title);
    text(UI_HEAD_X + text_width(title, UI_SZ_TITLE) + UI_SUB_GAP, UI_SUB_Y, UI_SZ_SUB, UI_RGB_SUB, 0, sub);
}

void ui_header_warn(const char *title, const char *warn)
{
    header_title(title);
    text(UI_HEAD_X + text_width(title, UI_SZ_TITLE) + UI_SUB_GAP, UI_SUB_Y, UI_SZ_SUB, UI_RGB_HEAD_WARN, 0, warn);
}

float ui_header_warn_room(const char *title, const char *warn)
{
    return UI_COL_X + UI_COL_W - (UI_HEAD_X + text_width(title, UI_SZ_TITLE) + UI_SUB_GAP + text_width(warn, UI_SZ_SUB));
}

void ui_brand(const char *name)
{
    snprintf(ui.brand, sizeof(ui.brand), "%s", name ? name : "");
}

void ui_header(const char *title)
{
    header_title(title);
    if (ui.brand[0])
        text(UI_COL_X + UI_COL_W, UI_BRAND_Y, UI_SZ_BRAND, UI_RGB_BRAND, 2, ui.brand);
}

/* Cut S to the width MAXW at SIZE: the end of a path is the part that matters, so the start gives way. */
static const char *fit(const char *s, float size, float maxw, char *buf, size_t cap)
{
    if (text_width(s, size) <= maxw)
        return s;
    size_t len = strlen(s);
    for (size_t cut = 1; cut < len; cut++) {
        const char *p = s + cut;
        while ((*p & 0xC0) == 0x80)   /* not in the middle of a UTF-8 letter */
            p++;
        snprintf(buf, cap, "...%s", p);
        if (text_width(buf, size) <= maxw) {
            ui.cuts++;
            return buf;
        }
    }
    return s;
}

/* S cut at the right with "..." to fit MAXW (a label: its start is what tells it). */
static const char *fit_end(const char *s, float size, float maxw, char *buf, size_t cap)
{
    if (text_width(s, size) <= maxw)
        return s;
    size_t len = strlen(s);
    while (len > 1) {
        len--;
        while (len > 1 && (s[len] & 0xC0) == 0x80)
            len--;
        snprintf(buf, cap, "%.*s...", (int)len, s);
        if (text_width(buf, size) <= maxw) {
            ui.cuts++;
            return buf;
        }
    }
    return s;
}

/* A Home page's summary (UR_SUMMARY) has the room right of the label: SUM_W wide about SUM_CX. It is drawn at the row's size, smaller
 * (down to the unselected size) if it must be, and past that in two lines of the largest size that fits (SUM_SIZES), the lines of about
 * the same width and the first broken after a comma where it can be (the items of a list stay whole). A text that is still too long
 * ends with "..." at its end, never at its start. */

/* S in two lines at SIZE: the break (after a ", " if COMMA, else at a space) that makes the wider line the narrower. Returns the break's place, 0: none. */
static size_t sum_break(const char *s, float size, int comma)
{
    size_t len = strlen(s), best = 0;
    float bw = 0;
    char l1[512];
    for (size_t i = 1; i + 1 < len && i < sizeof(l1); i++) {
        if (comma ? (s[i - 1] != ',' || s[i] != ' ') : s[i] != ' ')
            continue;
        memcpy(l1, s, i);
        l1[i] = 0;
        float w1 = text_width(l1, size), w2 = text_width(s + i + 1, size), w = w1 > w2 ? w1 : w2;
        if (!best || w < bw) {
            best = i;
            bw = w;
        }
    }
    return best;
}

static void summary(float cy, float size, int r, int g, int b, const char *s)
{
    float sz = size;
    while (sz > UI_SUM_MIN && text_width(s, sz) > SUM_W)
        sz -= 1;
    if (text_width(s, sz) <= SUM_W) {
        text(SUM_CX, cy, sz, r, g, b, 1, s);
        return;
    }
    static const float sizes[] = {UI_SUM_TWO_1, UI_SUM_TWO_2};
    char l1[512], l2[512], buf1[512], buf2[512];
    size_t at = 0;
    for (int k = 0; k < 2 && !at; k++) {
        sz = sizes[k];
        for (int comma = 1; comma >= 0 && !at; comma--) {
            size_t i = sum_break(s, sz, comma);
            if (!i)
                continue;
            snprintf(l1, sizeof(l1), "%.*s", (int)i, s);
            if (text_width(l1, sz) <= SUM_W && text_width(s + i + 1, sz) <= SUM_W)
                at = i;
            else if (k == 1 && !comma)   /* the smallest size, a break at a space: the lines are cut */
                at = i;
        }
    }
    if (!at) {   /* no place to break (one long word): one line */
        text(SUM_CX, cy, sz, r, g, b, 1, fit_end(s, sz, SUM_W, buf1, sizeof(buf1)));
        return;
    }
    snprintf(l1, sizeof(l1), "%.*s", (int)at, s);
    snprintf(l2, sizeof(l2), "%s", s + at + 1);
    text(SUM_CX, cy - UI_SUM_LINE_DY, sz, r, g, b, 1, fit_end(l1, sz, SUM_W, buf1, sizeof(buf1)));
    text(SUM_CX, cy + UI_SUM_LINE_DY, sz, r, g, b, 1, fit_end(l2, sz, SUM_W, buf2, sizeof(buf2)));
}

void ui_rows_top(float y)
{
    ui.row_top = y;
}

/* The rows are 30 apart from ROW_TOP; a page whose rows pass the help (whose first line is at 376) shows the ones that fit, from FIRST. */
static float rows_start(void)
{
    return ui.row_top > 0 ? ui.row_top : UI_ROWS_TOP;
}

/* A track from T0 to T1 at the page's right, its thumb the SHOWN items from FIRST of N (a thumb of at least UI_THUMB_MIN, inside the track):
 * the rows of a page that do not all fit, and the lines of the log. */
static void scroll_track(float t0, float t1, int first, int shown, int n)
{
    float span = t1 - t0;
    float th0 = t0 + span * (float)first / (float)n, th1 = t0 + span * (float)(first + shown) / (float)n;
    if (th1 - th0 < UI_THUMB_MIN)
        th1 = th0 + UI_THUMB_MIN;
    if (th1 > t1) {
        th0 -= th1 - t1;
        th1 = t1;
    }
    fill(UI_TRACK_X, t0, UI_TRACK_W, span, UI_RGB_TRACK, 255);
    fill(UI_TRACK_X, th0, UI_TRACK_W, th1 - th0, UI_RGB_THUMB, 255);
}

/* how far apart the page's rows are */
static float rows_apart(const UiRow *rows, int n)
{
    return n > 0 && (rows[0].flags & UR_CLOSE) ? UI_ROW_H_CLOSE : UI_ROW_H;
}

int ui_rows_fit(const UiRow *rows, int n, int first)
{
    float y = rows_start(), rh = rows_apart(rows, n);
    int k = 0;
    if (first < 0)
        first = 0;
    for (int i = first; i < n; i++) {
        float h = rh + (i > first && (rows[i].flags & UR_GAP) ? UI_ROW_GAP : 0);
        if (y + h > ROWS_BOTTOM)
            break;
        y += h;
        k++;
    }
    return k;
}

int ui_rows_scroll(const UiRow *rows, int n, int sel, int first)
{
    if (n <= 0)
        return 0;
    if (first > n - 1)
        first = n - 1;
    if (first < 0)
        first = 0;
    if (sel < first)
        first = sel;
    while (first < sel && first + ui_rows_fit(rows, n, first) <= sel)
        first++;
    while (first > 0 && first - 1 + ui_rows_fit(rows, n, first - 1) >= n)   /* no room left empty below the last row */
        first--;
    return first;
}

void ui_rows_from(int first)
{
    ui.next_first = first;
}

void ui_rows(const UiRow *rows, int n, int sel)
{
    float y = rows_start();
    if (n > UI_MAXROWS)
        n = UI_MAXROWS;
    int first = ui.next_first < 0 || ui.next_first >= n ? 0 : ui.next_first;
    ui.next_first = 0;
    ui.first = first;
    ui.nrows = 0;
    ui.row_h = rows_apart(rows, n);
    for (int i = first; i < n; i++) {
        const UiRow *r = &rows[i];
        float h = ui.row_h + (i > first && (r->flags & UR_GAP) ? UI_ROW_GAP : 0);
        if (y + h > ROWS_BOTTOM)
            break;
        if (i > first && (r->flags & UR_GAP))
            y += UI_ROW_GAP;
        int selected = i == sel;
        float size = UI_SZ_ROW;
        UiRgb c = {UI_RGB_ROW};
        if (r->flags & UR_WARN)
            c = selected ? (UiRgb){UI_RGB_ROW_WARN_SEL} : (UiRgb){UI_RGB_ROW_WARN};
        else if (r->flags & UR_DIM)
            c = selected ? (UiRgb){UI_RGB_ROW_DIM_SEL} : (UiRgb){UI_RGB_ROW_DIM};
        else if (r->flags & UR_GREEN)
            c = selected ? (UiRgb){UI_RGB_ROW_GREEN_SEL} : (UiRgb){UI_RGB_ROW_GREEN};
        else if (selected)
            c = (UiRgb){UI_RGB_ROW_SEL};
        ui.row_y[ui.nrows] = y;
        ui.row_flags[ui.nrows] = r->flags;
        ui.nrows++;
        float cy = y + 15;
        if (selected) {   /* the bar with its stripe; an unavailable row (nothing to change) has the bar's outline only */
            if ((r->flags & UR_DIM) && !(r->flags & UR_WARN)) {
                outline(UI_COL_X, y + UI_BAR_TOP, UI_COL_W, UI_BAR_ROW_H, UI_RGB_RULE);
            } else {
                fill(UI_COL_X, y + UI_BAR_TOP, UI_COL_W, UI_BAR_ROW_H, UI_RGB_BAR, 255);
                fill(UI_COL_X, y + UI_BAR_TOP, UI_STRIPE_W, UI_BAR_ROW_H, UI_RGB_STRIPE, 255);
            }
        }
        char lbuf[512];
        float lx = UI_ROW_LABEL_X, lw = (r->flags & UR_ARROWS) ? UI_LABEL_W_ARROWS : r->value ? UI_LABEL_W_VALUE : UI_LABEL_W_ALONE;
        if (r->flags & UR_SUMMARY)   /* a summary has the room from SUM_CX - SUM_W / 2: its label ends where that room begins */
            lw = SUM_CX - SUM_W / 2 - UI_ROW_LABEL_X;
        if (r->flags & UR_TICK) {   /* a pack's tick box: outlined, with a green square in it when it is ticked; the label after it */
            const UiRgb tc = (r->flags & UR_DIM) ? (UiRgb){UI_RGB_TICK_DIM} : (UiRgb){UI_RGB_TICK};
            outline(UI_ROW_LABEL_X, cy - UI_TICK_SIZE / 2.0f, UI_TICK_SIZE, UI_TICK_SIZE, tc.r, tc.g, tc.b);
            if (r->flags & UR_ON)
                fill(UI_ROW_LABEL_X + (UI_TICK_SIZE - UI_TICK_ON_SIZE) / 2.0f, cy - UI_TICK_ON_SIZE / 2.0f, UI_TICK_ON_SIZE, UI_TICK_ON_SIZE,
                     UI_RGB_TICK_ON, 255);
            lw -= UI_TICK_LABEL_X - UI_ROW_LABEL_X;
            lx = UI_TICK_LABEL_X;
        }
        text(lx, cy, size, c.r, c.g, c.b, 0, fit_end(r->label, size, lw, lbuf, sizeof(lbuf)));
        if (r->flags & UR_CHANGED)
            fill(UI_CHANGED_X, cy - UI_CHANGED_SIZE / 2.0f, UI_CHANGED_SIZE, UI_CHANGED_SIZE, UI_RGB_CHANGED, 255);
        if (r->value && (r->flags & UR_EDIT)) {   /* typed: from the left of the value's area, a caret after it */
            char buf[512], shown[560];
            snprintf(shown, sizeof(shown), "%s_", r->value);
            const char *v = fit(shown, size, UI_EDIT_W, buf, sizeof(buf));
            text(UI_EDIT_X, cy, size, UI_RGB_EDIT, 0, v);
        } else if (r->value && (r->flags & UR_SUMMARY)) {
            summary(cy, size, c.r, c.g, c.b, r->value);
        } else if (r->value) {
            char buf[512];
            const char *v = fit(r->value, size, UI_VALUE_W, buf, sizeof(buf));
            text(UI_VALUE_CX, cy, size, c.r, c.g, c.b, 1, v);
        }
        if (r->flags & UR_ARROWS) {
            float bl = selected && ui.bounce_l ? (float)ui.bounce_l / UI_ARROW_BOUNCE_DIV : 0,
                  br = selected && ui.bounce_r ? (float)ui.bounce_r / UI_ARROW_BOUNCE_DIV : 0;
            if (!(r->flags & UR_NOLEFT))
                draw_arrow(0, UI_ARROW_L_TIP - bl, cy, UI_RGB_ARROW);
            if (!(r->flags & UR_NORIGHT))
                draw_arrow(1, UI_ARROW_R_BASE + br, cy, UI_RGB_ARROW);
        }
        y += ui.row_h;
    }
    if (first > 0 || first + ui.nrows < n)   /* what is out of sight: a track, its thumb the rows in view of all */
        scroll_track(rows_start(), ROWS_BOTTOM, first, ui.nrows, n);
    ui.row_top = 0;
    if (ui.bounce_l)
        ui.bounce_l--;
    if (ui.bounce_r)
        ui.bounce_r--;
}

/* Words of S broken into lines no wider than MAXW; returns the lines in OUT (pointers into BUF). */
static int wrap(const char *s, float size, float maxw, char *buf, size_t cap, const char **out, int maxlines)
{
    int n = 0;
    size_t used = 0;
    const char *p = s;
    while (*p && n < maxlines) {
        while (*p == ' ')
            p++;
        const char *line = p;
        const char *best = p;   /* the end of the longest fitting run of words */
        const char *q = p;
        for (;;) {
            const char *e = q;
            while (*e && *e != ' ')
                e++;
            char tmp[512];
            size_t len = (size_t)(e - line);
            if (len >= sizeof(tmp))
                len = sizeof(tmp) - 1;
            memcpy(tmp, line, len);
            tmp[len] = 0;
            if (text_width(tmp, size) > maxw && best != line)
                break;
            best = e;
            if (!*e)
                break;
            q = e + 1;
        }
        size_t len = (size_t)(best - line);
        if (used + len + 1 > cap)
            break;
        memcpy(buf + used, line, len);
        buf[used + len] = 0;
        out[n++] = buf + used;
        used += len + 1;
        p = best;
    }
    return n;
}

void ui_help(const char *help)
{
    if (!help || !*help)
        return;
    char buf[1024];
    const char *lines[UI_HELP_LINES + 1];
    int n = wrap(help, UI_SZ_HELP, UI_HELP_W, buf, sizeof(buf), lines, UI_HELP_LINES);
    ui.help_lines = n;
    for (int i = 0; i < n; i++)
        text(UI_HELP_X, UI_HELP_Y + (float)i * UI_HELP_STEP, UI_SZ_HELP, UI_RGB_HELP, 0, lines[i]);
}

/* The pad's hint, at the foot of the page, inside the frame: only while a pad was the last thing used, while confirm and
 * cancel are the right and the bottom button (the bindings the line names), and not under a help of three lines (the help
 * comes first). */
void ui_pad_hint(const char *s)
{
    if (!ui.pad_last || !s || !*s || ui.pad_confirm != SDL_GAMEPAD_BUTTON_EAST || ui.pad_cancel != SDL_GAMEPAD_BUTTON_SOUTH ||
        ui.help_lines >= UI_HELP_LINES)
        return;
    text(UI_HINT_X, UI_HINT_Y, UI_SZ_HINT, UI_RGB_HINT, 0, s);
}

/* The gamepad buttons the launcher confirms and goes back with (SDL_GamepadButton, or -1 when the binding is not a gamepad button). */
void ui_pad_buttons(int *confirm, int *cancel)
{
    *confirm = ui.pad_confirm;
    *cancel = ui.pad_cancel;
}

void ui_para(float y, const char *s)
{
    char buf[1024];
    const char *lines[UI_PARA_LINES + 1];
    int n = wrap(s, UI_SZ_PARA, UI_PARA_W, buf, sizeof(buf), lines, UI_PARA_LINES);
    for (int i = 0; i < n; i++)
        text(UI_PARA_X, y + (float)i * UI_PARA_STEP, UI_SZ_PARA, UI_RGB_PARA, 0, lines[i]);
}

void ui_line(float y, int shade, const char *s)
{
    char buf[600];
    const char *v = fit(s, UI_SZ_LINE, UI_LINE_W, buf, sizeof(buf));
    if (shade == 2)
        text(UI_LINE_X, y, UI_SZ_LINE, UI_RGB_LINE_WARN, 0, v);
    else if (shade == 1)
        text(UI_LINE_X, y, UI_SZ_LINE_DIM, UI_RGB_LINE_DIM, 0, v);
    else
        text(UI_LINE_X, y, UI_SZ_LINE, UI_RGB_LINE, 0, v);
}

void ui_bar(float y, float frac, const char *label)
{
    if (frac < 0)
        frac = 0;
    if (frac > 1)
        frac = 1;
    fill(UI_BAR_X, y - UI_BAR_UP, UI_BAR_W, UI_BAR_H, UI_RGB_BAR_BACK, 255);
    fill(UI_BAR_X, y - UI_BAR_UP, UI_BAR_W * frac, UI_BAR_H, UI_RGB_BAR_FILL, 255);
    outline(UI_BAR_X, y - UI_BAR_UP, UI_BAR_W, UI_BAR_H, UI_RGB_BAR_LINE);
    text(UI_BAR_LABEL_X, y, UI_SZ_BAR, UI_RGB_BAR_LABEL, 0, label);
}

int ui_lines(const char *const *lines, int n, int first)
{
    int fit_n = UI_LOG_LINES;
    for (int i = 0; i < fit_n && first + i < n; i++) {
        char buf[512];
        const char *l = lines[first + i];
        /* a long line is cut at the right with "..." */
        if (text_width(l, UI_SZ_LOG) > UI_LOG_W) {
            size_t len = strlen(l);
            while (len > 1) {
                len--;
                while (len > 1 && (l[len] & 0xC0) == 0x80)
                    len--;
                snprintf(buf, sizeof(buf), "%.*s...", (int)len, l);
                if (text_width(buf, UI_SZ_LOG) <= UI_LOG_W)
                    break;
            }
            l = buf;
        }
        draw_text(UI_LOG_X, UI_LOG_Y + (float)i * UI_LOG_STEP, UI_SZ_LOG, UI_RGB_LOG, 255, 0, l);
    }
    if (n > fit_n)   /* more than fits: the track of a page of rows, its thumb the lines in view of all */
        scroll_track(UI_ROWS_TOP, ROWS_BOTTOM, first, n - first < fit_n ? n - first : fit_n, n);
    return fit_n;
}

void ui_message(const char *msg, const char *const *buttons, int nb, int sel)
{
    fill_px(0, 0, (float)ui.w, (float)ui.h, UI_RGB_VEIL, UI_A_VEIL);   /* the whole window waits behind the question */
    char buf[1400];
    const char *lines[UI_MSG_LINES + 1];
    int n = wrap(msg, UI_SZ_MSG, UI_MSG_TEXT_W, buf, sizeof(buf), lines, UI_MSG_LINES);
    float h = UI_MSG_TOP + (float)n * UI_MSG_STEP + UI_MSG_BOTTOM;
    float y0 = (UI_H - h) / 2;
    fill(UI_MSG_X, y0, UI_MSG_W, h, UI_RGB_BOX, 255);
    outline(UI_MSG_X, y0, UI_MSG_W, h, UI_RGB_BOX_LINE);
    for (int i = 0; i < n; i++)
        text(UI_MSG_CX, y0 + UI_MSG_FIRST + (float)i * UI_MSG_STEP, UI_SZ_MSG, UI_RGB_BOX_TEXT, 1, lines[i]);
    float bx = UI_MSG_CX - (float)(nb - 1) * UI_BTN_HALF;
    ui.nbtn = nb > UI_MSG_MAXBTN ? UI_MSG_MAXBTN : nb;
    ui.btn_y = y0 + h - UI_BTN_UP;
    for (int i = 0; i < ui.nbtn; i++)
        ui.btn_x[i] = bx + (float)i * (2 * UI_BTN_HALF);
    for (int i = 0; i < nb; i++) {   /* a button: a box about its place; the chosen one the bar with an underline; every label at the plain size */
        float cx = bx + (float)i * (2 * UI_BTN_HALF), cy = y0 + h - UI_BTN_UP;
        float bw = text_width(buttons[i], UI_SZ_MSG) + 2 * UI_BTN_PAD;   /* a longer label widens its box, up to its zone */
        if (bw < UI_BTN_W)
            bw = UI_BTN_W;
        if (bw > 2 * UI_BTN_HIT_W)
            bw = 2 * UI_BTN_HIT_W;
        float bx0 = cx - bw / 2.0f, by0 = cy - UI_BTN_H / 2.0f;
        if (i == sel) {
            fill(bx0, by0, bw, UI_BTN_H, UI_RGB_BTN_BAR, 255);
            fill(bx0, by0 + UI_BTN_H - UI_BTN_UNDER_H, bw, UI_BTN_UNDER_H, UI_RGB_BTN_UNDER, 255);
            text(cx, cy, UI_SZ_MSG, UI_RGB_BTN_SEL, 1, buttons[i]);
        } else {
            outline(bx0, by0, bw, UI_BTN_H, UI_RGB_BTN_LINE);
            text(cx, cy, UI_SZ_MSG, UI_RGB_BTN, 1, buttons[i]);
        }
    }
}

void ui_end(void)
{
    SDL_RenderPresent(ui.ren);
}

int ui_readback(uint64_t *hash, const char *png_path)
{
    SDL_Surface *s = SDL_RenderReadPixels(ui.ren, NULL);
    if (!s)
        return -1;
    SDL_Surface *c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    if (!c)
        return -1;
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < c->h; y++) {
        const unsigned char *row = (const unsigned char *)c->pixels + (size_t)y * (size_t)c->pitch;
        for (int x = 0; x < c->w * 4; x++)
            h = (h ^ row[x]) * 1099511628211ull;
    }
    *hash = h;
    if (png_path)
        SDL_SavePNG(c, png_path);
    SDL_DestroySurface(c);
    return 0;
}
