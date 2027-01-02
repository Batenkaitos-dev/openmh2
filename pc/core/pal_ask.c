/*
 * What the player is asked and told about a hunter's Frontier equipment (include/pal.h: Pal_HunterAsk, Pal_HunterTold), on the game's own hunter selection.
 *
 * With Frontier's content off, a hunter whose file beside the card (io/front_file.h) says that he wears something of Frontier's is not loaded before the player has said so. The question stands in the
 * game's own window, is answered with the game's own buttons, and its first answer is to go back. Without such a file nothing is asked, and the selection is the original's. With the content on
 * nothing is asked either, but the player is told what the load could not give back.
 *
 * A hunter made with the content off in the slot of one who has such a file, with his name, sex and face, would be taken for him: the file knows a hunter by these alone. The card holds nothing that
 * tells the two apart for sure (an older copy of the same hunter has played less too), but the moment he is made does: once he is on the card, the file of the one before is put aside.
 *
 * PAL_ASKS: a release without the content holds none of it, neither words nor reader: nobody can own such a piece there, and a release names nothing of Frontier's. The release that brings the content
 * needs it in both cores, and builds its base core with PAL_ASKS=1.
 */
#include "common.h"
#include "pal.h"

#ifndef PAL_ASKS
#define PAL_ASKS 0
#endif





#if PAL_ASKS
#include "draw_helpers.h"
#include "font.h"
#include "hud.h"
#include "io/io.h"
#include "io/io_host.h"
#include "kernel/kern.h"
#include "libc.h"
#include "pal_ask.h"
#include "player.h"
#include "save.h"
#include "sound.h"
#include "text.h"
#include "window.h"

s32 Str_Length(char *s);

/* the words, from the port's one table of texts */
#include "../host/launcher_text.h"
#define X(id, s) static const char id##_S[] __attribute__((unused)) = s;
ATEXTS(X)
#undef X

#define PAD_YES 0x20            /* the game's pad words: decide, cancel, left and right */
#define PAD_NO 0x40
#define PAD_LEFT 0x800
#define PAD_RIGHT 0x400

#define STAND_IN 156            /* the starting Sword and Shield, which the card holds in the place of a Frontier weapon */

#define COLUMNS 50              /* half-width letters of 10 dots on a line of the window */
#define LINE 24
#define LEFT 70
#define TOP 60

enum { SHUT, ASKING, TELLING };

static u64 sMadePrint;          /* a hunter is being made with the content off: his print, */
static u32 sMadeSlot;           /* and his slot plus one; 0: none is */

static struct {
    u8 open;
    u8 go;          /* the cursor stands on the second answer */
    u8 told;        /* a hunter was loaded: what there is to say of it comes next */
    u8 next;        /* the number of the thing said next */
    s32 what;       /* TELLING: PAL_NOTICE_*, and the count above it */
} sAsk;

/* SHOWN; a development build that plays a session again shows what that one did at this moment, since the file beside the card is no part of it. */
static s32 Shown(s32 shown)
{
    return shown;
}

/* How many things of Frontier's the hunter S of the card's SLOT in PORT wore at his last save with the content on, and would wear again: the ones whose place he has not filled since. */
static s32 Worn(const SaveData *s, u32 slot, u32 port)
{
    const char *card = IoMc_Path((int)port);
    u8 worn[SAVE_EQUIP_COUNT];
    s32 n = 0, k;
    u16 hand = s->equipIdx[SAVE_EQUIP_WEAPON];






    if (!card || HostFront_Worn(card, slot, Front_Print(s, slot), worn) == 0) {
        return 0;
    }
    n += worn[SAVE_EQUIP_WEAPON] != 0 && hand < 500 && s->box[hand].type == EQUIP_BLADE && s->box[hand].id == STAND_IN;
    for (k = SAVE_EQUIP_LEGS; k < SAVE_EQUIP_COUNT; k++) {
        n += worn[k] != 0 && s->equipIdx[k] == BOX_NONE;
    }
    return n;
}

s32 Pal_HunterAsk(const SaveData *s, u32 slot, u32 port, s32 yes, u32 pressed, u32 held)
{
    if (sAsk.open != ASKING) {
        if (yes == 0) {
            return PAL_ASK_NONE;
        }
        sMadeSlot = 0;      /* one who was made and never written is gone: what is written from now on is this one */
        sAsk.open = Shown(Worn(s, slot, port)) != 0 ? ASKING : SHUT;
        sAsk.go = 0;
        sAsk.told = sAsk.open == SHUT;
        sAsk.next = 0;
        return sAsk.open == ASKING ? PAL_ASK_OPEN : PAL_ASK_NONE;
    }
    if ((pressed & PAD_NO) || ((pressed & PAD_YES) && sAsk.go == 0)) {
        sAsk.open = SHUT;
        return PAL_ASK_BACK;
    }
    if (pressed & PAD_YES) {
        sAsk.open = SHUT;
        sAsk.told = 1;
        return PAL_ASK_NONE;
    }
    if (((held & PAD_LEFT) && sAsk.go != 0) || ((held & PAD_RIGHT) && sAsk.go == 0)) {
        sAsk.go ^= 1;
        Sound_PlaySeFlat(0, 18, 0);
    }
    return PAL_ASK_OPEN;
}

void Pal_HunterMade(const SaveData *s, u32 slot)
{





    sMadeSlot = slot + 1;
    sMadePrint = Front_Print(s, slot);
}

void Pal_HunterWritten(u32 slot, u32 port)
{
    const char *card = IoMc_Path((int)port);

    if (sMadeSlot != slot + 1) {
        return;
    }
    sMadeSlot = 0;
    if (card) {
        HostFront_Retire(card, slot, sMadePrint);
    }
}

s32 Pal_HunterTold(u32 pressed)
{
    if (sAsk.open == TELLING) {
        if (pressed & PAD_YES) {
            sAsk.open = SHUT;
            Sound_PlaySeFlat(0, 18, 0);
        }
        return 1;
    }
    if (sAsk.told == 0) {
        return 0;
    }
    {
        s32 what = 0;





        what = Shown(what);
        sAsk.next++;
        if (what == 0) {
            sAsk.told = 0;
            return 0;
        }
        sAsk.what = what;
        sAsk.open = TELLING;
    }
    return 1;
}

/* TEXT in lines of COLUMNS letters, broken at its spaces, from Y down; the Y after the last one. */
static s32 Lines(const char *text, s32 y)
{
    char line[COLUMNS + 1];
    s32 n, k;
    while (*text != 0) {
        for (n = 0, k = 0; text[k] != 0 && k <= COLUMNS; k++) {
            if (text[k] == ' ') {
                n = k;
            }
        }
        if (text[k] == 0 && k <= COLUMNS) {
            n = k;
        }
        if (n == 0) {
            n = COLUMNS;
        }
        for (k = 0; k < n; k++) {
            line[k] = text[k];
        }
        line[n] = 0;
        Text_PrintfAt(LEFT, y, 0, "%s", line);
        y += LINE;
        for (text += n; *text == ' '; text++) {
        }
    }
    return y;
}

static s32 Rows(const char *text)
{
    s32 rows = 0, n, k;
    while (*text != 0) {
        for (n = 0, k = 0; text[k] != 0 && k <= COLUMNS; k++) {
            if (text[k] == ' ') {
                n = k;
            }
        }
        if (text[k] == 0 && k <= COLUMNS) {
            n = k;
        }
        rows++;
        for (text += n != 0 ? n : COLUMNS; *text == ' '; text++) {
        }
    }
    return rows;
}

static void Answer(s32 x, s32 y, const char *text, s32 on)
{
    if (on != 0) {
        Menu_DrawGlowBar(x - 10, y - 2, Str_Length((char *)text) * 10 + 20, LINE, 0xFF20C0C0);
    }
    Text_PrintfAt(x, y, on != 0 ? 5 : 0, "%s", text);
}

s32 Pal_HunterAskDraw(void)
{
    static char said[200];
    const char *title, *body, *more = "";
    Frame f = {50, TOP - 12, 540, 0, 4, 0xFFFFFFFF, 0xE0FFFFFF};
    s32 y, tell = sAsk.what & 0xFF, count = sAsk.what >> 8;

    if (sAsk.open == SHUT) {
        return 0;
    }
    if (sAsk.open == ASKING) {
        title = T_FQ_TITLE_S;
        body = T_FQ_BODY_S;
        more = T_FQ_HOW_S;
    } else {
        title = T_FN_TITLE_S;
        body = tell == PAL_NOTICE_BEFORE ? T_FN_BEFORE_S : tell == PAL_NOTICE_DAMAGED ? T_FN_DAMAGED_S : said;
        if (body == said) {
            sprintf(said, tell == PAL_NOTICE_FULL ? T_FN_FULL_S : T_FN_MISSING_S, count);
        }
    }
    f.h = (Rows(body) + Rows(more) + 3) * LINE + (*more != 0 ? LINE / 2 : 0) + 24;
    Font_SetSpacing(20, 20);
    WindowFrame_Draw(&f, 0);
    Text_PrintfAt(LEFT, TOP, 5, "%s", title);
    y = Lines(body, TOP + LINE + LINE / 2);
    if (*more != 0) {
        y = Lines(more, y + LINE / 2);
    }
    y += LINE / 2;
    if (sAsk.open == ASKING) {
        Answer(LEFT + 90, y, T_FQ_BACK_S, sAsk.go == 0);
        Answer(LEFT + 250, y, T_FQ_GO_S, sAsk.go != 0);
    } else {
        Answer(LEFT + 230, y, T_FN_OK_S, 1);
    }
    return 1;
}

#else

s32 Pal_HunterAsk(const struct SaveData *s, u32 slot, u32 port, s32 yes, u32 pressed, u32 held)
{
    (void)s, (void)slot, (void)port, (void)yes, (void)pressed, (void)held;
    return PAL_ASK_NONE;
}

void Pal_HunterMade(const struct SaveData *s, u32 slot)
{
    (void)s, (void)slot;
}

void Pal_HunterWritten(u32 slot, u32 port)
{
    (void)slot, (void)port;
}

s32 Pal_HunterTold(u32 pressed)
{
    (void)pressed;
    return 0;
}

s32 Pal_HunterAskDraw(void)
{
    return 0;
}

#endif
