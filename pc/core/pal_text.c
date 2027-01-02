/* The text pack's replacements in the game's lines (PC_TEXT and the macros beside it in include/pal.h).
 *
 * What the game holds stays the original with a pack too: its strings, their lengths, what it compares, saves and sends. Only what
 * the text layer draws is replaced. So a pack with one row for a template and one for each name shows every line that the game puts
 * together from them:
 * - a string that is drawn is looked up as a whole;
 * - a string that a %s puts into a drawn line is looked up by itself (Pal_TextFormat);
 * - a line that the game makes first and draws later (sprintf, strcpy, strcat: the hooks of crt_text.h) is made a second time from the
 *   pack's template and the pack's names, and kept beside the game's own (Host_TextMade). When the line is drawn, that is drawn.
 * A row for the whole line wins over its parts.
 *
 * What a player typed is never replaced (names, chat, comments): a string is put in from the pack only when it is the game's own. That is
 * a string of the program's data, or one that the game made of such strings. Everything else in memory (the card, the network, the
 * keyboard, a file of the disc) is put in as it is. A whole string from there is looked up, as it always was, unless it stands where
 * typed text is kept or is one of the names in play (IsTyped).
 *
 * Without a pack's table every function here gives back what it was given. */
#include "common.h"
#include "libc.h"
#include "ee_stdarg.h"

#include "chat_log.h"



#include "crt/crt_text.h"
#include "io/io_host.h"
#include "kernel/kern.h"
#include "lobby_state.h"
#include "pal.h"
#include "pal_core.h"
#include "pal_ovcall.h"
#include "host.h"
#include "player.h"
#include "save.h"
#include "scene.h"
#include "syssave.h"
#include "text.h"

#define PARTY_SLOTS 4  /* a quest's players (gMemberNames, gPlayerIds) */
#define NAME_ROOM 17   /* a member's name with its NUL */
#define SPEAKER_SYSTEM 255   /* ChatLine.who and ChatLogLine.color[0]: no player said the line */

int Pal_TextPack KERN_HOSTBSS;   /* pal.h */

extern char gMyName[NAME_ROOM];
extern char gMemberNames[PARTY_SLOTS][NAME_ROOM];
extern NetUser gNetUsers[LOBBY_MEMBER_COUNT];
extern char gDefaultPhrases[PHRASE_COUNT][PHRASE_LEN];

/* ---- strings ---- */

#define IN(p, first, size) ((const char *)(p) >= (const char *)(first) && (const char *)(p) < (const char *)(first) + (size))
#define PAIR_AT(s) (SJIS_IS_LEAD((u8)(s)[0]) && (s)[1])   /* a two-byte character */

/* The bytes of the character or ~ code at s: a control code is kept whole. */
static u32 UnitLen(const char *s)
{
    if (PAIR_AT(s))
        return 2;
    if (*s == '~') {
        if (s[1] == '~' || s[1] == '%')
            return 2;
        if (s[1] >= 'A' && s[1] <= 'C' && s[2] && s[3])
            return 4;
    }
    return 1;
}

/* Cuts s at a whole character so that it takes at most room bytes with its NUL. */
static void CutWhole(char *s, u32 room)
{
    u32 i = 0;
    while (s[i]) {
        u32 n = UnitLen(s + i);
        if (i + n >= room) {
            s[i] = 0;
            return;
        }
        i += n;
    }
}

/* At most n bytes of s added to the string out, which takes at most room bytes and is cut at a whole character. */
static void Append(char *out, u32 room, const char *s, u32 n)
{
    u32 at = strlen(out), i;
    for (i = 0; i < n && s[i] && at + i + 1 < room; i++)
        out[at + i] = s[i];
    out[at + i] = 0;
    if (i < n && s[i])
        CutWhole(out, room - 1);   /* a character whose second byte had no room goes too */
}

/* 1 when the string has more in it than spaces and ~ codes. */
static int HasWords(const char *s, const char *end)
{
    while (s < end && *s) {
        if (*s == '~')
            s += UnitLen(s);
        else if (*s == ' ')
            s++;
        else if ((u8)s[0] == 0x81 && (u8)s[1] == 0x40)   /* the full-width space */
            s += 2;
        else
            return 1;
    }
    return 0;
}

/* The overlays' images as they were loaded: a copy for each window, made at the first question after a load. */
static struct Image {
    int id;
    const char *at;
    u32 size;
    char *copy;
} sImage[PAL_OVCALL_WINDOWS] KERN_HOSTBSS;

/* 1 for a string of the program itself: the executable's, or that of an overlay, where it still stands as it was loaded. The content pack's names and descriptions count as the program's. */
static int InProgram(const char *s)
{
    int i;
    if (Host_TextInProgram(s))
        return 1;




    for (i = 0; i < PAL_OVCALL_WINDOWS; i++) {
        struct Image *m = &sImage[i];
        const char *at;
        u32 size;
        int id = Pal_OverlayImage(i, &at, &size);
        if (id != m->id || at != m->at || size != m->size) {
            Host_Free(m->copy);
            m->copy = id && size ? Host_Alloc(size) : NULL;
            if (m->copy)
                __builtin_memcpy(m->copy, at, size);
            m->id = id;
            m->at = at;
            m->size = size;
        }
        if (m->copy && IN(s, at, size))
            return Host_TextStands(s, at, m->copy, size);
    }
    return 0;
}

/* ---- what a player typed ---- */

/* 1 for a string that is one of the names in play. */
static int IsName(const char *s)
{
    u32 i;
    if (!strcmp((void *)s, gMyName) || !strcmp((void *)s, gSave.name) || !strcmp((void *)s, gSave.poogieName) ||
        !strcmp((void *)s, gSave.comment))
        return 1;
    for (i = 0; i < PLAYER_SLOTS; i++)
        if (!strcmp((void *)s, gPlayers[i].name))
            return 1;
    for (i = 0; i < PARTY_SLOTS; i++)
        if (!strcmp((void *)s, gMemberNames[i]))
            return 1;
    for (i = 0; i < LOBBY_MEMBER_COUNT; i++)
        if (!strcmp((void *)s, gNetUsers[i].name) || !strcmp((void *)s, gLobbyState.members[i].name))
            return 1;
    return 0;
}

/* 1 for a chat phrase that is still the game's own. */
static int IsDefaultPhrase(const char *s)
{
    u32 i;
    for (i = 0; i < PHRASE_COUNT; i++)
        if (!strcmp((void *)s, gDefaultPhrases[i]))
            return 1;
    return 0;
}

/* 1 for a string that a player typed: by where it stands, or because it is one of the names. The system's own lines of the chat are the
 * game's. */
static int IsTyped(const char *s)
{
    if (IN(s, gChat.lines, sizeof(gChat.lines)))
        return gChat.lines[(u32)(s - (const char *)gChat.lines) / sizeof(gChat.lines[0])].who != SPEAKER_SYSTEM;
    if (IN(s, gChatLog.lines, sizeof(gChatLog.lines)))
        return gChatLog.lines[(u32)(s - (const char *)gChatLog.lines) / sizeof(gChatLog.lines[0])].color[0] != SPEAKER_SYSTEM;
    if (IN(s, &gSysSave, sizeof(gSysSave)))
        return !IsDefaultPhrase(s);
    return IN(s, &gSave, sizeof(gSave)) || IN(s, gNetUsers, sizeof(gNetUsers)) ||
           IN(s, gLobbyState.members, sizeof(gLobbyState.members)) || IsName(s);
}

/* ---- one string ---- */

/* The line that the text layer printed last: it is finished, and what prints it on takes it as it is. */
static struct Done {
    const char *at;
    u32 len;
    u32 sum;
} sDone KERN_HOSTBSS;
/* What PC_TEXT answered last for a string that is about to be used as a format. plain: the answer is a finished line, no format. */
static struct Swap {
    const char *own, *with;
    int plain;
} sSwap KERN_HOSTBSS;
/* The notice window's replacement, which is drawn line by line from its middle (Pal_TextNotice). */
static struct Typing {
    const char *at;
    u32 len;
} sNotice KERN_HOSTBSS;

static u32 SumOf(const char *s, u32 *len)
{
    u32 h = 2166136261u, n = 0;   /* FNV-1a */
    for (; s[n]; n++)
        h = (h ^ (u8)s[n]) * 16777619u;
    *len = n;
    return h;
}

static int IsDone(const char *s)
{
    u32 len;
    return s == sDone.at && SumOf(s, &len) == sDone.sum && len == sDone.len;
}

/* 1 for a format that takes an argument. */
static int TakesArgs(const char *fmt)
{
    for (; *fmt; fmt += PAIR_AT(fmt) ? 2 : 1) {
        if (*fmt != '%')
            continue;
        if (fmt[1] == '%') {
            fmt++;
            continue;
        }
        while (fmt[1] && strchr("-+ #0123456789.*hlLq", fmt[1]))
            fmt++;
        if (fmt[1] && strchr("diouxXcspfeEgG", fmt[1]))
            return 1;
    }
    return 0;
}

/* What the pack makes of a string that is drawn as a whole: s itself when it has nothing. */
static const char *Whole(const char *s, int *plain)
{
    const char *with;
    int kind, own;
    *plain = 0;
    if (!s || !*s || IsDone(s))
        return s;
    if (sNotice.at && IN(s, sNotice.at, sNotice.len)) {
        *plain = 1;
        return s;
    }
    kind = Host_TextMadeOf(s, &with);
    if (kind == TEXT_MADE_TYPED)
        return s;
    if (kind == TEXT_MADE_OWN && with) {
        *plain = !TakesArgs(s);   /* (a format that was copied is still one) */
        return with;
    }
    with = Host_TextRow(s);
    own = kind == TEXT_MADE_OWN || (kind == TEXT_MADE_NONE && InProgram(s));
    return with && (own || !IsTyped(s)) ? with : s;
}

/* What a string is (TEXT_MADE_*), and what the pack makes of it when it is put into a line (NULL: as it is). */
static int PartOf(const char *s, const char **with)
{
    int kind;
    *with = NULL;
    if (!*s || IsDone(s))
        return TEXT_MADE_NONE;
    kind = Host_TextMadeOf(s, with);
    if (kind != TEXT_MADE_NONE)
        return kind;
    if (InProgram(s)) {
        *with = Host_TextRow(s);
        return TEXT_MADE_OWN;
    }
    if (IsTyped(s))
        return TEXT_MADE_TYPED;
    if (IsDefaultPhrase(s))
        *with = Host_TextRow(s);
    return TEXT_MADE_NONE;
}

/* ---- printing ---- */

/* What the strings put into the line that is being printed were, and the last of them that has words, as the game has it. */
static struct Seen {
    int own, typed, other;
    u32 len, sum;
} sSeen KERN_HOSTBSS;

/* The argument of a %s, from the pack. */
static const char *Insert(const char *s)
{
    const char *with;
    int kind = PartOf(s, &with);
    if (HasWords(s, s + strlen(s))) {
        sSeen.own |= kind == TEXT_MADE_OWN;
        sSeen.typed |= kind == TEXT_MADE_TYPED;
        sSeen.other |= kind != TEXT_MADE_OWN && kind != TEXT_MADE_TYPED;
        sSeen.sum = SumOf(s, &sSeen.len);
    }
    return with ? with : s;
}

/* 1 when the line is nothing but a string that was put into it, one that fills its column ("%-10s" and a name of ten bytes). The pack's name
 * is then set into the same column, with the spaces it needs: the name's row is not one for the whole line. */
static int IsJustThePart(const char *line)
{
    u32 len;
    return sSeen.len && SumOf(line, &len) == sSeen.sum && len == sSeen.len;
}

/* The same, but the argument stays: what the game itself prints. */
static const char *Look(const char *s)
{
    Insert(s);
    return s;
}

/* 1 when the format has words of its own, beside its conversions. */
static int FormatHasWords(const char *fmt)
{
    while (*fmt) {
        const char *lit = fmt;
        while (*fmt && *fmt != '%')
            fmt += PAIR_AT(fmt) ? 2 : 1;
        if (HasWords(lit, fmt))
            return 1;
        if (!*fmt)
            break;
        fmt++;
        if (*fmt == '%')
            return 1;
        while (*fmt && strchr("-+ #0123456789.*hlLq", *fmt))
            fmt++;
        if (*fmt)
            fmt++;
    }
    return 0;
}

/* What a line is that was printed from fmt with the strings of sSeen: the game's own as soon as it has a word of the game's. */
static int KindOfLine(const char *fmt)
{
    if (sSeen.own || !(sSeen.typed || sSeen.other) || FormatHasWords(fmt))
        return TEXT_MADE_OWN;
    return sSeen.other ? TEXT_MADE_NONE : TEXT_MADE_TYPED;
}

/* A finished line used as a format: %% is a percent sign, as it is in one, and a percent sign alone stays. */
static void CopyPlain(char *out, u32 room, const char *s)
{
    u32 n = 0;
    for (; *s && n + 1 < room; s++) {
        out[n++] = *s;
        if (s[0] == '%' && s[1] == '%')
            s++;
    }
    out[n] = 0;
    if (*s)
        CutWhole(out, room - 1);
}

static void Format(char *out, u32 room, const char *fmt, int plain, va_list ap)
{
    if (plain)
        CopyPlain(out, room, fmt);
    else if (crt_format_text(out, room, fmt, ap, Insert) >= (s32)room - 1)
        CutWhole(out, room - 1);
}

/* vsnprintf for the text layer with a pack: the line as the pack has it. fmt has been through PC_TEXT. */
s32 Pal_TextFormat(char *buf, s32 size, const char *fmt, va_list ap)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS;
    const char *own, *row = NULL;
    int plain;
    plain = fmt == sSwap.with && sSwap.plain;
    own = fmt == sSwap.with ? sSwap.own : fmt;
    if (!plain && strchr((char *)own, '%') && strcmp((void *)own, "%s") != 0) {
        /* a row for the whole line, as the game has it, comes first */
        __builtin_memset(&sSeen, 0, sizeof(sSeen));
        crt_format_text(line, sizeof(line), own, ap, Look);
        if (KindOfLine(own) == TEXT_MADE_OWN && !IsJustThePart(line))
            row = Host_TextRow(line);
    }
    if (row) {
        buf[0] = 0;
        Append(buf, size, row, size);
    } else {
        Format(buf, size, fmt, plain, ap);
    }
    sSwap.own = sSwap.with = NULL;
    sDone.at = buf;
    sDone.sum = SumOf(buf, &sDone.len);
    return sDone.len;
}

/* vsprintf for a text run (Font_Printf) with a pack: room is what is left of the runs' buffer. */
s32 Pal_TextFormatRun(char *buf, s32 room, const char *fmt, va_list ap)
{
    if (room < 2) {
        *buf = 0;
        return 0;
    }
    return Pal_TextFormat(buf, room < TEXT_BUF_SIZE ? room : TEXT_BUF_SIZE, fmt, ap);
}


/* ---- the lines the game makes (crt_text.h) ---- */

/* The line that is being made: what it will be, and its text from the pack. */
static struct Making {
    int kind;
    char with[TEXT_BUF_SIZE];
} sMaking KERN_HOSTBSS;

static void Hook_Print(const char *fmt, va_list ap)
{
    int plain;
    const char *with = Whole(fmt, &plain);
    __builtin_memset(&sSeen, 0, sizeof(sSeen));
    Format(sMaking.with, sizeof(sMaking.with), with, plain, ap);
    sMaking.kind = KindOfLine(fmt);
    if (sMaking.kind == TEXT_MADE_OWN && !sSeen.own && !InProgram(fmt))
        sMaking.kind = PartOf(fmt, &with);   /* the format is itself a line in memory: the new one is what that is */
}

/* The game fills a column by itself: it counts the characters of its own line and adds spaces to its end (the results screen). The pack's line
 * gets the spaces that make it as long as the game's will be, and one at least after a text that is longer. */
static void FillColumn(u32 want)
{
    u32 have = strlen(sMaking.with);
    if (have && sMaking.with[have - 1] != ' ' && have >= want)
        want = have + 1;
    for (; have < want && have + 2 < sizeof(sMaking.with); have++)
        sMaking.with[have] = ' ';
    sMaking.with[have] = 0;
}

static int IsSpaces(const char *s, u32 n)
{
    while (n && *s == ' ')
        s++, n--;
    return !n || !*s;
}

static void Hook_Copy(const char *dst, const char *src, u32 n, int add)
{
    const char *with, *first;
    int kind = PartOf(src, &with), before;
    u32 len = strlen(src);
    __builtin_memset(&sSeen, 0, sizeof(sSeen));
    if (len > n)
        with = NULL;   /* a part of it */
    sMaking.with[0] = 0;
    if (add && *dst) {
        before = PartOf(dst, &first);
        Append(sMaking.with, sizeof(sMaking.with), first ? first : dst, TEXT_BUF_SIZE);
        if (before == TEXT_MADE_OWN || !HasWords(src, src + (len < n ? len : n)))
            kind = before;   /* a name with spaces after it is still a name */
    }
    if (add && *dst && len && IsSpaces(src, n))
        FillColumn(strlen(dst) + (len < n ? len : n));
    else
        Append(sMaking.with, sizeof(sMaking.with), with ? with : src, with ? TEXT_BUF_SIZE : n);
    sMaking.kind = kind;
}

/* The line that was made last. A line can be made in pieces, each printed at the end of the one before. */
static struct Last {
    const char *at;
    u32 len;
    int kind;
    char with[TEXT_BUF_SIZE];
} sLast KERN_HOSTBSS;

static void Hook_Made(const char *dst)
{
    const char *row;
    u32 len = strlen(dst);
    int kind = sMaking.kind;
    if (sLast.at && dst == sLast.at + sLast.len && sLast.len && len && strlen(sLast.at) == sLast.len + len) {
        Append(sLast.with, sizeof(sLast.with), sMaking.with, TEXT_BUF_SIZE);
        sLast.len += len;
        if (kind == TEXT_MADE_OWN)
            sLast.kind = kind;
    } else {
        sLast.at = dst;
        sLast.len = len;
        sLast.kind = kind;
        sLast.with[0] = 0;
        Append(sLast.with, sizeof(sLast.with), sMaking.with, TEXT_BUF_SIZE);
    }
    dst = sLast.at;
    kind = sLast.len < TEXT_BUF_SIZE ? sLast.kind : TEXT_MADE_NONE;
    if (kind == TEXT_MADE_NONE && InProgram(dst))
        kind = TEXT_MADE_OTHER;
    row = kind == TEXT_MADE_OWN && !IsJustThePart(dst) ? Host_TextRow(dst) : NULL;
    Host_TextMade(dst, kind, row ? row : kind == TEXT_MADE_OWN ? sLast.with : NULL);
}

/* LINE stands in a column of WIDTH that the game fills with spaces one at a time (PC_TEXT_COLUMN, after its loop). A line that is as long as the
 * column by itself got none, so the hook saw nothing to fill: the pack's shorter one gets its spaces here. */
void Pal_TextColumn(const char *line, u32 width)
{
    const char *with;
    int kind;
    if (!crt_text || strlen(line) < width)
        return;
    kind = PartOf(line, &with);
    if (!with)
        return;
    sMaking.with[0] = 0;
    Append(sMaking.with, sizeof(sMaking.with), with, TEXT_BUF_SIZE);
    FillColumn(strlen(line));
    Host_TextMade(line, kind, sMaking.with);
}

static const CrtText sHooks = {Hook_Print, Hook_Copy, Hook_Made};

/* The kernel's start-up hook, once the pack is open (pc/core/kernel/start.c). */
void Kern_InitText(void)
{
    Pal_TextPack = Host_TextOn();
    crt_text = Pal_TextPack ? &sHooks : NULL;
    if (crt_text)
        Host_TextKeepProgram();
}

/* ---- the macros of pal.h ---- */

const char *Pal_Text(const char *s)
{
    const char *with;
    int plain;
    if (!Host_TextOn())
        return Host_TextLookup(s);
    with = Whole(s, &plain);
    sSwap.own = s;
    sSwap.with = with;
    sSwap.plain = plain;
    return with;
}

const char *Pal_TextOf(const char *s)
{
    int plain;
    const char *with;
    if (!Host_TextOn())
        return NULL;
    with = Whole(s, &plain);
    return with == s ? NULL : with;
}

/* A string that is cut for a buffer of the game's stands in one of four rooms: the caller copies it at once. */
static char *CutRoom(void)
{
    static char room[4][TEXT_BUF_SIZE] KERN_HOSTBSS;
    static u32 at KERN_HOSTBSS;
    at = (at + 1) & 3;
    return room[at];
}

const char *Pal_TextFit(const char *s, u32 room)
{
    const char *with = Pal_TextOf(s);
    char *out;
    if (!with)
        return s;
    if (strlen(with) < room)
        return with;
    out = CutRoom();
    out[0] = 0;
    Append(out, room < TEXT_BUF_SIZE ? room : TEXT_BUF_SIZE, with, TEXT_BUF_SIZE);
    return out;
}

/* The functions that draw a button for a %r look for a percent sign until none is left: %% becomes the full-width one, of two bytes too. */
const char *Pal_TextIcons(const char *s, u32 room)
{
    const char *with = Pal_TextFit(s, room);
    char *out, *p;
    if (with == s || !strstr((const u8 *)with, "%%"))
        return with;
    out = CutRoom();
    strcpy(out, with);
    while ((p = (char *)strstr((const u8 *)out, "%%")) != NULL) {
        p[0] = (char)0x81;
        p[1] = (char)0x93;
    }
    return out;
}

const char *Pal_TextLines(const char *s, u32 room)
{
    const char *with = Pal_TextOf(s), *p;
    char *out;
    u32 line = 0, n = 0, len, i;
    if (!with)
        return s;
    out = CutRoom();
    for (p = with; *p && n + 4 < TEXT_BUF_SIZE; p += len) {
        len = UnitLen(p);
        line = *p == '\n' ? 0 : line + len;
        if (line >= room) {
            line = room;   /* the rest of this line has no room */
            continue;
        }
        for (i = 0; i < len; i++)
            out[n++] = p[i];
    }
    out[n] = 0;
    return out;
}

const char *Pal_TextRun(const char *s)
{
    const char *with;
    char *out;
    u32 n = 0;
    if (!Host_TextOn())
        return s;
    with = Host_TextRow(s);
    if (!with || IsTyped(s))
        with = s;
    if (!strchr((char *)with, '%'))
        return with;
    out = CutRoom();
    for (; *with && n + 2 < TEXT_BUF_SIZE; with++) {
        if (*with == '%') {
            out[n++] = '%';
            if (with[1] == '%')
                with++;
        }
        out[n++] = *with;
    }
    out[n] = 0;
    return out;
}

void Pal_TextSame(const char *out, const char *text)
{
    const char *with;
    int kind;
    if (!Host_TextOn())
        return;
    kind = PartOf(text, &with);
    Host_TextMade(out, with ? TEXT_MADE_OWN : kind, with);
}

void Pal_TextShort(const char *out, u32 n, const char *text)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS;
    const char *with;
    int kind;
    if (!Host_TextOn())
        return;
    kind = PartOf(text, &with);
    if (with) {
        u32 whole = strlen(with) <= n;
        line[0] = 0;
        Append(line, whole ? n + 1 : n - 1, with, TEXT_BUF_SIZE);
        if (!whole)
            Append(line, n + 1, "..", 2);
    }
    Host_TextMade(out, with ? TEXT_MADE_OWN : kind, with ? line : NULL);
}

/* The place of the mark that a function of the game's fills in: the last '$', or the first '%' (with its letter). NULL: none. */
static const char *MarkOf(const char *s, char mark, u32 *len)
{
    const char *at = NULL;
    *len = mark == '%' ? 2 : 1;
    for (; *s; s += PAIR_AT(s) ? 2 : 1)
        if (*s == mark) {
            at = s;
            if (mark == '%')
                break;
        }
    return at;
}

void Pal_TextPut(const char *out, const char *text, char mark, const char *put)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS, in[TEXT_BUF_SIZE] KERN_HOSTBSS;
    const char *with, *putWith = NULL, *at, *to;
    u32 len, toLen, head, tail, have, i;
    if (!Host_TextOn() || PartOf(text, &with) != TEXT_MADE_OWN)
        return;
    if (!with)
        with = text;
    at = MarkOf(text, mark, &len);
    to = MarkOf(with, mark, &toLen);
    if (!at || !to)
        return;
    head = (u32)(at - text);
    tail = strlen(at + len);
    have = strlen(out);
    if (have < head + tail || have >= TEXT_BUF_SIZE)
        return;
    have -= head + tail;
    for (i = 0; i < have; i++)   /* what stands in the mark's place now */
        in[i] = out[head + i];
    in[have] = 0;
    if (put)
        PartOf(put, &putWith);
    line[0] = 0;
    Append(line, sizeof(line), with, (u32)(to - with));
    Append(line, sizeof(line), putWith ? putWith : in, TEXT_BUF_SIZE);
    Append(line, sizeof(line), to + toLen, TEXT_BUF_SIZE);
    with = Host_TextRow(out);
    Host_TextMade(out, TEXT_MADE_OWN, with ? with : line);
}

void Pal_TextPutAll(const char *out, const char *text, const char *mark, const char *fmt, const char *name)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS;
    const char *with, *nameWith, *at, *place = strchr((char *)fmt, '%');
    if (!Host_TextOn() || !place || PartOf(text, &with) != TEXT_MADE_OWN)
        return;
    if (!with)
        with = text;
    PartOf(name, &nameWith);
    line[0] = 0;
    while ((at = (const char *)strstr((const u8 *)with, mark)) != NULL) {
        Append(line, sizeof(line), with, (u32)(at - with));
        Append(line, sizeof(line), fmt, (u32)(place - fmt));
        Append(line, sizeof(line), nameWith ? nameWith : name, TEXT_BUF_SIZE);
        Append(line, sizeof(line), place + 2, TEXT_BUF_SIZE);
        with = at + strlen(mark);
    }
    Append(line, sizeof(line), with, TEXT_BUF_SIZE);
    with = Host_TextRow(out);
    Host_TextMade(out, TEXT_MADE_OWN, with ? with : line);
}

/* A function that fills in codes of its own runs a second time, on the pack's text (PC_TEXT_FORMAT_AGAIN): once, not for what the pack
 * makes of that. */
static int sAgain KERN_HOSTBSS;

const char *Pal_TextAgain(const char *s)
{
    const char *with = sAgain ? NULL : Pal_TextOf(s);
    sAgain = with != NULL;
    return with;
}

void Pal_TextPair(const char *out, const char *with)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS;
    sAgain = 0;
    line[0] = 0;
    Append(line, sizeof(line), with, TEXT_BUF_SIZE);
    Host_TextMade(out, TEXT_MADE_OWN, line);
}

void Pal_TextLine(const char *out, const char *text, s32 n)
{
    static char line[TEXT_BUF_SIZE] KERN_HOSTBSS;
    const char *with = Pal_TextOf(text), *end;
    if (!with)
        return;
    for (; n > 0 && *with; with++)
        n -= *with == '\n';
    end = strchr((char *)with, '\n');
    line[0] = 0;
    Append(line, sizeof(line), with, end ? (u32)(end - with) : TEXT_BUF_SIZE);
    Host_TextMade(out, TEXT_MADE_OWN, line);
}

const char *Pal_TextSaid(const char *row, u32 who)
{
    if (Host_TextOn() && who != SPEAKER_SYSTEM)
        Host_TextMade(row, TEXT_MADE_TYPED, NULL);
    return row;
}

/* A piece of what a player typed is typed too. */
const char *Pal_TextPart(const char *part, const char *text)
{
    const char *with;
    if (Host_TextOn() && PartOf(text, &with) == TEXT_MADE_TYPED)
        Host_TextMade(part, TEXT_MADE_TYPED, NULL);
    return part;
}

/* *shown is how many of the game's characters show by now, and becomes the same share of the pack's. The window breaks a line after
 * width columns, and before 1.2.1 the pack was asked for each line's rest by itself: a pack that has a row for one keeps that way. */
char *Pal_TextNotice(char *text, s32 *shown, s32 width)
{
    int kind;
    const char *with;
    char *at = text, ch[4];
    s32 all = 0, left = width, own = *shown, pack = 0;
    sNotice.at = NULL;
    if (own <= 0 || !text || (with = Pal_TextOf(text)) == NULL)
        return text;
    while ((kind = Text_NextChar(ch, at, &at)) != TEXT_CHAR_END) {
        if (ch[0] != '\n') {
            all++;
            left -= kind == TEXT_CHAR_DOUBLE || kind == TEXT_CHAR_ICON ? 2 : 1;
        }
        if (ch[0] == '\n' || left <= 0) {
            left = width;
            if (Host_TextRow(at))
                return text;
        }
    }
    at = (char *)with;
    while (Text_NextChar(ch, at, &at) != TEXT_CHAR_END)
        pack += ch[0] != '\n';
    *shown = own >= all ? pack : pack * own / all;
    sNotice.at = with;
    sNotice.len = strlen(with);
    return (char *)with;
}
