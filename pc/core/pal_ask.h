#ifndef MH2_CORE_PAL_ASK_H
#define MH2_CORE_PAL_ASK_H
/* Who a hunter is to the file beside his card: a print of his name, sex, face and slot, which play does not change (the hair is the hairdresser's). */
#include "save.h"

static inline u64 Front_Print(const SaveData *s, u32 slot)
{
    u64 h = 14695981039346656037ull;
    u32 i;
    for (i = 0; i < CHARA_NAME_LEN && s->name[i]; i++) {
        h = (h ^ (u8)s->name[i]) * 1099511628211ull;
    }
    h = (h ^ (u32)(s->gender != 0)) * 1099511628211ull;
    h = (h ^ (u32)s->face) * 1099511628211ull;
    return (h ^ slot) * 1099511628211ull;
}

#endif
