/* The fire breath of Lunastra and Teostra (EMFX_BREATH_CHAIN) in the game's own compiled code: EmEffectAttack_InitChain sets up
 * eight links in a work block that still holds another object's words, and EmEffectAttack_RunChain runs a frame on them.
 * The PC's compiler once left the whole loop out (a variable was handed on before it was set): no link was set up, and the
 * breath ran on the old words. The rest of the game is breath_chain_fakes.c; main is cdecl for the C runtime. */
#include "common.h"
#include "em.h"
#include "objattach.h"
#include "draw_slots.h"

__attribute__((cdecl)) int printf(const char *, ...);

#define LINKS 8                 /* EmEffectAttackChain.link */
#define LINK_BYTES 100          /* EmEffectAttackLink; the offsets below are its fields' */
#define LINK_INDEX 0x02
#define LINK_POS 0x04
#define LINK_AGE 0x10
#define LINK_DELAY 0x12
#define LINK_SCALE 0x1C
#define LINK_DRAW 0x20
#define BREATH_MOTION 1047      /* EmEffectAttack_RunChain follows the bone while the owner plays it */
#define SCALE_STEP 0.2f
#define NEAR 0.001f

void EmEffectAttack_InitChain(ObjAttach *o);
s32 EmEffectAttack_RunChain(ObjAttach *o);
extern s16 EmEffectAttack_PartCounts[16];
extern f32 FakeBone[16];
extern DrawSlot FakeSlots[16];
extern int FakeSlotsTaken, FakeRandoms, FakeQueued;

static ObjAttach sBreath;
static Em sOwner;
static u32 sBlocks[2 * 512 / 4];    /* EmEffectAttack_CreateChain takes two blocks */
static int sBad;

static void Want(const char *what, int link, int ok)
{
    if (!ok) {
        printf("breath_chain: link %d: %s\n", link, what);
        sBad++;
    }
}

static s16 LinkS16(int link, int at) { return *(s16 *)((u8 *)sBlocks + link * LINK_BYTES + at); }
static f32 *LinkF32(int link, int at) { return (f32 *)((u8 *)sBlocks + link * LINK_BYTES + at); }
static DrawSlot *LinkDraw(int link) { return *(DrawSlot **)((u8 *)sBlocks + link * LINK_BYTES + LINK_DRAW); }

__attribute__((cdecl)) int main(void)
{
    f32 off;
    int i;

    for (i = 0; i < (int)(sizeof(sBlocks) / sizeof(sBlocks[0])); i++) {
        sBlocks[i] = 0x6FD0000Cu;       /* an older object's words */
    }
    FakeBone[12] = 1000.0f;             /* the mouth's place */
    FakeBone[13] = 300.0f;
    FakeBone[14] = -500.0f;
    EmEffectAttack_PartCounts[EMFX_BREATH_CHAIN] = LINKS;   /* the game's data is not in the program */
    sOwner.active = 1;
    sOwner.motionId[0] = BREATH_MOTION;
    sBreath.type = EMFX_BREATH_CHAIN;
    sBreath.owner = (void *)&sOwner;
    sBreath.buf = (u8 *)sBlocks;

    EmEffectAttack_InitChain(&sBreath);
    Want("eight random numbers are rolled, eight draw slots taken", -1, FakeRandoms == LINKS && FakeSlotsTaken == LINKS);
    for (i = 0; i < LINKS; i++) {
        Want("its place in the chain", i, LinkS16(i, LINK_INDEX) == i);
        Want("its age", i, LinkS16(i, LINK_AGE) == LINKS - i);
        Want("its delay", i, LinkS16(i, LINK_DELAY) == -1 - i);
        off = *LinkF32(i, LINK_SCALE) - (1.0f + SCALE_STEP * i);    /* the game's sum has the PS2's rounding, this one the PC's */
        Want("its scale", i, off > -NEAR && off < NEAR);
        Want("its draw slot", i, LinkDraw(i) == &FakeSlots[i] && FakeSlots[i].part == i && FakeSlots[i].owner == (void *)&sBreath);
    }
    if (sBad == 0) {                    /* a frame on links that are not set up would end the program */
        sBreath.ownerMotion = 1;
        Want("the chain goes on", -1, EmEffectAttack_RunChain(&sBreath) == 0 && sBreath.stateVar0 == 0);
        Want("every link is queued to be drawn", -1, FakeQueued == LINKS);
        for (i = 0; i < LINKS; i++) {
            f32 *pos = LinkF32(i, LINK_POS);

            Want("it lies ahead of the mouth, at its height", i, pos[0] == FakeBone[12] && pos[1] == FakeBone[13] && pos[2] >= FakeBone[14]);
            Want("its slot is where it is", i, FakeSlots[i].pos[0] == pos[0] && FakeSlots[i].pos[1] == pos[1] && FakeSlots[i].pos[2] == pos[2]);
        }
    }
    if (sBad) {
        printf("breath_chain: FAILED, %d\n", sBad);
        return 1;
    }
    printf("breath_chain: OK, %d links set up and run\n", LINKS);
    return 0;
}
