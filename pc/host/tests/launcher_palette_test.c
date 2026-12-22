/*
 * The launcher's palette test (development builds): each text colour of the launcher's drawing against the surface it is drawn on,
 * by WCAG 2's contrast ratio (each channel c/255 made linear: c/12.92 at or under 0.03928, else ((c + 0.055)/1.055) to the power
 * 2.4; the luminance 0.2126 R + 0.7152 G + 0.0722 B; the ratio (lighter + 0.05)/(darker + 0.05)). The colours are the UI_RGB_* names
 * of launcher_ui.h, which launcher_ui.c draws from: this file keeps no copy of their numbers, only which text is drawn on which surface
 * and by which function.
 *
 *   host_launcher_palette_test          every pair is at least 4.5 to 1, or is on the list of known findings (printed KNOWN, with its
 *                                       ratio): a pair that is under 4.5 and not listed fails, and so does a listed pair that has reached 4.5
 *                                       (it is taken off the list), so that the list stays exact
 *   host_launcher_palette_test ctl      the control: the unavailable row's grey is made darker in this program's own copy; its lines,
 *                                       and only its lines, must then fail
 *   host_launcher_palette_test listctl  the control of the list: a pair over 4.5 is put on it, which must then fail
 *
 * Under the veil of a question the page is dimmed; its texts are printed below the pairs, with their ratios, as information (the page
 * waits behind the question and is not read). Colours that are not text (rules, arrows, marks) are printed the same way.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launcher_ui.h"

#define MIN_RATIO 4.5

typedef struct Color {
    const char *name;
    int c[3];
} Color;

enum { S_PAGE, S_BAND, S_BOX, S_BAR, S_COUNT };
static const Color k_surface[S_COUNT] = {
    {"page", {UI_RGB_PAGE}},
    {"band", {UI_RGB_BAND}},
    {"box", {UI_RGB_BOX}},
    {"bar", {UI_RGB_BAR}},
};

/* every text colour the drawing has, by name; the variable is this program's own copy (ctl darkens one) */
static Color g_text[] = {
    {"title", {UI_RGB_TITLE}},
    {"sub", {UI_RGB_SUB}},
    {"head_warn", {UI_RGB_HEAD_WARN}},
    {"brand", {UI_RGB_BRAND}},
    {"row", {UI_RGB_ROW}},
    {"row_sel", {UI_RGB_ROW_SEL}},
    {"row_dim", {UI_RGB_ROW_DIM}},
    {"row_dim_sel", {UI_RGB_ROW_DIM_SEL}},
    {"row_green", {UI_RGB_ROW_GREEN}},
    {"row_green_sel", {UI_RGB_ROW_GREEN_SEL}},
    {"row_warn", {UI_RGB_ROW_WARN}},
    {"row_warn_sel", {UI_RGB_ROW_WARN_SEL}},
    {"edit", {UI_RGB_EDIT}},
    {"help", {UI_RGB_HELP}},
    {"para", {UI_RGB_PARA}},
    {"log", {UI_RGB_LOG}},
    {"hint", {UI_RGB_HINT}},
    {"line", {UI_RGB_LINE}},
    {"line_dim", {UI_RGB_LINE_DIM}},
    {"line_warn", {UI_RGB_LINE_WARN}},
    {"bar_label", {UI_RGB_BAR_LABEL}},
    {"box_text", {UI_RGB_BOX_TEXT}},
    {"btn", {UI_RGB_BTN}},
    {"btn_sel", {UI_RGB_BTN_SEL}},
};
#define N_TEXT ((int)(sizeof(g_text) / sizeof(g_text[0])))

typedef struct Pair {
    const char *text;
    int surface;
    const char *func;   /* the function of launcher_ui.c that draws the text on the surface */
} Pair;

static const Pair k_pairs[] = {
    {"title", S_BAND, "ui_header"},
    {"sub", S_BAND, "ui_header_sub"},
    {"head_warn", S_BAND, "ui_header_warn"},
    {"brand", S_BAND, "ui_header"},
    {"row", S_PAGE, "ui_rows"},
    {"row_sel", S_BAR, "ui_rows (the selected row's label and value)"},
    {"row_sel", S_BAR, "summary, drawn by ui_rows (the selected summary)"},
    {"row_dim", S_PAGE, "ui_rows"},
    {"row_dim_sel", S_PAGE, "ui_rows (the bar's outline only: the text stays on the page)"},
    {"row_green", S_PAGE, "ui_rows"},
    {"row_green_sel", S_BAR, "ui_rows (the selected Defaults row)"},
    {"row_warn", S_PAGE, "ui_rows"},
    {"row_warn_sel", S_BAR, "ui_rows (the selected warning)"},
    {"edit", S_BAR, "ui_rows (a typed value)"},
    {"help", S_BAND, "ui_help"},
    {"para", S_PAGE, "ui_para"},
    {"log", S_PAGE, "ui_lines"},
    {"hint", S_BAND, "ui_pad_hint"},
    {"line", S_PAGE, "ui_line"},
    {"line_dim", S_PAGE, "ui_line"},
    {"line_warn", S_PAGE, "ui_line"},
    {"bar_label", S_PAGE, "ui_bar"},
    {"box_text", S_BOX, "ui_message"},
    {"btn", S_BOX, "ui_message"},
    {"btn_sel", S_BAR, "ui_message (the chosen button's label on its bar)"},
};
#define N_PAIRS ((int)(sizeof(k_pairs) / sizeof(k_pairs[0])))

/* The known findings: a pair "TEXT@SURFACE" that is under 4.5 and is kept as it is until a step brings it over. None today. */
static const char *g_known[] = {NULL, NULL};

/* The text colours the drawing never puts on a surface (a pair that is asked about, and is not drawn). */
static const Pair k_not_drawn[] = {
    {"row_dim", S_BOX, "ui_message draws the question in box_text and its buttons in btn and btn_sel only"},
    {"row_dim", S_BAR, "ui_rows gives a selected unavailable row the bar's outline only, never the bar"},
    {"btn_sel", S_BOX, "ui_message draws the chosen button's label on the bar of its box, never on the box"},
};

static double lin(int v)
{
    double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double lum(const int *c)
{
    return 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2]);
}

static double ratio(const int *a, const int *b)
{
    double la = lum(a), lb = lum(b);
    if (la < lb) {
        double t = la;
        la = lb;
        lb = t;
    }
    return (la + 0.05) / (lb + 0.05);
}

static Color *text_named(const char *name)
{
    for (int i = 0; i < N_TEXT; i++)
        if (!strcmp(g_text[i].name, name))
            return &g_text[i];
    fprintf(stderr, "launcher_palette: no text colour named %s\n", name);
    exit(2);
}

static int is_known(const char *key)
{
    for (int i = 0; g_known[i]; i++)
        if (!strcmp(g_known[i], key))
            return 1;
    return 0;
}

/* A colour under the veil: black at UI_A_VEIL of 255 over it, each channel rounded as the information lines say. */
static void veiled(const int *in, int *out)
{
    static const int veil[3] = {UI_RGB_VEIL};
    for (int i = 0; i < 3; i++)
        out[i] = (int)floor(veil[i] * (UI_A_VEIL / 255.0) + in[i] * (1.0 - UI_A_VEIL / 255.0) + 0.5);
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "";
    if (!strcmp(mode, "ctl")) {   /* the control: one token, darker than any surface lets it be read */
        Color *t = text_named("row_dim");
        t->c[0] = t->c[1] = t->c[2] = 90;
    }
    if (!strcmp(mode, "listctl"))   /* the control of the list: a pair that reads well, said to be a finding */
        g_known[0] = "title@band";

    int failed = 0, known = 0;
    printf("launcher_palette: %d text colours on %d surfaces, the least ratio %.1f to 1 (WCAG 2)\n", N_TEXT, S_COUNT, MIN_RATIO);
    for (int i = 0; i < N_PAIRS; i++) {
        const Pair *p = &k_pairs[i];
        const Color *t = text_named(p->text);
        const Color *s = &k_surface[p->surface];
        char key[80];
        snprintf(key, sizeof(key), "%s@%s", p->text, s->name);
        double r = ratio(t->c, s->c);
        const char *verdict;
        if (r >= MIN_RATIO) {
            verdict = is_known(key) ? "FAIL (on the list of known findings, and over 4.5: take it off)" : "ok";
        } else if (is_known(key)) {
            verdict = "KNOWN";
        } else {
            verdict = "FAIL (under 4.5)";
        }
        if (!strncmp(verdict, "FAIL", 4))
            failed++;
        if (!strcmp(verdict, "KNOWN"))
            known++;
        printf("pair %-14s on %-5s %-12s %d,%d,%d on %d,%d,%d  %.4f  %s\n", p->text, s->name, p->func, t->c[0], t->c[1], t->c[2], s->c[0],
               s->c[1], s->c[2], r, verdict);
    }
    for (size_t i = 0; i < sizeof(k_not_drawn) / sizeof(k_not_drawn[0]); i++) {
        const Pair *p = &k_not_drawn[i];
        const Color *t = text_named(p->text);
        const Color *s = &k_surface[p->surface];
        printf("pair %-14s on %-5s not drawn: %s (would be %.4f)\n", p->text, s->name, p->func, ratio(t->c, s->c));
    }
    /* what is not text, and the page under the veil: information, no verdict */
    static const Color nontext[] = {
        {"rule", {UI_RGB_RULE}}, {"arrow", {UI_RGB_ARROW}}, {"stripe", {UI_RGB_STRIPE}}, {"tick", {UI_RGB_TICK}},
        {"tick_dim", {UI_RGB_TICK_DIM}}, {"tick_on", {UI_RGB_TICK_ON}}, {"changed", {UI_RGB_CHANGED}}, {"track", {UI_RGB_TRACK}},
        {"thumb", {UI_RGB_THUMB}}, {"bar_back", {UI_RGB_BAR_BACK}}, {"bar_fill", {UI_RGB_BAR_FILL}}, {"bar_line", {UI_RGB_BAR_LINE}},
    };
    for (size_t i = 0; i < sizeof(nontext) / sizeof(nontext[0]); i++)
        printf("info (not text) %-9s on page %d,%d,%d  %.4f\n", nontext[i].name, nontext[i].c[0], nontext[i].c[1], nontext[i].c[2],
               ratio(nontext[i].c, k_surface[S_PAGE].c));
    printf("info (not text) box_line  on box  %.4f\n", ratio((const int[3]){UI_RGB_BOX_LINE}, k_surface[S_BOX].c));
    printf("info (not text) btn_line  on box  %.4f\n", ratio((const int[3]){UI_RGB_BTN_LINE}, k_surface[S_BOX].c));
    printf("info (not text) btn_bar   on box  %.4f\n", ratio((const int[3]){UI_RGB_BTN_BAR}, k_surface[S_BOX].c));
    printf("info (not text) btn_under on bar  %.4f\n", ratio((const int[3]){UI_RGB_BTN_UNDER}, k_surface[S_BAR].c));
    int vp[3];
    veiled(k_surface[S_PAGE].c, vp);
    printf("info (under the veil, alpha %d) the page %d,%d,%d\n", UI_A_VEIL, vp[0], vp[1], vp[2]);
    for (int i = 0; i < N_PAIRS; i++) {
        if (k_pairs[i].surface != S_PAGE)
            continue;
        int vt[3];
        veiled(text_named(k_pairs[i].text)->c, vt);
        printf("info (under the veil) %-14s %d,%d,%d  %.4f\n", k_pairs[i].text, vt[0], vt[1], vt[2], ratio(vt, vp));
    }
    printf("launcher_palette: %d pairs, %d known, %d failed\n", N_PAIRS, known, failed);
    return failed ? 1 : 0;
}
