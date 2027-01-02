/* The content core's shots beside the game's: EmRangedAttack's EMRANGED_FIREBALL with this variant is one of those the Silver Rathalos's great ball throws, and has its speed, its row and its burst from
 * the content core. The game's own creators give variants from 0 to 2. */
#ifndef CONTENT_RANGED_H
#define CONTENT_RANGED_H

#include "common.h"
#include "capsule.h"
#include "objattach.h"
#include "model.h"
#include "stageobj.h"

#define EMRANGED_CONTENT_SCATTER 59   /* the client's number of the type */
#define EMRANGED_IS_SCATTER(atk) ((atk)->type == EMRANGED_FIREBALL && (atk)->stateVar1 == EMRANGED_CONTENT_SCATTER)

f32 ContentRath_ScatterSpeed(void);
void ContentRath_ScatterRow(ObjAttach *atk, s32 owner);
void ContentRath_ScatterImpact(ObjAttach *atk, f32 *pos);

/* The fire of Frontier's kind 80: a fireball with this variant has the row of the client's type and its burst. */
#define EMRANGED_CONTENT_BREATH 31   /* the client's number of the type */
#define EMRANGED_BREATH_SIZE 64      /* and as many more for each of its sizes */
#define EMRANGED_IS_BREATH(atk) ((atk)->type == EMRANGED_FIREBALL && (atk)->stateVar1 % EMRANGED_BREATH_SIZE == EMRANGED_CONTENT_BREATH)
/* And that of its kin 81, the client's type 32: the same with rows, sizes and pictures of its own. */
#define EMRANGED_CONTENT_BLAST 32
#define EMRANGED_IS_BLAST(atk) ((atk)->type == EMRANGED_FIREBALL && (atk)->stateVar1 % EMRANGED_BREATH_SIZE == EMRANGED_CONTENT_BLAST)
#define EMRANGED_IS_FAMILY_FIRE(atk) (EMRANGED_IS_BREATH(atk) || EMRANGED_IS_BLAST(atk))
void ContentK80_BreathRow(ObjAttach *atk, s32 owner);
void ContentK80_BreathFlies(ObjAttach *atk);                       /* a frame of its way, seen */
f32 ContentK80_BreathFloor(const ObjAttach *atk, f32 floor);      /* the height it bursts at */
f32 ContentK80_BreathPart(const ObjAttach *atk);                   /* how large its parts are drawn */
ColorKey **ContentK80_BreathColours(u8 *red, u8 *green, u8 *blue); /* the lists of its three parts and its glow's colour; NULL: the game's */
void ContentK80_BreathMore(const ObjAttach *atk, Model *set);      /* what is drawn round it */
s32 Pal_ContentRagePuff(const StageObj *obj, void **mesh, ModelMat **mats, ColorKey **colours, u16 *mode, f32 *uv);   /* a rage's breath as the family has it: 0 when it is not to be drawn */
u32 Pal_ContentBurstColour(const StageObj *obj, s32 part, s32 frame, u32 colour);   /* a part of an AttackBurst: COLOUR, or that of the family's fire */
void ContentK80_BreathImpact(ObjAttach *atk, s16 how, f32 *pos);

/* And the dromes' spit out of a jump: EMRANGED_PREY_SPIT with these variants, one for each of the five kinds of it. The game's have 0 to 3. */
#define EMRANGED_CONTENT_JUMP_SPIT 34   /* the client's number of the type */
#define EMRANGED_IS_JUMP_SPIT(atk) ((atk)->type == EMRANGED_PREY_SPIT && (atk)->stateVar1 >= EMRANGED_CONTENT_JUMP_SPIT)

f32 ContentDrome_SpitSpeed(void);
f32 ContentDrome_SpitFall(void);
void ContentDrome_SpitRow(ObjAttach *atk, s32 owner);
HitShape *ContentDrome_SpitShape(void);
s32 ContentDrome_SpitOwn(const ObjAttach *atk);          /* 1: its look is the client's own effect, and the game's is not drawn */
void ContentDrome_SpitLands(ObjAttach *atk, f32 *pos);
void Pal_ContentDromeBlow(Em *em, ObjAttach *o);         /* what the form of their quest adds to a blow of the game's own */

#endif
