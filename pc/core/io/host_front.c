/* The file beside a card (front_file.h) with the content off, for pal_ask.c: what the hunter wears of Frontier's, for the one question before he is loaded, which takes no more from the file than those
 * marks; and the one time a file is moved, when a new hunter of the same name, sex and face stands in the slot. Nothing is ever written. */
#ifndef PAL_ASKS
#define PAL_ASKS 0
#endif
#define FRONT_READ PAL_ASKS   /* 1 where the question is (pal_ask.c) */




#if FRONT_READ
#include <stdlib.h>

#include "front_file.h"
#include "host_file.h"
#include "io_host.h"

static unsigned char *Slurp(const char *path, long *size)
{
    FILE *f = HostFile_Open(path, "rb");
    unsigned char *b = 0;
    if (!f) {
        return 0;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (*size = ftell(f)) > 0 && *size <= FRONT_MAX && fseek(f, 0, SEEK_SET) == 0 && (b = (unsigned char *)malloc((size_t)*size)) != 0 &&
        fread(b, 1, (size_t)*size, f) != (size_t)*size) {
        free(b);
        b = 0;
    }
    fclose(f);
    return b;
}

HOST int HostFront_Worn(const char *card, unsigned slot, unsigned long long print, unsigned char worn[6])
{
    char dir[1100], path[1300];
    int k, n = 0;
    memset(worn, 0, 6);
    if (Front_Dir(card, dir, sizeof(dir)) != 0) {
        return 0;
    }
    for (k = 0; k < 3; k++) {   /* his file; the one of the save before when that is gone or damaged; the one put aside while another hunter had the slot */
        unsigned char *b;
        const unsigned char *s;
        long size = 0, at = 0;
        unsigned i;
        if (k < 2) {
            snprintf(path, sizeof(path), "%s/slot%u.mhfb%s", dir, slot, k ? ".prev" : "");
        } else {
            snprintf(path, sizeof(path), "%s/slot%u.%08x%08x.mhfb", dir, slot, (unsigned)(print >> 32), (unsigned)print);
        }
        b = Slurp(path, &size);
        if (!b) {
            continue;
        }
        if (Front_Whose(b, size, print) != FRONT_OURS) {
            free(b);
            continue;
        }
        while ((s = Front_Section(b, size, "WEAP", &at)) != 0) {
            for (i = 0; i + FRONT_WEAPON <= Front_Le32(s + 4); i += FRONT_WEAPON) {
                worn[0] |= s[8 + i + FRONT_WEAPON_ON] != 0;
            }
        }
        at = 0;
        while ((s = Front_Section(b, size, "ARMR", &at)) != 0) {
            for (i = 0; Front_ArmourOk(s) && i < Front_Le32(s + 20); i++) {
                const unsigned char *p = s + 8 + FRONT_ARMOUR_HEAD + FRONT_PIECE * i;
                unsigned type = p[FRONT_PIECE_TYPE];   /* the legs are type 0 and stand first after the weapon; the others in their own order */
                if (p[FRONT_PIECE_ON] && type != 1 && type <= 5) {
                    worn[type == 0 ? 1 : type] = 1;
                }
            }
        }
        free(b);
        break;
    }
    for (k = 0; k < 6; k++) {
        n += worn[k];
    }
    return n;
}
/* 1 when the file PATH is of the hunter PRINT: the box's file, or (CLEARED) the cleared marks' ("MHFS", the version, the print). */
static int Belongs(const char *path, unsigned long long print, int cleared)
{
    long size = 0;
    unsigned char *b = Slurp(path, &size);
    int r = 0;
    if (b) {
        r = !cleared ? Front_Whose(b, size, print) == FRONT_OURS
                     : size >= 16 && memcmp(b, "MHFS", 4) == 0 && ((unsigned long long)Front_Le32(b + 8) | (unsigned long long)Front_Le32(b + 12) << 32) == print;
        free(b);
    }
    return r;
}

HOST int HostFront_Retire(const char *card, unsigned slot, unsigned long long print)
{
    static const char *const kFile[4] = {"mhfb", "mhfb.prev", "mhfs", "mhfs.prev"};
    char dir[1100], path[1300], to[1330];
    int k, n, done = 0;
    if (Front_Dir(card, dir, sizeof(dir)) != 0) {
        return 0;
    }
    for (k = 0; k < 5; k++) {
        if (k < 4) {
            snprintf(path, sizeof(path), "%s/slot%u.%s", dir, slot, kFile[k]);
        } else {   /* the one put aside while another hunter had the slot */
            snprintf(path, sizeof(path), "%s/slot%u.%08x%08x.mhfb", dir, slot, (unsigned)(print >> 32), (unsigned)print);
        }
        if (!Belongs(path, print, k == 2 || k == 3)) {
            continue;
        }
        for (n = 1; n <= 9; n++) {   /* the first free name of nine, else the last */
            FILE *f;
            snprintf(to, sizeof(to), n == 1 ? "%s.old" : "%s.old%d", path, n);
            f = HostFile_Open(to, "rb");
            if (!f) {
                break;
            }
            fclose(f);
        }
        if (HostFile_Replace(path, to) == 0) {
            char msg[2700];
            snprintf(msg, sizeof(msg), "the file %s is kept as %s: a new hunter has the slot", path, to);
            Host_Log(msg);
            done++;
        }
    }
    return done;
}
#else
typedef int host_front_is_not_in_this_build;
#endif
