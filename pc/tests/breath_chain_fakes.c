/* What src/game/em_effect_attack.c asks of the rest of the game, for breath_chain.c: a few functions that answer, and
 * the others, which the test's way does not reach: each ends the program with its name. Without the game's headers, so that
 * a line is enough for each; built with the game's flags, so that the names and the way of the arguments are the game's. */
#include <stdio.h>

typedef struct { unsigned next; float key; float pos[3]; void *draw; void *owner; int part; } FakeSlot;   /* DrawSlot (include/draw_slots.h) */

/* ---- the game's data that the file reads ---- */
char gCommonModels[64], gDrawOt32[64], gDrawOtSorted[64], gScene[0x8000];
float gCamMatrix[16], EmEffectAttack_BoneOfsY[48], EmEffectAttack_BoneOfsZ[48];
short EmEffectAttack_CongalalaBreathDelays[16];

/* ---- what answers ---- */
float FakeBone[16];             /* the matrix every bone has: the place in its last row */
FakeSlot FakeSlots[16];
int FakeSlotsTaken, FakeRandoms, FakeQueued;

void *Em_Bone(void *em, short bone) { (void)em; (void)bone; return FakeBone; }
short DrawSlot_Alloc(void) { return (short)FakeSlotsTaken++; }
void *DrawSlot_Get(int slot) { return &FakeSlots[slot & 15]; }
int Rand_Next(int n) { (void)n; return ++FakeRandoms; }
void OT_AddByDepth(void *ot, void *slot, unsigned n, int far) { (void)ot; (void)slot; (void)n; (void)far; FakeQueued++; }
void Em_PlaySeChecked(void *em, int se, int a, float *pos, int b, int c) { (void)em; (void)se; (void)a; (void)pos; (void)b; (void)c; }
void Mtx_GetTrans(float *out, float *m) { out[0] = m[12]; out[1] = m[13]; out[2] = m[14]; }
void Vec_Copy(float *d, float *s) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }
void Vec_Add(float *d, float *a, float *b) { d[0] = a[0] + b[0]; d[1] = a[1] + b[1]; d[2] = a[2] + b[2]; }
void Vec_DirToAngles(float *dir, short *pitch, short *yaw) { (void)dir; *pitch = 0; *yaw = 0; }
void Vec_RotateX(float *v, float a) { (void)v; (void)a; }
void Vec_RotateY(float *v, float a) { (void)v; (void)a; }
void Vec_RotateSelf(float *v, void *m) { (void)v; (void)m; }

/* ---- what the test does not reach ---- */
__attribute__((cdecl, noreturn)) void exit(int);
static void Stop(const char *name) { printf("breath_chain: %s was called\n", name); exit(2); }
#define NOT_REACHED(name) void name(void) { Stop(#name); }
NOT_REACHED(AreaGrid2_GetFloorYFiltered) NOT_REACHED(Area_DayId) NOT_REACHED(Area_IdForCurrentTime) NOT_REACHED(AttackBurst_CreateAtScaled)
NOT_REACHED(CamShake_SetA) NOT_REACHED(Color_EvalKeys) NOT_REACHED(DrawSlotB_Alloc) NOT_REACHED(DrawSlotB_Free) NOT_REACHED(DrawSlotB_Get)
NOT_REACHED(DrawSlot_Free) NOT_REACHED(DustCloud_CreateAt) NOT_REACHED(Effect_DrawModel) NOT_REACHED(Effect_DrawModelAdd)
NOT_REACHED(Effect_GetColor) NOT_REACHED(EmImpactAttack_CreateAt) NOT_REACHED(EmMotion_ReachedFrame) NOT_REACHED(EmSlot_FindKind)
NOT_REACHED(Em_BonePos) NOT_REACHED(Em_GetBone) NOT_REACHED(Em_PlaySeAtPos) NOT_REACHED(Explosion_CreateOwned)
NOT_REACHED(FireBlast_CreateScaled) NOT_REACHED(Gs_SetState) NOT_REACHED(Key_LerpVec2) NOT_REACHED(Key_LerpVec3) NOT_REACHED(Math_Absf)
NOT_REACHED(Math_Atan2) NOT_REACHED(Math_Sqrtf) NOT_REACHED(MonsterFx_CreateAt) NOT_REACHED(MonsterFx_CreateAtAngled)
NOT_REACHED(MonsterFx_CreateAtYaw) NOT_REACHED(MonsterFx_CreateMoving) NOT_REACHED(Mtx_Billboard) NOT_REACHED(Mtx_Concat3x3)
NOT_REACHED(Mtx_Copy) NOT_REACHED(Mtx_FromScaleRotTrans) NOT_REACHED(Mtx_Identity) NOT_REACHED(Mtx_RotateX) NOT_REACHED(Mtx_RotateY)
NOT_REACHED(Mtx_Translation) NOT_REACHED(ObjAttach_Alloc) NOT_REACHED(ObjAttach_Free) NOT_REACHED(ObjAttach_MoveAccel)
NOT_REACHED(ObjAttach_StartOwnedAttack) NOT_REACHED(Player_InCurrentArea) NOT_REACHED(Player_TestSetFlags) NOT_REACHED(Rand_Signed)
NOT_REACHED(Rand_Unit) NOT_REACHED(Sound_PlaySeAtPosChecked) NOT_REACHED(Vec_Diff) NOT_REACHED(Vec_Elevation) NOT_REACHED(Vec_Heading)
NOT_REACHED(Vec_Scale)



