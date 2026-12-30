#ifndef CRT_TEXT_H
#define CRT_TEXT_H

#include "common.h"

/*
 * The text pack's hooks in the C library (pc/core/pal_text.c). A pack replaces what is drawn, never what the game holds: sprintf, vsprintf,
 * strcpy, strncpy, strcat and strncat store what they always stored, and tell the pack beside it what the string is made of. crt_text
 * is NULL without a pack: one test of a word in each of them.
 * - print(fmt, ap) before sprintf stores (an argument may be the destination itself);
 * - copy(dst, src, n, add) before a copy of at most n bytes of src to dst, or to its end (add);
 * - made(dst) after either: the string stands at dst.
 */
typedef struct CrtText {
    void (*print)(const char *fmt, __builtin_va_list ap);
    void (*copy)(const char *dst, const char *src, u32 n, int add);
    void (*made)(const char *dst);
} CrtText;
extern const CrtText *crt_text;

/* vsnprintf, with insert asked for each string that a %s puts in. */
s32 crt_format_text(char *buf, u32 size, const char *fmt, __builtin_va_list ap, const char *(*insert)(const char *s));

#endif
