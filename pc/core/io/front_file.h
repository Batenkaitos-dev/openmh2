#ifndef MH2_CORE_FRONT_FILE_H
#define MH2_CORE_FRONT_FILE_H

/*
 * The file beside a memory card that keeps what a hunter owns of Frontier's (slotN.mhfb in the folder beside the card): what its two readers share,
 * the content core's (content/host_content.c), which reads and writes all of it, and every core's (host_front.c), which reads one thing with the content off: whether
 * the hunter wears any of it. A host file's header (the C library).
 *
 * The file: "MHFB", the version (2), the hunter's print (64 bits), a generation, the section count, the CRC-32 of those 24 bytes; then the sections: a tag of 4 bytes, the
 * payload's length (u32), the payload, the CRC-32 of the tag, the length and the payload.
 */
#include <stdio.h>
#include <string.h>

#define FRONT_HEAD 28        /* the head with its check sum */
#define FRONT_SECS 32        /* the most sections a file has */
#define FRONT_MAX (1 << 22)  /* the most bytes */
#define FRONT_SLOTS 3        /* the hunters of a card */

/* "WEAP": a weapon is 12 bytes, its byte 10 the mark that the hunter had it in hand. */
#define FRONT_WEAPON 12
#define FRONT_WEAPON_ON 10
/* "ARMR": the form (u16) and a piece's bytes (u16), the print of the card's copy the file was written with (64 bits), the counts of pieces, marks and weapons' places (u32
 * each), then those lists. A piece: the client's row (u16), the type and the level (a byte each), three decorations (u16), the box slot (u16), worn (a byte), 0, the saved
 * sets that name it (u16, a bit each). A mark: the row (u16), the type, the game's flag bits. A weapon's place, in the order of WEAP: its box slot (u16) and its sets (u16). */
#define FRONT_ARMOUR_FORM 1
#define FRONT_ARMOUR_HEAD 24
#define FRONT_PIECE 16
#define FRONT_PIECE_TYPE 2
#define FRONT_PIECE_ON 12

static inline unsigned Front_Le16(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8;
}

static inline unsigned Front_Le32(const unsigned char *p)
{
    return Front_Le16(p) | Front_Le16(p + 2) << 16;
}

static inline unsigned Front_Crc(const unsigned char *p, unsigned n)
{
    unsigned c = 0xFFFFFFFFu, i, k;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

/* DIR gets CARD.frontier (CARD without its last extension). 0 when it fits. */
static inline int Front_Dir(const char *card, char *dir, unsigned cap)
{
    size_t n = strlen(card), k = n;
    while (k > 0 && card[k - 1] != '/' && card[k - 1] != '\\' && card[k - 1] != '.') {
        k--;
    }
    if (k > 1 && card[k - 1] == '.' && card[k - 2] != '/' && card[k - 2] != '\\') {
        n = k - 1;
    }
    return snprintf(dir, cap, "%.*s.frontier", (int)n, card) >= (int)cap ? -1 : 0;
}

/* What the file of SIZE bytes at P is to the hunter PRINT. */
enum { FRONT_NONE, FRONT_OURS, FRONT_OTHERS, FRONT_BROKEN };
static inline int Front_Whose(const unsigned char *p, long size, unsigned long long print)
{
    unsigned i, count;
    long at = FRONT_HEAD;
    unsigned long long whose;
    if (size < FRONT_HEAD || memcmp(p, "MHFB", 4) != 0) {
        return FRONT_BROKEN;
    }
    whose = (unsigned long long)Front_Le32(p + 8) | (unsigned long long)Front_Le32(p + 12) << 32;
    count = Front_Le32(p + 20);
    if (Front_Le32(p + 4) == 1) {   /* the first form: the items alone */
        if (count > FRONT_MAX / 8 || 24 + 8 * (long)count + 4 != size || Front_Crc(p, (unsigned)size - 4) != Front_Le32(p + size - 4)) {
            return FRONT_BROKEN;
        }
        return whose == print ? FRONT_OURS : FRONT_OTHERS;
    }
    if (Front_Le32(p + 4) != 2 || count > FRONT_SECS || Front_Crc(p, FRONT_HEAD - 4) != Front_Le32(p + FRONT_HEAD - 4)) {
        return FRONT_BROKEN;
    }
    for (i = 0; i < count; i++) {
        if (at + 12 > size || Front_Le32(p + at + 4) > (unsigned long)(size - at - 12)) {
            return FRONT_BROKEN;
        }
        at += 12 + (long)Front_Le32(p + at + 4);
    }
    return whose == print ? FRONT_OURS : FRONT_OTHERS;
}

/* The next sound section TAG of a whole version 2 file after the place *AT (0 at first), or 0. */
static inline const unsigned char *Front_Section(const unsigned char *p, long size, const char *tag, long *at)
{
    long k = *at ? *at : FRONT_HEAD;
    if (Front_Le32(p + 4) != 2) {
        return 0;
    }
    while (k + 12 <= size) {
        const unsigned char *s = p + k;
        unsigned len = Front_Le32(s + 4);
        if (len > (unsigned long)(size - k - 12)) {
            break;
        }
        k += 12 + (long)len;
        if (memcmp(s, tag, 4) == 0 && Front_Crc(s, 8 + len) == Front_Le32(s + 8 + len)) {
            *at = k;
            return s;
        }
    }
    *at = size;
    return 0;
}

/* 1 when the section S (Front_Section's) is an ARMR of the form known here, its lists as long as its counts say. */
static inline int Front_ArmourOk(const unsigned char *s)
{
    unsigned len = Front_Le32(s + 4), n, m, w;
    if (len < FRONT_ARMOUR_HEAD || Front_Le16(s + 8) != FRONT_ARMOUR_FORM || Front_Le16(s + 10) != FRONT_PIECE) {
        return 0;
    }
    n = Front_Le32(s + 20), m = Front_Le32(s + 24), w = Front_Le32(s + 28);
    return n < FRONT_MAX / FRONT_PIECE && m < FRONT_MAX / 4 && w < FRONT_MAX / 4 && len == FRONT_ARMOUR_HEAD + FRONT_PIECE * n + 4 * m + 4 * w;
}

#endif
