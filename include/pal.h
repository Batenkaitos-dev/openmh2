#ifndef PAL_H
#define PAL_H

/*
 * The platform hooks the game's C calls on PC: the hardware the PS2's code touched directly, which on PC is
 * the platform layer's. Only PLATFORM_PC builds declare them; the matching
 * build sees nothing of this file.
 *
 * This is the one list: mh2-core's stub platform layer is generated from the
 * prototypes below (one per line, named Pal_*), so a hook is added here
 * first. The macros that use them are in hw_regs.h (the registers), dma.h
 * and ram_areas.h.
 */
#include "platform.h"
#include "common.h"

/*
 * The constructs the PS2's code spells with an instruction or with nothing,
 * which the platform layer does for the PC:
 * - PAL_POLL(): the mark of a "not ready" result or of a wait loop's
 *   iteration (Pal_Poll below). Nothing on the PS2.
 * - PAL_SYNC_EI(): `sync.l; ei`, which ends an interrupt handler. On PC,
 *   Pal_SyncEi.
 * - PAL_NOPS_8(), PAL_NOPS_7(): a run of nops, the body of a busy-wait
 *   delay. A delay takes no time on PC (section 3.6), so they are nothing.
 * - PC_ASPECT(): the camera's aspect ratio, the frame buffer's width over its height (640 / 448). The literal
 *   on the PS2. On PC it is the same unless the widescreen enhancement is on (off by default), when it is 4/3 wider (Pal_CameraAspect below): the projection (Camera_ApplyProjection), the frustum's
 *   planes (Camera_BuildFrustum) and the rail camera's yaw limit take it from here, so the picture is drawn
 *   for a 16:9 display. Other aspects (the equipment preview's own) stay literals.
 * - PC_FRUSTUM_ASPECT(): the aspect the frustum's planes (Camera_BuildFrustum) are built with: PC_ASPECT() until
 *   the widescreen enhancement's second level, then 3/4 of the 4:3 aspect, so that the planes cover the wider view.
 * - PC_VIEW_X(halfW): the half width of the player-in-view pyramid (Frustum_Build), halfW itself until the widescreen
 *   enhancement's second level, then 4/3 of it: the test follows the wider picture.
 * - PC_HUD_2D(), PC_HUD_PACKET(p, w), PC_HUD_PIVOT(x), PC_HUD_PIVOT_END(): the 2D picture's shape under the
 *   widescreen enhancement (its second level: the wider picture is shown at 16:9, so the 2D elements are drawn
 *   3/4 as wide about the picture's centre and keep their shape). A 2D emitter (src/main/prim.c) marks the packet it
 *   is about to send with PC_HUD_2D(); Prim_SendPacket's PC_HUD_PACKET(p, frame width) rewrites the marked packet's
 *   x coordinates. An element placed from a 3D point (the target marker) names that point's x as the pivot, in the
 *   frame's pixels, around its drawing: PC_HUD_PIVOT(x) ... PC_HUD_PIVOT_END(). Nothing on the PS2.
 * - PC_FREECAM_FIELD(on), PC_FREECAM_BEGIN(objs), PC_FREECAM_END(): the freecam's seam (pc/core/pal_freecam.c). The scenes
 *   that draw the world (a quest in the field, the village) bracket their Frame_Draw with PC_FREECAM_FIELD(1) and (0): the
 *   freecam is on only for their draw. Frame_Draw starts with PC_FREECAM_BEGIN(&objs), which hands over the camera's objects
 *   (PalFreecamObjs below), and ends with PC_FREECAM_END(). Nothing on the PS2.
 * - PC_LOADING_SCREEN(on): the game's loading screen opens (Loading_Open: 1) or closes (Loading_Close: 0). The host's fast
 *   loading (pc/core/ipc/host_ipc.c) does not wait for real time while it is open; nothing the game computes changes. Nothing on
 *   the PS2.
 * - PC_TEXT(s) at the top of each of the text layer's entry points (text_layer.c, font.c): s is the string the function was
 *   given, and the text pack (if one is chosen) may answer with its replacement for it (pc/core/io/host_text.c); the same
 *   string without one. Nothing on the PS2.
 * - The text pack in the lines that the game makes itself (pc/core/pal_text.c has the rules). What the game holds stays the original;
 *   these name a line's origin, so that the pack's is drawn for it. The first five (to PC_TEXT_SAID) are the string itself on the PS2, the others nothing.
 *   PC_TEXT_LINES(s, room): the pack's replacement for s, which is copied line by line into a buffer of room bytes: each line is cut to
 *   it at a whole character. PC_TEXT_ICONS(s, room): the same for a buffer that takes all of it, by a function that draws a button where
 *   %r stands. PC_TEXT_RUN(s): a run of a finished line that is used as a format. PC_TEXT_PART(part, text): part was cut from text.
 *   PC_TEXT_SAID(row, who): a row of the chat, said by who (255: the system, whose words are the game's).
 *   PC_TEXT_FIT(s, room): s becomes its replacement, for a buffer of room bytes.
 *   PC_TEXT_LINE(out, text, n): out is line n (from 0) of text.
 *   PC_TEXT_SAME(out, text): out is text by another way than the C library's (full-width letters, a struct's copy). PC_TEXT_SHORT(out, n, text):
 *   out is text cut to n bytes, with dots. PC_TEXT_PUT(out, text, mark, put): out is text with put (NULL: a
 *   number, or what a player typed) in the place of its mark, the last '$' or the first '%' and its letter. PC_TEXT_PUT_ALL(out, text, mark,
 *   fmt, name): out is text with name, printed with fmt, in the place of every mark.
 *   PC_TEXT_FORMAT_AGAIN(out, call, text): out was made from text by a function that fills in codes of its own; call makes it once more, from
 *   the pack's text (packText) into packOut. PC_TEXT_NOTICE(text, shown, width): the notice window's text, of which shown characters
 *   show.
 * - PC_CAM_LATCH(ctl, allowed), PC_CAM_KEYS(ctl, work, camControl), PC_CAM_TURN_STEP(ctl, step), PC_CAM_BLEND(...) and
 *   PC_CAM_TILT_RESET(work): the modern camera's seven places in the game's camera code (pc/core/pal_modcam.c; see Pal_SmoothCamera
 *   below). CamCtl_ReadPad latches the stick; CamFollow_GetKeys turns the stick into the D-pad's key for the turn and moves the tilt;
 *   CamFollow_Update sizes the turn's step by the push and blends the eye's offset toward the next view; the places where the game
 *   sets the view itself (the spit roast's turn, the blocked view, the camera's reset) put the tilt back. With the setting off every
 *   one does nothing. Nothing on the PS2.
 * - PC_FREECAM_STAGE(stage) in front of a draw statement names the stage of Frame_Draw (PAL_STAGE_* below) that follows: the
 *   statement runs as the game has it, and while the freecam's pose hides the stage its 2D packets draw nothing (in a field
 *   scene's draw only). Nothing on the PS2.
 */
/* PC_HUD_CORNER(side) ... PC_HUD_CORNER_END(): the 2D packets queued between them (and the text runs made between them) are a HUD group's
 * that widescreen's corner placement moves to the screen's left or right edge, in the picture only (pc/core/pal_hud.c). The pairs nest; an
 * inner pair may say none. Nothing on the PS2 (the argument is not evaluated there). */
#define PAL_HUD_NONE 0
#define PAL_HUD_LEFT 1
#define PAL_HUD_RIGHT 2
#if PLATFORM_PS2
#define PAL_POLL() ((void)0)
#define PC_ASPECT() 1.4285715f
#define PC_FRUSTUM_ASPECT() 1.4285715f
#define PC_VIEW_X(halfW) (halfW)
#define PC_HUD_2D() ((void)0)
#define PC_HUD_PACKET(p, frameWidth) ((void)0)
#define PC_HUD_QUEUED(q, qwc) ((void)0)
#define PC_HUD_PIVOT(x) ((void)0)
#define PC_HUD_PIVOT_END() ((void)0)
#define PC_HUD_CORNER(side) ((void)0)
#define PC_HUD_CORNER_END() ((void)0)
#define PC_FREECAM_FIELD(on) ((void)0)
#define PC_FREECAM_BEGIN(objs) ((void)0)
#define PC_FREECAM_END() ((void)0)
#define PC_FREECAM_STAGE(stage)
#define PC_SCENE_BEGIN()
#define PC_SCENE_END()
#define PC_TEXT(s) ((void)0)
#define PC_TEXT_DRAWN(s) ((void)0)
#define PC_TEXT_LINES(s, room) (s)
#define PC_TEXT_ICONS(s, room) (s)
#define PC_TEXT_RUN(s) (s)
#define PC_TEXT_PART(part, text) (part)
#define PC_TEXT_SAID(row, who) (row)
#define PC_TEXT_FIT(s, room) ((void)0)
#define PC_TEXT_LINE(out, text, n) ((void)0)
#define PC_TEXT_SAME(out, text) ((void)0)
#define PC_TEXT_SHORT(out, n, text) ((void)0)
#define PC_TEXT_PUT(out, text, mark, put) ((void)0)
#define PC_TEXT_PUT_ALL(out, text, mark, fmt, name) ((void)0)
#define PC_TEXT_FORMAT_AGAIN(out, call, text) ((void)0)
#define PC_TEXT_NOTICE(text, shown, width) ((void)0)
#define PC_TEXT_COLUMN(line, width) ((void)0)
#define PC_LOADING_SCREEN(on) ((void)0)
#define PC_GS_CAMERA(view, proj) ((void)0)
#define PC_GS_MODEL(handle, top, end, flags, prog, world, mask) ((void)0)
#define PC_GS_ANCHOR(id, point) ((void)0)
#define PC_GS_ANCHOR_END() ((void)0)
#define PC_GS_OWNER(slot) ((void)0)
#define PC_GS_OWNER_ANEW(slot, step) ((void)0)
#define PC_GS_OWNER_END() ((void)0)
#define PC_GS_RUN_NEW(run) ((void)0)
#define PC_GS_RUN(run) ((void)0)
#define PC_GS_RUN_END() ((void)0)
#define PC_CAM_LATCH(ctl, allowed) ((void)0)
#define PC_CAM_KEYS(ctl, work, camControl) ((void)0)
#define PC_CAM_TURN_STEP(ctl, step) ((void)0)
#define PC_CAM_BLEND(ctl, work, pl, distKind, offY, offZ) ((void)0)
#define PC_CAM_TILT_RESET(work) ((void)0)
#define PC_CTL_STORE(t, d, l, s) ((void)0)
#define PAL_SYNC_EI() __asm__ volatile ("sync.l\n\tei")
#define PAL_NOPS_8() __asm__ volatile ("nop\n nop\n nop\n nop\n nop\n nop\n nop\n nop")
#define PAL_NOPS_7() __asm__ volatile ("nop\n nop\n nop\n nop\n nop\n nop\n nop")
#else
#define PAL_POLL() Pal_Poll()
#define PAL_SYNC_EI() Pal_SyncEi()
#define PAL_NOPS_8() ((void)0)
#define PAL_NOPS_7() ((void)0)
#define PC_ASPECT() Pal_CameraAspect()
#define PC_FRUSTUM_ASPECT() Pal_FrustumAspect()
#define PC_VIEW_X(halfW) Pal_ViewHalfWidth(halfW)
#define PC_HUD_2D() Pal_HudMark()
#define PC_HUD_PACKET(p, frameWidth) Pal_HudPacket((p), (frameWidth))
#define PC_HUD_QUEUED(q, qwc) Pal_HudQueued((q), (qwc))
#define PC_HUD_PIVOT(x) Pal_HudPivot(x)
#define PC_HUD_PIVOT_END() Pal_HudPivotEnd()
#define PC_HUD_CORNER(side) Pal_HudCorner(side)
#define PC_HUD_CORNER_END() Pal_HudCornerEnd()
#define PC_FREECAM_FIELD(on) Pal_FreecamField(on)
#define PC_FREECAM_BEGIN(objs) Pal_FreecamBegin(objs)
#define PC_FREECAM_END() Pal_FreecamEnd()
#define PC_FREECAM_STAGE(stage) Pal_FreecamStage(stage);
#define PC_TEXT(s) ((s) = (void *)Pal_Text((const char *)(s)))
/* The text layer's vsnprintf, for a file that makes its own calls by this name. Without a pack the call is the game's own, from the game's
 * own file: the comparison with the original sees who calls (Pal_TextFormat is no way round it). */
#define PC_TEXT_VSNPRINTF(buf, size, fmt, ap) \
    (Pal_TextPack ? (void)Pal_TextFormat((buf), (size), (fmt), (ap)) : (void)(vsnprintf)((buf), (size), (fmt), (ap)))
#define PC_TEXT_DRAWN(s) ((void)0)
#define PC_TEXT_LINES(s, room) ((void *)Pal_TextLines((const char *)(s), (room)))
#define PC_TEXT_ICONS(s, room) ((char *)Pal_TextIcons((const char *)(s), (room)))
#define PC_TEXT_RUN(s) ((char *)Pal_TextRun((const char *)(s)))
#define PC_TEXT_PART(part, text) ((char *)Pal_TextPart((const char *)(part), (const char *)(text)))
#define PC_TEXT_SAID(row, who) ((char *)Pal_TextSaid((const char *)(row), (who)))
#define PC_TEXT_FIT(s, room) ((s) = (void *)Pal_TextFit((const char *)(s), (room)))
#define PC_TEXT_LINE(out, text, n) Pal_TextLine((const char *)(out), (const char *)(text), (n))
#define PC_TEXT_SAME(out, text) Pal_TextSame((const char *)(out), (const char *)(text))
#define PC_TEXT_SHORT(out, n, text) Pal_TextShort((const char *)(out), (n), (const char *)(text))
#define PC_TEXT_PUT(out, text, mark, put) Pal_TextPut((const char *)(out), (const char *)(text), (mark), (const char *)(put))
#define PC_TEXT_PUT_ALL(out, text, mark, fmt, name) Pal_TextPutAll((const char *)(out), (const char *)(text), (mark), (fmt), (name))
#define PC_TEXT_FORMAT_AGAIN(out, call, text)                        \
    do {                                                             \
        char *packText = (char *)Pal_TextAgain((const char *)(text)); \
        if (packText != NULL) {                                      \
            char packOut[2048]; /* a pack's text (TEXT_BUF_SIZE) and what is filled in */ \
            packOut[0] = 0;                                          \
            call;                                                    \
            Pal_TextPair((const char *)(out), packOut);              \
        }                                                            \
    } while (0)
#define PC_TEXT_NOTICE(text, shown, width) ((text) = Pal_TextNotice((text), &(shown), (width)))
#define PC_TEXT_COLUMN(line, width) Pal_TextColumn((const char *)(line), (width))
#define PC_LOADING_SCREEN(on) Pal_LoadingScreen(on)
#define PC_GS_CAMERA(view, proj) Pal_GsCamera((view), (proj))
#define PC_CAM_LATCH(ctl, allowed) Pal_CamLatch((ctl), (allowed))
#define PC_CAM_KEYS(ctl, work, camControl) Pal_CamKeys((ctl), (work), (camControl))
#define PC_CAM_TURN_STEP(ctl, step) ((step) = (s16)Pal_CamTurnStep((ctl), (step)))
#define PC_CAM_BLEND(ctl, work, pl, distKind, offY, offZ) Pal_CamBlend((ctl), (work), (pl), (distKind), (offY), (offZ))
#define PC_CAM_TILT_RESET(work) Pal_CamTiltReset(work)
#define PC_CTL_TRACE(t, d, l, s) ((void)0)
/* PC_SCENE_BEGIN() ... PC_SCENE_END(): the development builds' option --scene-off leaves the statements between them out (the scene's draws:
 * pictures of the HUD alone over a flat background). A release and the PS2 have neither macro's text. */
#define PC_SCENE_BEGIN()
#define PC_SCENE_END()
#define PC_CTL_STORE(t, d, l, s)              \
    do {                                      \
        PC_CTL_TRACE(t, d, l, s);             \
        gPalCtlCtx.type = (u8)(t);           \
        gPalCtlCtx.drawn = (u8)(d);           \
        gPalCtlCtx.locked = (u8)(l);          \
        gPalCtlCtx.state = (u16)(s);          \
        gPalCtlCtx.set = 1;                   \
        gPalCtlCtx.seq++;                     \
    } while (0)
/* A release build keeps the labels only when the host made the pass's ring (the higher frame rates): Pal_GsLabels is set once, as the core
 * attaches, and is 0 otherwise, so that at 30 no label is made or stored and the game's path is the flag's test. */
extern int Pal_GsLabels;
#define PC_GS_MODEL(handle, top, end, flags, prog, world, mask) (Pal_GsLabels ? Pal_GsModel((handle), (top), (end), (flags), (prog), (world), (mask), __builtin_return_address(0)) : (void)0)
#define PC_GS_ANCHOR(id, point) (Pal_GsLabels ? Pal_GsAnchor((id), (point)) : (void)0)
#define PC_GS_ANCHOR_END() (Pal_GsLabels ? Pal_GsAnchorEnd() : (void)0)
#define PC_GS_OWNER(slot) (Pal_GsLabels ? Pal_GsOwner(slot) : (void)0)
#define PC_GS_OWNER_ANEW(slot, step) (Pal_GsLabels ? Pal_GsOwnerAnew((slot), (step)) : (void)0)
#define PC_GS_OWNER_END() (Pal_GsLabels ? Pal_GsOwnerEnd() : (void)0)
#define PC_GS_RUN_NEW(run) (Pal_HudRunNew(run), Pal_GsLabels ? Pal_GsRunNew(run) : (void)0)
#define PC_GS_RUN(run) (Pal_HudRun(run), Pal_GsLabels ? Pal_GsRun(run) : (void)0)
#define PC_GS_RUN_END() (Pal_HudRunEnd(), Pal_GsLabels ? Pal_GsRunEnd() : (void)0)
#endif

#if PLATFORM_PC

/*
 * The EE's RAM and the scratchpad (defined in mh2-core). Pal_EeRam holds the
 * RAM the game addresses as fixed areas, each at its PS2 offset: the address
 * of the PS2's 0x00AC8000 is Pal_EeRam + 0xAC8000. Pal_Spr is the
 * scratchpad's 16 KB (the PS2's 0x70000000 + offset is Pal_Spr + offset).
 * Both lie below 0x10000000, and on i686
 * their addresses are link-time constants, which a static initializer may
 * use. Both are page-aligned: the game moves quadwords through them (the
 * packet templates copied into the scratchpad, the DMA tags).
 */
extern u8 Pal_EeRam[0x2000000] __attribute__((aligned(4096)));
extern u8 Pal_Spr[0x4000] __attribute__((aligned(4096)));

/*
 * The block's address of a PS2 address, and the scratchpad's of an offset, as
 * integers (u32 is a pointer's size on i686). Both are address constants, so
 * a static initializer may hold one.
 */
#define PAL_RAM(addr) ((u32)(Pal_EeRam + (addr)))
#define PAL_SPR(offset) ((u32)(Pal_Spr + (offset)))

/*
 * The PS2 address of a host pointer into the game's data or the RAM block
 * (pc/core/data_c.h): what the game hands the IOP holds
 * PS2 addresses, so a builder that stores a pointer for the IOP stores this.
 * A pointer in neither stops the core.
 */
unsigned int DataC_Ps2Of(const void *p);

/*
 * The EE's hardware registers (the timers, VIF1 and the DMA channels) and
 * the GS's privileged registers: a read returns the register's value, a
 * write takes effect in the platform. addr is the register's address on the
 * PS2 (0x1000xxxx, 0x1200xxxx; include/hw_regs.h names them). The game
 * reaches them through HW_RD32, HW_WR32, HW_RD64, HW_WR64 and HW_WR128,
 * which expand to these on PC.
 */
u32 Pal_EeRegRead32(u32 addr);
void Pal_EeRegWrite32(u32 addr, u32 value);
void Pal_EeRegWrite128(u32 addr, const void *qword);
u64 Pal_GsRegRead64(u32 addr);
void Pal_GsRegWrite64(u32 addr, u64 value);

/*
 * `sync.l; ei` at the end of an interrupt handler: the EE's EI, the kernel's
 * interrupt enable, as the handler sets it before it returns. In a handler it
 * changes only what the handler reads back; the interrupts raised meanwhile
 * are taken at the return.
 */
void Pal_SyncEi(void);

/*
 * The camera's aspect ratio (PC_ASPECT above): 1.4285715f (640 / 448), or 4/3 wider (the float nearest to
 * 640 / 448 * 4/3, a constant) when the widescreen setting is on. The setting is the core's --widescreen
 * (pc/core/pal_camera.c).
 */
f32 Pal_CameraAspect(void);

/*
 * The widescreen enhancement's level: 0 off, 1 the camera (the projection, the frustum, the rail camera's yaw limit),
 * 2 the camera and the 2D picture's shape and the view tests (pc/core/pal_camera.c). Pal_FrustumAspect is the aspect
 * of Camera_BuildFrustum's planes: Pal_CameraAspect() below level 2, 3/4 of the 4:3 aspect from level 2 on.
 */
s32 Pal_WidescreenLevel(void);
f32 Pal_FrustumAspect(void);
f32 Pal_ViewHalfWidth(f32 halfW);   /* PC_VIEW_X: 320 becomes 4/3 of it at level 2, any other value stays */

/*
 * The modern camera (pc/core/pal_modcam.c; the core's --smooth-camera): the right stick turns the follow camera at a speed that
 * follows the push and tilts it smoothly between the game's own lowest and highest views, a diagonal doing both. An enhancement: off
 * by default, and with it off the camera is the game's to the bit (every function below does nothing); with it on and the stick at
 * rest it is the game's too. The stick's two numbers (-127 to 127) are latched into the camera's own state (include/camera.h:
 * CamCtl padCamTurn and padCamTilt, CamFollow tiltFrac), so a saved state carries them. Game code asks only inside PLATFORM_PC
 * blocks, through the PC_CAM_* macros.
 */
s32 Pal_SmoothCamera(void);
struct CamCtl;
struct CamFollow;
struct Player;
void Pal_CamLatch(struct CamCtl *ctl, s32 allowed);
void Pal_CamKeys(struct CamCtl *ctl, struct CamFollow *work, s32 camControl);
s32 Pal_CamTurnStep(struct CamCtl *ctl, s32 step);
void Pal_CamBlend(struct CamCtl *ctl, struct CamFollow *work, struct Player *pl, u16 distKind, f32 *offY, f32 *offZ);
void Pal_CamTiltReset(struct CamFollow *work);

/*
 * The offline hub enhancement's setting (pc/core/pal_hub.c): 1 when the village's gate leads to the online town played
 * offline (the core's --offline-hub), else 0. Off by default; with it off the game is Dos as it was. Game code asks it
 * only inside PLATFORM_PC blocks.
 */
s32 Pal_OfflineHub(void);




























































































































































































































































/*
 * The 2D picture's shape (pc/core/pal_hud.c; level 2): Pal_HudMark marks the packet the emitter is about to send,
 * Pal_HudPacket(packet, frameWidth) rewrites the x coordinates of a marked packet (the GS's 12.4 fixed point, in
 * integers: x' = c + (x - c) * 3/4 about the pivot c, the picture's centre unless Pal_HudPivot named a point) and
 * leaves a primitive that spans the frame's whole width alone (a fade, a background, a letterbox bar).
 * Pal_HudPivot(x): the pivot, in the 640-wide coordinates the emitters take; Pal_HudPivotEnd: the centre again.
 */
void Pal_HudMark(void);
/* PC_TEXT and the macros beside it (pc/core/pal_text.c). Pal_TextOf: the replacement, or NULL. Pal_TextFormat and Pal_TextFormatRun are the
 * text layer's vsnprintf and vsprintf with a pack (AP is a va_list). */
const char *Pal_Text(const char *s);
const char *Pal_TextOf(const char *s);
const char *Pal_TextAgain(const char *s);
const char *Pal_TextFit(const char *s, u32 room);
const char *Pal_TextIcons(const char *s, u32 room);
const char *Pal_TextPart(const char *part, const char *text);
const char *Pal_TextSaid(const char *row, u32 who);
void Pal_TextLine(const char *out, const char *text, s32 n);
const char *Pal_TextLines(const char *s, u32 room);
const char *Pal_TextRun(const char *s);
void Pal_TextSame(const char *out, const char *text);
void Pal_TextShort(const char *out, u32 n, const char *text);
void Pal_TextPut(const char *out, const char *text, char mark, const char *put);
void Pal_TextPutAll(const char *out, const char *text, const char *mark, const char *fmt, const char *name);
void Pal_TextPair(const char *out, const char *with);
char *Pal_TextNotice(char *text, s32 *shown, s32 width);
void Pal_TextColumn(const char *line, u32 width);
extern int Pal_TextPack;   /* 1 with a pack that has a table of texts */
void Pal_TextDrawn(const char *s);
s32 Pal_TextFormat(char *buf, s32 size, const char *fmt, __builtin_va_list ap);
s32 Pal_TextFormatRun(char *buf, s32 room, const char *fmt, __builtin_va_list ap);
/*
 * The hunter selection's one question of the port's (pc/core/pal_ask.c). Pal_HunterAsk, each frame of the game's own yes or no: S is the hunter the cursor stands on, of SLOT on the card in PORT; YES: the
 * player has just said yes to him; PRESSED and HELD the pad's words. PAL_ASK_NONE: the game goes on with its own answer. PAL_ASK_OPEN: the question stands, the pad is its own. PAL_ASK_BACK: he is not
 * loaded. Pal_HunterTold, each frame after the load: 1 while the player is being told something. Pal_HunterAskDraw draws what stands open: 1, or 0 when
 * nothing does.
 */
struct SaveData;
#define PAL_ASK_NONE 0
#define PAL_ASK_OPEN 1
#define PAL_ASK_BACK 2
/* what he may be told of the file beside his card: */
#define PAL_NOTICE_BEFORE  1    /* the file was damaged: the one of the save before took its place */
#define PAL_NOTICE_DAMAGED 2    /* it was damaged, and nothing could take its place */
#define PAL_NOTICE_FULL    3    /* the box had no room for all of it */
#define PAL_NOTICE_MISSING 4    /* the pack in use does not have all of it */
s32 Pal_HunterAsk(const struct SaveData *s, u32 slot, u32 port, s32 yes, u32 pressed, u32 held);
s32 Pal_HunterTold(u32 pressed);
s32 Pal_HunterAskDraw(void);
/* A hunter made with the content off (pc/core/pal_ask.c): S was made just now for SLOT; the game has written the hunter of SLOT to the card in PORT. What lies beside the card for the one before him,
 * when that one had the same name, sex and face, is not his: once he is on the card it is put aside. */
void Pal_HunterMade(const struct SaveData *s, u32 slot);
void Pal_HunterWritten(u32 slot, u32 port);
void Pal_HudPacket(u32 *packet, s32 frameWidth);
void Pal_HudPivot(s32 x);
void Pal_HudPivotEnd(void);
void Pal_HudCorner(s32 side);
void Pal_HudCornerEnd(void);
void Pal_HudRunNew(const void *run);
void Pal_HudRun(const void *run);
void Pal_HudRunEnd(void);
/*
 * The freecam's hide (photo mode; pc/core/pal_hud.c): while Pal_HudHide(1) is set, a marked 2D packet keeps its place in the
 * buffers and the queue and draws nothing (its vertices go outside the scissor), so every stage runs as the game has it.
 * Set by Pal_FreecamStage for the stage in progress. Pal_HudHideStats: the packets hidden, and those of a shape it can't read.
 */
void Pal_HudHide(s32 on);
void Pal_HudQueued(u32 *queued, s32 qwc);   /* PC_HUD_QUEUED: the queued packet and its size in quadwords (the tag's too), after PC_HUD_PACKET */
void Pal_HudHideStats(u32 *hidden, u32 *unparsed);

/*
 * The freecam's seam (pc/core/pal_freecam.c). The game hands over the objects the camera publishes and the draw reads:
 * the layer takes no address of game memory from anywhere else. Pal_FreecamBegin, at the start of Frame_Draw, puts the
 * freecam's view in them for the length of the draw when a pose is in force and Pal_FreecamField(1) says it is a field
 * scene's draw; Pal_FreecamEnd puts back each one that still holds the value Pal_FreecamBegin put there (the draw
 * writes the projection itself). With no pose, both do nothing.
 * view: the view matrix the draw's geometry takes (gMtxView, slot 33); viewCopy: gViewMatrix; camMatrix: gCamMatrix, the
 * view matrix's inverse (the billboards, the sky bands, the shadows); camYaw: gCamYawMtx. All 4 x 4 f32.
 * viewLight: the direction of the scene's light that shines along the view (light set 1's third: LightSet_UpdateAll turns it by
 * camMatrix in the update, before the draw); drawLight: the render state's own copy of it, of length 1 (gRsLights[2]), which
 * the draw's last LightSet_Apply leaves behind. eye, at, up, fov, fovPrev, roll: the camera struct's. proj: what applyProjection (Camera_ApplyProjection) writes from
 * the camera's fov: the projection slot, the viewport matrix, the clip and screen projections, the frustum planes.
 */
typedef struct PalFreecamItem {
    void *p;
    u32 bytes;
} PalFreecamItem;

typedef struct PalFreecamObjs {
    f32 *view;
    f32 *viewCopy;
    f32 *camMatrix;
    f32 *camYaw;
    f32 *viewLight;
    f32 *drawLight;
    f32 *eye;
    f32 *at;
    f32 *up;
    f32 *fov;
    f32 *fovPrev;
    f32 *roll;
    PalFreecamItem proj[5];
    void (*applyProjection)(void);
} PalFreecamObjs;

void Pal_FreecamField(s32 on);
void Pal_FreecamBegin(const PalFreecamObjs *objs);
void Pal_FreecamEnd(void);
/* AreaAtmos_Draw: the place of a sheet that hangs before the camera (POS), before the free camera while that draws; POINT: what it hangs toward (NULL: nothing, it keeps its place in the view). */
const f32 *Pal_FreecamSheet(const f32 *pos, const f32 *point);

/*
 * The stages of Frame_Draw after the world, in the order of the code (the freecam pose's hide mask has a bit for each). The
 * scene's own stages (the two fades and the loading letters) are never hidden by a pose.
 */
enum {
    PAL_STAGE_PRIM = 0,      /* the primitives (Prim_DrawAll) */
    PAL_STAGE_TEXT6,         /* text list 6 and page 6 */
    PAL_STAGE_TEXT0,         /* lists 0a and 0b and page 0 */
    PAL_STAGE_TEXT1,         /* list 1 and page 1 */
    PAL_STAGE_EQUIP,         /* the equipment preview */
    PAL_STAGE_TEXT2,         /* list 2 and page 2 */
    PAL_STAGE_TEXT4,         /* list 4 and page 4 */
    PAL_STAGE_OT3,           /* text layer 3's ordering table */
    PAL_STAGE_FADE_B,        /* FadeB_Draw (the scene's) */
    PAL_STAGE_TEXT3,         /* page 3 */
    PAL_STAGE_TEXT5,         /* list 5 and page 5 */
    PAL_STAGE_FADE_A,        /* FadeA_Draw, from Callbacks_Run (the scene's) */
    PAL_STAGE_LOADING,       /* Loading_DrawLetters, from Callbacks_Run (the scene's) */
    PAL_STAGE_COUNT
};
/* The stage that is about to draw (PC_FREECAM_STAGE): while the pose hides it, its 2D packets draw nothing (Pal_HudHide). Every
 * stage runs. A stage outside the list (PAL_STAGE_COUNT) is the end of the stages. */
void Pal_FreecamStage(s32 stage);

/* The loading screen is open (1) or closed (0): the pacer's signal for fast loading (pc/core/ipc/ipc_glue.c). */
void Pal_LoadingScreen(s32 on);

/*
 * The camera a model is drawn with (Model_Draw: gMtxView and gMtxProjClip, the two matrices the packet builders multiply a model's own
 * matrix by), handed to the renderer for the in-between pictures of a higher frame rate. Pal_GsCamera sends the 32 floats only when
 * they differ from the last it sent. It changes nothing the game sees. Nothing on the PS2.
 */
void Pal_GsCamera(const f32 *view, const f32 *proj);

/*
 * The label of a model draw (Model_Draw: its handle, the first and the last tag of its DMA chain, its flags, its VU1 program and gMtxSlots[0], the matrix of
 * the model): the renderer knows by it which GIF data is which model's, for the in-between pictures of a higher frame rate. The record goes
 * into the ring when the DMA reads that tag, before the data the chain makes. It changes nothing the game sees. Nothing on the PS2, and nothing
 * in a release build of the port (which has no higher frame rates).
 */
void Pal_GsModel(u32 handle, const void *top, const void *end, s32 flags, s32 prog, const f32 *world, s32 mask, const void *site);

/*
 * PC_GS_MODEL's last argument, mask, is the model's bone mask (ModelEntry.boneMask): a bit for each slot of gMtxSlots its skinned strips use, the slots
 * the packet builders copy into the draw's data; the rest of a skinned packet's data is not written for the draw. Pal_GsModel's last parameter is the
 * return address of Model_Draw: where in the game the draw was called from (a diagnostic: the renderer's logs name the function that made a draw, and
 * `nm` on the core resolves it).
 *
 * The label of a 2D element that follows a 3D point (PC_GS_ANCHOR(id, point) ... PC_GS_ANCHOR_END(), around the drawing of the target marker, a name tag, a
 * monster's bar: what the game places from Camera_ProjectPoint): id names the element (the call site's number in the high half, the thing it belongs to
 * in the low), point is the world point (3 floats) it is placed from. The packets the 2D emitters queue between the two calls (Pal_HudQueued) are the
 * anchor's: the renderer moves them with the point's screen position between the steps of a higher frame rate, and leaves every other 2D element as the
 * game draws it. The camera is the game's gMtxView and gMtxProjClip at the call. It changes nothing the game sees. Nothing on the PS2, and nothing in a
 * release build of the port.
 */
void Pal_GsAnchor(u32 id, const f32 *point);
void Pal_GsAnchorEnd(void);

/*
 * The owner of the model draws (PC_GS_OWNER(slot) ... PC_GS_OWNER_END(), around the callback of each node of an ordering table or draw list: Task_RunList):
 * slot is the node whose callback runs, and each PC_GS_MODEL made between the two calls carries it in its label. The renderer pairs a draw with its owner's
 * draw of the step before (a puff of dust with the same puff, not with another drawn with the same model). The pairs nest (a callback that runs a list of
 * its own gives its draws their own owner, and its own again after it). It changes nothing the game sees. Nothing on the PS2; in a release build of the
 * port, as PC_GS_MODEL, only with the higher frame rates.
 */
void Pal_GsOwner(const void *slot);
/*
 * PC_GS_OWNER_ANEW(slot, step) ... PC_GS_OWNER_END(): the same for a thing the game puts at a new place by chance each step (the sparks that jump over a Khezu's
 * body): step counts the steps, and the slot's draws are never paired with those of the step before, so that no frame between two steps shows them half way
 * from one place to the next. A step below nought: PC_GS_OWNER(slot).
 */
void Pal_GsOwnerAnew(const void *slot, int step);
void Pal_GsOwnerEnd(void);

/*
 * The game's text is queued as runs (Font_Printf: PC_GS_RUN_NEW(run) for each new one) and drawn later, once a frame (Font_DrawPage: PC_GS_RUN(run) ... PC_GS_RUN_END()
 * around the drawing of each run). A run made while an anchor is open is that anchor's: its glyph packets, when they are drawn, are labelled with it (the point and the
 * camera are those of the anchor when the run was made). Nothing on the PS2, and nothing in a release build of the port.
 */
void Pal_GsRunNew(const void *run);
void Pal_GsRun(const void *run);
void Pal_GsRunEnd(void);

/*
 * Asked at the start of each step of the game main loop (SubMain_Step): 1 when this step is a frozen frame (the last field
 * frame's draw again and the flip, nothing else), 0 for a real frame, 2 for the first real frame after frozen ones (its flip
 * timing is put back). See pc/core/pal_freecam.h.
 */
s32 Pal_FreezeStep(void);

/*
 * A poll event: the game's code is in a spin and
 * its test said "not ready". The polled-wait table lists the spins. The original's "not ready" is the taken
 * backward branch to a listed loop head (a `loop` record), or the return of a listed library function whose
 * result says so (a `ret` record). The game's C calls PAL_POLL() exactly there:
 *   - where the loop decides to go round again: after the test came out true, before the body runs again.
 *     A mark in a loop that waits for nothing else, or at the end of a loop that ends without going round,
 *     is wrong: the mark runs once per taken branch, not once per iteration of the body;
 *   - in a loop MWCC rotates (`while (test) { body }` becomes `if (test) do { body } while (test)`), the
 *     first test is not a branch back, so the PC form is `if (test) for (;;) { body; if (!test) break;
 *     PAL_POLL(); }` (FileQueue_Flush, Afs_ReadFileIdle);
 *   - in a `do { } while (test)` the mark follows the test: `if (test) PAL_POLL();` ends the body
 *     (OpenAfs's retry); an empty `while (test) { PAL_POLL(); }` is the same;
 *   - a `for (;;)` with its tests inside marks at its end;
 *   - a read the PS2 does once stays one read (Dma_StoreImage's gDmaRecvQwc).
 * A "ready" result calls nothing. The platform layer's versions of the library functions the file lists mark
 * their own results.
 *
 * It is a poll event when the previous one came with no wait in between: the instant is then settled (the
 * due events, the IOP, the SIF and the deliverable interrupts), and time moves to the next event once it is
 * settled. The first "not ready" after a wait only notes it and returns at once: a query is not a spin. In
 * an interrupt handler a poll event moves time and fires events but delivers nothing. The original game's
 * equivalent is sched_poll_event.
 */
void Pal_Poll(void);

/*
 * The Frontier controls preset's context (pc/core/pal_ctl.c): what Player_CopyPadInput stores for the platform layer to read, through
 * PC_CTL_STORE: the hunter's weapon type, whether the weapon is drawn, whether the input is locked (0 free in the field, 1 locked, 2 free in the town), and a count that rises with
 * each store (the platform layer takes a count that stopped rising as the context none). Nothing is called and nothing the game
 * reads is changed.
 */
typedef struct PalCtlCtx {
    u8 type;    /* the hunter's weapon type, 0 to 10 for Dos's types */
    u8 drawn;    /* the weapon is drawn */
    u8 locked;   /* 0: the field's input is free; 1: locked (a menu, a supply box, a delivery, the quest's lock); 2: free in the town */
    u8 set;      /* 0 until the first store */
    u16 state;   /* the hunter's state group in the high byte and its state in the low byte (the hunting horn's play stances are read from it) */
    u32 seq;     /* rises by one at each store */
} PalCtlCtx;

extern PalCtlCtx gPalCtlCtx;

/* 1 while the Frontier controls are on (pc/core/pal_ctl.c): the sword and shield's guard then takes the item button, as Frontier's does
 * (Player_GuardItem, src/game/player_states.c). 0 with Dos's own controls. */
s32 Pal_ItemFromGuard(void);
/* Called by each step of the game that asks for that button (Player_GuardItem, the drawn idle): 1 when the step before asked too. Only then does a
 * press count, as in Frontier, whose inputs are live from the step after the first question. */
s32 Pal_ItemAsked(void);

#endif /* PLATFORM_PC */

#endif /* PAL_H */
