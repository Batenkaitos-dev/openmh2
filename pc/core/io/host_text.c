/*
 * The text pack's text table (platform layer, host part): replacement strings for the text the program draws, keyed by the
 * original string. Host_TextLookup is what the text layer's entry points ask (PC_TEXT, include/pal.h): the replacement for a
 * string, or the string itself.
 *
 * The pack's text.tsv (UTF-8, one entry a line): KEY, a tab, SIG, a tab, TEXT. A line that starts with '#', and a blank line, is
 * a comment. KEY is 16 lower-case hex digits: the first 8 bytes of the SHA-256 of the original string's bytes (without the NUL)
 * as the text layer is given it, a printf format string before its arguments are inserted. SIG is the original's % codes
 * written one after the other (%d%-8s), or - for none; the replacement must have exactly those, in that order (the game passes
 * the arguments of the original, and some of its functions look for codes of their own: %r, %t, %1). TEXT is the replacement:
 * ASCII, the characters of the pack's character map (charmap.txt: one for
 * each of the bytes 0xA1 to 0xDF, the first line is 0xA1), and \xNN for any byte as it is; \\ is a backslash, \n a line feed, \t, \r.
 * A pack that keeps Japanese characters writes their Shift-JIS bytes as \xNN. Each entry is checked at load: the codes
 * against SIG, the ~ codes well-formed (~~, ~%, ~Cnn, ~Ann, ~Bnn; nn two digits, or a conversion that prints them, ~C%02d), no
 * NUL, and a length that fits the text buffer (TEXT_BUF_SIZE, 1,024 bytes with the NUL). A table that fails a check is refused as
 * a whole, with its line.
 *
 * The strings the game makes. A line that the game puts together itself (sprintf, strcat) stays as the game made it: its memory
 * is the same with a pack and without one. What the pack makes of it is kept beside it here, by the line's address and its bytes
 * (Host_TextMade), and the text layer draws that. pc/core/pal_text.c says which strings are looked up.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "host.h"
#include "host_file.h"
#include "io/host_sha256.h"
#include "io/io_host.h"

#define TEXT_LIMIT 1024   /* TEXT_BUF_SIZE (include/text.h) */

typedef struct Entry {
    uint64_t key;     /* the first 8 bytes of the SHA-256, big-endian */
    char *text;       /* NULL: free */
} Entry;

/* A string's answer, kept by a quick hash, so that a line drawn in every frame costs its SHA-256 once. */
#define MEMO_SIZE 8192    /* a power of two */
typedef struct Memo {
    uint64_t hash;    /* 0: free */
    unsigned int len;
    const char *text; /* the replacement; NULL: the table has none */
} Memo;

/* A string the game made: what it is (TEXT_MADE_*, io_host.h) and what the pack makes of it. */
#define MADE_SETS 2048    /* a power of two */
#define MADE_WAYS 4
#define GONE_SIZE 256     /* replacements given up last: their readers may still hold them */
typedef struct Made {
    unsigned int addr;    /* where the string stands; 0: free */
    unsigned int len;
    uint64_t hash;
    unsigned int used;    /* when it was last set or asked for (g_clock) */
    int kind;
    char *with;           /* NULL: as the game made it */
} Made;

static Entry *g_tab;
static unsigned int g_cap, g_count;
static Memo *g_memo;
static Made *g_made;
static char *g_gone[GONE_SIZE];
static unsigned int g_goneAt, g_clock;
static char g_why[600];

static uint64_t KeyOf(const char *s)
{
    HostSha256 h;
    char hex[65];
    uint64_t k = 0;
    HostSha256_Init(&h);
    HostSha256_Update(&h, s, strlen(s));
    HostSha256_Final(&h, hex);
    for (int i = 0; i < 16; i++)
        k = k << 4 | (uint64_t)(hex[i] <= '9' ? hex[i] - '0' : hex[i] - 'a' + 10);
    return k;
}

static Entry *Find(uint64_t key)
{
    if (!g_cap)
        return NULL;
    unsigned int i = (unsigned int)(key ^ key >> 29) & (g_cap - 1);
    while (g_tab[i].text) {
        if (g_tab[i].key == key)
            return &g_tab[i];
        i = (i + 1) & (g_cap - 1);
    }
    return NULL;
}

static int Insert(uint64_t key, char *text)
{
    if ((g_count + 1) * 2 > g_cap) {
        unsigned int ncap = g_cap ? g_cap * 2 : 1024;
        Entry *nt = calloc(ncap, sizeof(Entry));
        if (!nt)
            return -1;
        for (unsigned int i = 0; i < g_cap; i++)
            if (g_tab[i].text) {
                unsigned int j = (unsigned int)(g_tab[i].key ^ g_tab[i].key >> 29) & (ncap - 1);
                while (nt[j].text)
                    j = (j + 1) & (ncap - 1);
                nt[j] = g_tab[i];
            }
        free(g_tab);
        g_tab = nt;
        g_cap = ncap;
    }
    unsigned int i = (unsigned int)(key ^ key >> 29) & (g_cap - 1);
    while (g_tab[i].text)
        i = (i + 1) & (g_cap - 1);
    g_tab[i].key = key;
    g_tab[i].text = text;
    g_count++;
    return 0;
}

HOST void Host_TextClose(void)
{
    for (unsigned int i = 0; i < g_cap; i++)
        free(g_tab[i].text);
    free(g_tab);
    g_tab = NULL;
    g_cap = g_count = 0;
    free(g_memo);
    g_memo = NULL;
    for (unsigned int i = 0; g_made && i < MADE_SETS * MADE_WAYS; i++)
        free(g_made[i].with);
    free(g_made);
    g_made = NULL;
    for (unsigned int i = 0; i < GONE_SIZE; i++) {
        free(g_gone[i]);
        g_gone[i] = NULL;
    }
}

HOST const char *Host_TextWhy(void)
{
    return g_why;
}

HOST unsigned int Host_TextCount(void)
{
    return g_count;
}

/* ---- the character map ---- */

static int g_map[256];   /* code point for a byte 0xA1 to 0xDF, 0: none */

static int Utf8One(const unsigned char *s, int n, int *cp)
{
    if (n >= 1 && s[0] < 0x80) { *cp = s[0]; return 1; }
    if (n >= 2 && s[0] >= 0xC2 && s[0] <= 0xDF && (s[1] & 0xC0) == 0x80) { *cp = (s[0] & 0x1F) << 6 | (s[1] & 0x3F); return 2; }
    if (n >= 3 && s[0] >= 0xE0 && s[0] <= 0xEF && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *cp = (s[0] & 0x0F) << 12 | (s[1] & 0x3F) << 6 | (s[2] & 0x3F);
        if (*cp < 0x800 || (*cp >= 0xD800 && *cp <= 0xDFFF))
            return 0;
        return 3;
    }
    if (n >= 4 && s[0] >= 0xF0 && s[0] <= 0xF4 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        *cp = (s[0] & 0x07) << 18 | (s[1] & 0x3F) << 12 | (s[2] & 0x3F) << 6 | (s[3] & 0x3F);
        return *cp >= 0x10000 && *cp <= 0x10FFFF ? 4 : 0;
    }
    return 0;
}

static int LoadMap(const char *path)
{
    memset(g_map, 0, sizeof(g_map));
    if (!path)
        return 0;
    FILE *f = HostFile_Open(path, "rb");
    if (!f) {
        snprintf(g_why, sizeof(g_why), "the character map %s can't be read", path);
        return -1;
    }
    static unsigned char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (n == sizeof(buf)) {
        snprintf(g_why, sizeof(g_why), "the character map %s is over 8 KB", path);
        return -1;
    }
    size_t p = 0;
    if (n >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF)
        p = 3;
    int line = 0;
    while (p < n) {
        size_t e = p;
        while (e < n && buf[e] != '\n')
            e++;
        size_t t = e;
        if (t > p && buf[t - 1] == '\r')
            t--;
        line++;
        if (line > 63) {
            snprintf(g_why, sizeof(g_why), "the character map %s has more than 63 lines (the bytes 0xA1 to 0xDF)", path);
            return -1;
        }
        if (t > p) {
            int cp = 0, len = Utf8One(buf + p, (int)(t - p), &cp);
            if (!len || (size_t)len != t - p) {
                snprintf(g_why, sizeof(g_why), "the character map %s, line %d: one UTF-8 character a line", path, line);
                return -1;
            }
            for (int b = 0xA1; b < 0xA1 + line - 1; b++)
                if (g_map[b] == cp) {
                    snprintf(g_why, sizeof(g_why), "the character map %s, line %d: the character is already on line %d", path, line, b - 0xA0);
                    return -1;
                }
            g_map[0xA1 + line - 1] = cp;
        }
        p = e + 1;
    }
    return 0;
}

/* ---- one entry ---- */

static int HexVal(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/* The replacement's text (UTF-8 with escapes) as the game's bytes; NULL with the reason in why. */
static char *Convert(const char *t, size_t n, char *why, size_t whyCap)
{
    char *out = malloc(n + 1);
    size_t o = 0;
    if (!out)
        return NULL;
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)t[i];
        if (c == '\\') {
            if (i + 1 >= n) { snprintf(why, whyCap, "a backslash ends the text"); goto bad; }
            char e = t[i + 1];
            if (e == '\\') { out[o++] = '\\'; i += 2; }
            else if (e == 'n') { out[o++] = '\n'; i += 2; }
            else if (e == 't') { out[o++] = '\t'; i += 2; }
            else if (e == 'r') { out[o++] = '\r'; i += 2; }
            else if (e == 'x' && i + 3 < n && HexVal(t[i + 2]) >= 0 && HexVal(t[i + 3]) >= 0) {
                int v = HexVal(t[i + 2]) << 4 | HexVal(t[i + 3]);
                if (v == 0) { snprintf(why, whyCap, "\\x00 would end the string"); goto bad; }
                out[o++] = (char)v;
                i += 4;
            } else { snprintf(why, whyCap, "an escape that is not \\\\, \\n, \\t, \\r or \\xNN (two lower-case hex digits)"); goto bad; }
            continue;
        }
        if (c < 0x80) {
            if (c < 0x20 && c != '\t') { snprintf(why, whyCap, "a control character (write \\n or \\xNN)"); goto bad; }
            out[o++] = (char)c;
            i++;
            continue;
        }
        int cp = 0, len = Utf8One((const unsigned char *)t + i, (int)(n - i), &cp);
        if (!len) { snprintf(why, whyCap, "bytes that are not UTF-8"); goto bad; }
        int b;
        for (b = 0xA1; b <= 0xDF; b++)
            if (g_map[b] == cp)
                break;
        if (b > 0xDF) {
            snprintf(why, whyCap, "the character U+%04X is not in the character map (a Japanese character is written as its Shift-JIS bytes, \\xNN)", cp);
            goto bad;
        }
        out[o++] = (char)b;
        i += (size_t)len;
    }
    out[o] = 0;
    return out;
bad:
    free(out);
    return NULL;
}

/* The end of the % code at p (the '%'). A conversion is % flags width .precision length letter, the flags and digits in any order
 * (the C library reads them so). Another letter right after the percent sign is a code of the game's own (%r, %t, %q); anything else is
 * the percent sign with its digits (%1). *conv is 1 for a conversion, and 2 for %n, which would write to memory. */
static const unsigned char *CodeEnd(const unsigned char *p, int *conv)
{
    const unsigned char *q = p + 1, *m;
    *conv = 0;
    while (*q && strchr("-+ #0123456789.*", *q))
        q++;
    m = q;
    while (*m && strchr("hlLqjzt", *m))
        m++;
    if (*m && strchr("diouxXcspfeEgGn", *m)) {
        *conv = *m == 'n' ? 2 : 1;
        return m + 1;
    }
    if (q == p + 1 && ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')))
        return q + 1;
    for (q = p + 1; *q >= '0' && *q <= '9'; q++)
        ;
    return q;
}

/* The ~ codes and % codes of a converted string: conv is the % codes one after the other. ~~ ~% ~Cnn ~Ann ~Bnn; %% is no code.
 * With onlyArgs, conv is the conversions alone (the codes that take an argument) and the ~ codes are not checked. Returns NULL when
 * well-formed, or a reason. */
static const char *CheckCodes(const char *s, char *conv, size_t convCap, int onlyArgs)
{
    size_t cl = 0;
    conv[0] = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 0x81 && *p <= 0x9F && p[1]) {   /* the first byte of a two-byte character: skip its second */
            p++;
            continue;
        }
        if (*p >= 0xE0 && p[1]) {
            p++;
            continue;
        }
        if (*p == '~') {
            if (p[1] == '~' || p[1] == '%') {
                p++;
            } else if ((p[1] == 'A' || p[1] == 'B' || p[1] == 'C') && p[2] >= '0' && p[2] <= '9' && p[3] >= '0' && p[3] <= '9') {
                p += 3;
            } else if ((p[1] == 'A' || p[1] == 'B' || p[1] == 'C') && p[2] == '%') {
                p++;   /* the digits are printed: the conversion is read next */
            } else if (!onlyArgs) {
                return "a ~ that is not ~~, ~%, ~Cnn, ~Ann or ~Bnn (nn two digits)";
            }
        } else if (*p == '%') {
            const unsigned char *spec = p, *end;
            int isConv;
            if (p[1] == '%') {
                p++;
                continue;
            }
            end = CodeEnd(p, &isConv);
            if (isConv == 2)
                return "a %n, which is no code of the game's (write %% for a percent sign)";
            p = end - 1;
            if (onlyArgs && !isConv)
                continue;
            if (cl + (size_t)(end - spec) + 1 >= convCap)
                return "too many conversions";
            memcpy(conv + cl, spec, (size_t)(end - spec));
            cl += (size_t)(end - spec);
            conv[cl] = 0;
        }
    }
    return NULL;
}

HOST int Host_TextLoad(const char *dir, const char *charmap)
{
    char path[4096 + 100];
    g_why[0] = 0;
    Host_TextClose();
    snprintf(path, sizeof(path), "%s/text.tsv", dir);
    FILE *f = HostFile_Open(path, "rb");
    if (!f)
        return 0;   /* a pack with no text table: its files only */
    char cm[4096 + 100];
    if (charmap) {
        snprintf(cm, sizeof(cm), "%s/%s", dir, charmap);
        if (LoadMap(cm) != 0) {
            fclose(f);
            return -1;
        }
    } else {
        memset(g_map, 0, sizeof(g_map));
    }
    char *data = NULL;
    size_t n = 0, cap = 0;
    for (;;) {
        if (n + 65536 > cap) {
            cap = cap ? cap * 2 : 1 << 20;
            char *nd = realloc(data, cap);
            if (!nd) { free(data); fclose(f); snprintf(g_why, sizeof(g_why), "out of memory"); return -1; }
            data = nd;
        }
        size_t got = fread(data + n, 1, cap - n, f);
        if (!got)
            break;
        n += got;
    }
    fclose(f);
    size_t p = 0;
    if (n >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
        p = 3;
    unsigned int line = 0;
    int rc = 0;
    while (p < n && rc == 0) {
        size_t e = p;
        while (e < n && data[e] != '\n')
            e++;
        size_t t = e;
        if (t > p && data[t - 1] == '\r')
            t--;
        line++;
        const char *l = data + p;
        size_t len = t - p;
        p = e + 1;
        if (len == 0 || l[0] == '#')
            continue;
        char why[400];
        why[0] = 0;
        const char *tab2 = len > 17 && l[16] == '\t' ? memchr(l + 17, '\t', len - 17) : NULL;
        if (!tab2) {
            snprintf(why, sizeof(why), "the line is not KEY (16 hex digits), a tab, SIG, a tab, and the text");
        } else {
            uint64_t key = 0;
            int ok = 1;
            for (int i = 0; i < 16; i++) {
                int v = HexVal(l[i]);
                if (v < 0) { ok = 0; break; }
                key = key << 4 | (uint64_t)v;
            }
            if (!ok) {
                snprintf(why, sizeof(why), "the key is not 16 lower-case hex digits");
            } else if (Find(key)) {
                snprintf(why, sizeof(why), "the key is given twice");
            } else {
                char *txt = Convert(tab2 + 1, len - (size_t)(tab2 + 1 - l), why, sizeof(why));
                if (txt) {
                    char conv[200];
                    const char *bad = CheckCodes(txt, conv, sizeof(conv), 0);
                    size_t sl = (size_t)(tab2 - (l + 17));
                    int sigOk = sl == 1 && l[17] == '-' ? conv[0] == 0 : (strlen(conv) == sl && memcmp(conv, l + 17, sl) == 0);
                    if (bad)
                        snprintf(why, sizeof(why), "%s", bad);
                    else if (!sigOk)
                        snprintf(why, sizeof(why), "the replacement's %% codes are \"%s\", and the original's (SIG) are not the same", conv);
                    else if (strlen(txt) >= TEXT_LIMIT)
                        snprintf(why, sizeof(why), "the text is %u bytes; the game's text buffer holds %d", (unsigned)strlen(txt), TEXT_LIMIT - 1);
                    else if (Insert(key, txt) != 0)
                        snprintf(why, sizeof(why), "out of memory");
                    else
                        why[0] = 0;
                    if (why[0])
                        free(txt);
                }
            }
        }
        if (why[0]) {
            snprintf(g_why, sizeof(g_why), "text.tsv, line %u: %s", line, why);
            rc = -1;
        }
    }
    free(data);
    if (rc == 0 && g_count) {
        g_memo = calloc(MEMO_SIZE, sizeof(Memo));
        g_made = calloc(MADE_SETS * MADE_WAYS, sizeof(Made));
        if (!g_memo || !g_made) {
            snprintf(g_why, sizeof(g_why), "out of memory");
            rc = -1;
        }
    }
    if (rc != 0)
        Host_TextClose();
    return rc;
}

/* ---- the lookup ---- */


/* A quick hash of a string and its length (FNV-1a); never 0. */
static uint64_t QuickHash(const char *s, unsigned int *len)
{
    uint64_t h = 0xCBF29CE484222325ull;
    const char *p = s;
    for (; *p; p++)
        h = (h ^ (unsigned char)*p) * 0x100000001B3ull;
    *len = (unsigned int)(p - s);
    return h ? h : 1;
}

/* The table's row for s, or NULL. A replacement whose conversions are not those of s is not used (its SIG was not the
 * original's): the game's arguments would be read wrongly. */
static const char *RowOf(const char *s)
{
    char own[200], with[200];
    Entry *e = Find(KeyOf(s));
    if (!e)
        return NULL;
    if (CheckCodes(e->text, with, sizeof(with), 1) || CheckCodes(s, own, sizeof(own), 1) || strcmp(own, with) != 0)
        return NULL;
    return e->text;
}

HOST int Host_TextOn(void)
{
    return g_count != 0;
}

HOST const char *Host_TextRow(const char *s)
{
    if (!g_count || !s || !*s)
        return NULL;
    unsigned int len;
    uint64_t h = QuickHash(s, &len);
    Memo *m = &g_memo[(unsigned int)(h ^ h >> 29) & (MEMO_SIZE - 1)];
    if (m->hash != h || m->len != len) {
        m->hash = h;
        m->len = len;
        m->text = RowOf(s);
    }
    return m->text;
}

HOST const char *Host_TextLookup(const char *s)
{
    const char *r = Host_TextRow(s);
    return r ? r : s;
}

/* ---- the strings the game makes ---- */

static Made *MadeSet(const char *s, uint64_t h)
{
    uint64_t k = h ^ (uint64_t)(uintptr_t)s * 0x9E3779B97F4A7C15ull;
    return &g_made[((unsigned int)(k ^ k >> 31) & (MADE_SETS - 1)) * MADE_WAYS];
}

static void GiveUp(char *with)
{
    free(g_gone[g_goneAt]);
    g_gone[g_goneAt] = with;
    g_goneAt = (g_goneAt + 1) % GONE_SIZE;
}

HOST void Host_TextMade(const char *s, int kind, const char *with)
{
    unsigned int len;
    uint64_t h;
    Made *m, *at = NULL;
    if (!g_made || !s || !*s)
        return;
    h = QuickHash(s, &len);
    m = MadeSet(s, h);
    for (int i = 0; i < MADE_WAYS; i++)
        if (m[i].addr == (unsigned int)(uintptr_t)s && m[i].hash == h && m[i].len == len)
            at = &m[i];
    if (kind == TEXT_MADE_NONE) {
        if (at) {
            at->addr = 0;
            if (at->with)
                GiveUp(at->with);
            at->with = NULL;
        }
        return;
    }
    if (with && !strcmp(with, s))
        with = NULL;
    if (!at) {
        at = m;
        for (int i = 0; i < MADE_WAYS; i++) {
            if (!m[i].addr) {
                at = &m[i];
                break;
            }
            if (g_clock - m[i].used > g_clock - at->used)
                at = &m[i];
        }
    }
    if (!(at->addr && at->with && with && !strcmp(at->with, with))) {
        if (at->with)
            GiveUp(at->with);
        at->with = with ? malloc(strlen(with) + 1) : NULL;
        if (at->with)
            strcpy(at->with, with);
    }
    at->addr = (unsigned int)(uintptr_t)s;
    at->len = len;
    at->hash = h;
    at->used = ++g_clock;
    at->kind = kind;
}

HOST int Host_TextMadeOf(const char *s, const char **with)
{
    unsigned int len;
    uint64_t h;
    Made *m;
    *with = NULL;
    if (!g_made || !s || !*s)
        return TEXT_MADE_NONE;
    h = QuickHash(s, &len);
    m = MadeSet(s, h);
    for (int i = 0; i < MADE_WAYS; i++)
        if (m[i].addr == (unsigned int)(uintptr_t)s && m[i].hash == h && m[i].len == len) {
            m[i].used = ++g_clock;
            *with = m[i].with;
            return m[i].kind;
        }
    return TEXT_MADE_NONE;
}

/* ---- the program's own strings ---- */

/* The executable's data: the read-only part as it is, and the part that can be written with a copy of what it held before the game ran. A
 * place there can hold something else later, and is the program's only while it holds what the program put there. */
typedef struct Part {
    const char *at;
    size_t size;
    char *copy;    /* NULL: read-only */
} Part;
static Part g_part[16];
static int g_parts;

static void KeepPart(const char *lo, const char *hi, int written)
{
    Part *p = &g_part[g_parts];
    if (hi <= lo || g_parts == 16)
        return;
    p->at = lo;
    p->size = (size_t)(hi - lo);
    p->copy = written ? malloc(p->size) : NULL;
    if (written && !p->copy)
        return;
    if (written)
        memcpy(p->copy, lo, p->size);
    g_parts++;
}

#ifdef _WIN32
extern IMAGE_DOS_HEADER __ImageBase;

HOST void Host_TextKeepProgram(void)
{
    const unsigned char *base = (const unsigned char *)&__ImageBase;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + __ImageBase.e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    if (g_parts)
        return;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        size_t size = s->Misc.VirtualSize < s->SizeOfRawData ? s->Misc.VirtualSize : s->SizeOfRawData;   /* .bss has none in the file */
        const char *lo = (const char *)base + s->VirtualAddress;
        if (!(s->Characteristics & IMAGE_SCN_MEM_EXECUTE) && strncmp((const char *)s->Name, "host", 4) != 0)
            KeepPart(lo, lo + size, (s->Characteristics & IMAGE_SCN_MEM_WRITE) != 0);
    }
}
#else
extern char __data_start[], etext[], edata[];
extern char __start_hostbss[] __attribute__((weak));

HOST void Host_TextKeepProgram(void)
{
    /* .data ends where the platform layer's own data begins, or .bss */
    const char *end = __start_hostbss && __start_hostbss > __data_start && __start_hostbss < edata ? __start_hostbss : edata;
    if (g_parts)
        return;
    KeepPart(etext, __data_start, 0);
    KeepPart(__data_start, end, 1);
}
#endif

/* 1 when the string at s is the one at the same place of a copy, to its NUL. */
HOST int Host_TextStands(const char *s, const char *at, const char *copy, unsigned int size)
{
    size_t i = (size_t)(s - at), n = 0;
    while (i + n < size && s[n] == copy[i + n]) {
        if (!s[n])
            return 1;
        n++;
    }
    return 0;
}

HOST int Host_TextInProgram(const char *s)
{
    for (int i = 0; i < g_parts; i++) {
        const Part *p = &g_part[i];
        if (s >= p->at && s < p->at + p->size)
            return !p->copy || Host_TextStands(s, p->at, p->copy, (unsigned int)p->size);
    }
    return 0;
}

