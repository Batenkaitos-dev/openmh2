/*
 * The 2D picture's shape under the widescreen enhancement (include/pal.h: PC_HUD_2D, PC_HUD_PACKET; level 2).
 *
 * With widescreen on, the game's 640 x 448 picture is shown at 16:9, 4/3 as wide as it is drawn. The camera takes
 * care of the 3D picture (Pal_CameraAspect); the 2D elements (the gauges, the menus, the text) would be 4/3 too wide.
 * So each 2D primitive's x coordinates are moved to 3/4 of their distance from the picture's centre, which is
 * what the display then stretches back: the element has its own shape, in the middle 480 columns of the frame.
 *
 * The primitives are rewritten in the packet the game's 2D emitters (src/main/prim.c) built, right before it is queued:
 * one place for the ten emitters and everything that reaches them (277 direct sprite calls, the sprite queue, the
 * menus' and the fonts' glyphs). The x of a vertex is the GS's XYZ2 register field, 12.4 fixed point, so
 * x' = c + (x - c) * 3 / 4 is integer arithmetic (C's division, toward zero, so that the left and right of a symmetric
 * element stay symmetric); c is the GS's coordinate centre (the middle of the frame) or, for an element placed from a
 * 3D point (Pal_HudPivot), that point's x. A primitive that spans the frame's whole width (a fade, a background, a
 * letterbox bar) is left as it is: it covers the stretched picture's edges too. Outside a pivot, a vertex that is at
 * the frame's left or right edge (or past it) stays there, so a band or a window that touches the screen's edge in
 * the original still reaches it; every other vertex follows the 3/4 map, so pieces that share a vertex stay joined.
 * The frame is 512 pixels wide in the
 * game's usual display mode (the display stretches it to 640) and 640 in the other; the emitters take 640-wide
 * coordinates and scale them to it, so the pivot, which is in those coordinates, is scaled the same way.
 */
#include "pal_core.h"

#include "pal.h"
#include "host.h"
#include "kernel/kern.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define GS_CENTRE (2048 << 4)          /* the GS's coordinate space is 4096 pixels wide; the frame is centred in it */
#define GIF_REGLIST 1
#define REG_XYZ2 5
#define REG_XYZ3 0xD

static s32 sHiding;        /* the stage in progress is one the freecam's pose hides: its 2D packets draw nothing */
static s32 sHideThis;      /* the packet Pal_HudPacket saw is to be hidden once it is queued (Pal_HudQueued) */
static u32 sHidden, sUnparsed;   /* packets hidden, and packets of a shape the hide can't read (left as they were): counts */
static s32 sMarked;        /* the packet to send is a 2D emitter's */
static s32 sPivot;         /* the pivot's x in the 640-wide coordinates the emitters take, when sPivoted */
static s32 sPivoted;

void Pal_HudMark(void)
{
    sMarked = 1;
}

void Pal_HudHide(s32 on)
{
    sHiding = on;
}

void Pal_HudHideStats(u32 *hidden, u32 *unparsed)
{
    *hidden = sHidden;
    *unparsed = sUnparsed;
}

void Pal_HudPivot(s32 x)
{
    sPivot = x;
    sPivoted = 1;
}

/*
 * The HUD's corner placement (--hud-corners; widescreen level 2 only). The game marks its two HUD groups with
 * PC_HUD_CORNER(side) ... PC_HUD_CORNER_END() (include/pal.h): the clock, the gauges, the weapon box and the status line
 * on the left, the map and the item box on the right. A 2D packet that Pal_HudPacket shrank inside a pair (or for a text
 * run made inside one: the run macros) gets a label when it is queued: the guest address of its data (the quadword after
 * the DMA tag the queue links), its size, its side, the frame's width and a hash of the data's bytes. Where the DMA
 * emulation hands the data to the VIF and the pass (gfx_dma.c, DmaSinkL), a labelled packet whose bytes still hash to its
 * label is handed on as a copy with every vertex's x moved by an eighth of the frame's width (64 pixels of the 512 frame,
 * 80 of the 640) toward its side's edge; a vertex at or past a frame edge stays. The game's memory is never written, so
 * the option is the picture's alone: the game's state is the same with it on or off. A label lives until its slot or its address
 * is labelled again, and is good while the bytes hash the same (the game hands the same display list over again on
 * steps where it draws no new one). Other bytes at its address (a later frame's model, when the packets lie elsewhere) are
 * handed on as they are and in one piece with what surrounds them: the lookup passes such a label over. Nothing of it is state.
 */
#define CORNER_DEPTH 8
#define CORNER_LABELS 1024u
#define CORNER_MAP 65536u
#define CORNER_RUNS 4096u
#define CORNER_QWC 20
#define HUD_HIDE 3   /* a label's side: the packet is hidden in the copy handed on, whatever the option */

typedef struct {
    u32 at;      /* the guest address of the packet's data */
    u32 qwc;     /* the data's quadwords */
    u32 hash;    /* FNV-1a of the data's bytes */
    s32 side;    /* PAL_HUD_LEFT or PAL_HUD_RIGHT, or HUD_HIDE: a packet the freecam's pose hides (its vertices go to x = 0 in the copy handed on) */
    s32 width;   /* the frame's width it was drawn for */
    u32 sent;    /* times it was handed on moved */
} CornerLabel;

typedef struct {
    const void *run;
    s32 side;
} CornerRun;

static s32 sCornersOption KERN_HOSTBSS;   /* --hud-corners */
static s32 sCornersLogged KERN_HOSTBSS;
static s32 sCornerStack[CORNER_DEPTH] KERN_HOSTBSS;
static s32 sCornerDepth KERN_HOSTBSS;
static CornerRun sCornerRuns[CORNER_RUNS] KERN_HOSTBSS;
static s32 sCornerInRun KERN_HOSTBSS, sCornerRunSide KERN_HOSTBSS;
static s32 sCornerThis KERN_HOSTBSS, sCornerWidth KERN_HOSTBSS;   /* the side and frame width of the packet Pal_HudPacket shrank */
static CornerLabel sCornerLabels[CORNER_LABELS] KERN_HOSTBSS;
static u16 sCornerMap[CORNER_MAP] KERN_HOSTBSS;   /* (data address >> 4) -> label + 1 */
static u32 sCornerHead KERN_HOSTBSS;
static s32 sCornerNext KERN_HOSTBSS;   /* the label Pal_HudCornerNext found */


s32 Pal_HudCornersOption(s32 argc, char **argv, s32 i)
{
    const char *a = argv[i], *b = "--hud-corners";
    (void)argc;
    while (*a && *a == *b) {
        a++;
        b++;
    }
    if (*a || *b) {
        return 0;
    }
    sCornersOption = 1;
    return 1;
}

static u32 CornerHash(const u8 *p, u32 n)
{
    u32 h = 2166136261u, i;
    for (i = 0; i < n; i++) {
        h = (h ^ p[i]) * 16777619u;
    }
    return h;
}


/* The side in force: the current text run's while a run is drawn, else the innermost pair's. */
static s32 CornerSide(void)
{
    if (sCornerInRun) {
        return sCornerRunSide;
    }
    return sCornerDepth > 0 && sCornerDepth <= CORNER_DEPTH ? sCornerStack[sCornerDepth - 1] : PAL_HUD_NONE;
}

void Pal_HudCorner(s32 side)
{
    if (!sCornersLogged) {
        sCornersLogged = 1;
        if (sCornersOption) {
            Host_Log(Pal_WidescreenLevel() == 2 ? "hud corners: on, the HUD's groups at the screen's edges (in the picture only)"
                                                : "hud corners: widescreen is off, so the HUD stays as it is");
        }
    }
    if (sCornerDepth < CORNER_DEPTH) {
        sCornerStack[sCornerDepth] = side;
    }
    sCornerDepth++;
}

void Pal_HudCornerEnd(void)
{
    if (sCornerDepth > 0) {
        sCornerDepth--;
    }
}

void Pal_HudRunNew(const void *run)
{
    CornerRun *e = &sCornerRuns[((u32)(uintptr_t)run >> 4) & (CORNER_RUNS - 1)];
    s32 side = CornerSide();

    if (side != PAL_HUD_NONE) {
        e->run = run;
        e->side = side;
    } else if (e->run == run) {
        e->run = NULL;
    }
}

void Pal_HudRun(const void *run)
{
    const CornerRun *e = &sCornerRuns[((u32)(uintptr_t)run >> 4) & (CORNER_RUNS - 1)];

    sCornerInRun = 1;
    sCornerRunSide = e->run == run ? e->side : PAL_HUD_NONE;
}

void Pal_HudRunEnd(void)
{
    sCornerInRun = 0;
}

void Pal_HudPivotEnd(void)
{
    sPivoted = 0;
}

static s32 Shrink(s32 x16, s32 centre)
{
    return centre + ((x16 - centre) * 3) / 4;
}

/* The packet's vertex registers: the GIF tag at +16 (NLOOP, 15 bits; FLG, bits 58-59; NREG, bits 60-63) and the register
 * list at +24, the data from +32 with one 64-bit word for each register. Returns how many XYZ2/XYZ3 words (their addresses
 * in xyz), or -1 for a packet of another shape (not one register list of one loop). */
static s32 VertsAt(u32 *g, u32 *xyz[16])   /* g: the GIF tag */
{
    s32 nreg, i, count = 0;

    if ((g[0] & 0x7FFF) != 1 || ((g[1] >> 26) & 3) != GIF_REGLIST) {
        return -1;
    }
    nreg = (s32)(g[1] >> 28);
    if (nreg == 0) {
        nreg = 16;
    }
    for (i = 0; i < nreg; i++) {
        u32 reg = (g[2 + (i >> 3)] >> ((i & 7) * 4)) & 0xF;
        if (reg == REG_XYZ2 || reg == REG_XYZ3) {
            xyz[count++] = &g[4 + i * 2];
        }
    }
    return count;
}

static s32 Verts(u32 *packet, u32 *xyz[16])
{
    return VertsAt(packet + 4, xyz);
}


/* A label for the packet just queued (Pal_HudQueued), when Pal_HudPacket shrank it inside a corner pair. */
static void CornerLabelMake(u32 *queued, s32 qwc)
{
    u32 *xyz[16];
    u32 idx, at = ((u32)(uintptr_t)queued & 0x0FFFFFFFu) + 16, skip = 16;
    CornerLabel *l;

    if (qwc < 2 || qwc > CORNER_QWC || Verts(queued, xyz) <= 0) {
        return;
    }
    idx = sCornerHead++ & (CORNER_LABELS - 1);
    l = &sCornerLabels[idx];
    /* An older label whose data overlaps this packet's is dropped: its bytes are this packet's now, and the lookup, which takes
     * the lowest-addressed label in a transfer and hands its span on whole, would take the older one first and pass over this
     * label's start (the game's packet buffers are reused every other frame, the packets at other offsets). */
    {
        u32 a = at >= (CORNER_QWC - 1) * 16 ? at - (CORNER_QWC - 1) * 16 : 0;
        const u32 end = at + ((u32)qwc - 1) * 16;
        for (; a < end; a += 16) {
            u16 *m = &sCornerMap[(a >> 4) & (CORNER_MAP - 1)];
            CornerLabel *o = *m ? &sCornerLabels[*m - 1] : NULL;
            if (o && o->qwc && o->at == a && a + o->qwc * 16 > at) {
                o->qwc = 0;
                *m = 0;
            }
        }
    }
    l->at = at;
    l->qwc = (u32)qwc - 1;
    l->hash = CornerHash((const u8 *)queued + skip, (u32)qwc * 16 - skip);
    l->side = sCornerThis;
    l->width = sCornerWidth;
    l->sent = 0;
    sCornerMap[(at >> 4) & (CORNER_MAP - 1)] = (u16)(idx + 1);
}

/* A packet queued to be shown: the hide label an earlier packet left at its place is dropped. The game builds the HUD's packets at the
 * same places again, often with the same bytes, and the label would go on hiding them after the hide's end. Only that place: a hide
 * label at another one meets other bytes, and the labels of a frame already queued stay, so that it is drawn hidden. */
static void CornerHideDrop(const u32 *queued)
{
    const u32 at = ((u32)(uintptr_t)queued & 0x0FFFFFFFu) + 16;
    u16 *m = &sCornerMap[(at >> 4) & (CORNER_MAP - 1)];

    if (!sCornerHead) {
        return;   /* no label was ever made */
    }
    if (*m && sCornerLabels[*m - 1].at == at && sCornerLabels[*m - 1].side == HUD_HIDE) {
        sCornerLabels[*m - 1].qwc = 0;
        *m = 0;
    }
}

/* Whether label idx is good for the bytes at p, its address, of which the transfer holds room quadwords: the label's data is whole in the
 * transfer, and the bytes are still the ones it was made for. */
static s32 CornerGood(u32 idx, const u8 *p, u32 room)
{
    const CornerLabel *l = &sCornerLabels[idx];
    u32 skip = 0;

    if (l->qwc > room) {
        return 0;
    }
    if (CornerHash(p - skip, l->qwc * 16 + skip) != l->hash) {
        return 0;
    }
    return 1;
}

/* For the DMA emulation (gfx_dma.c): the lowest-addressed good label whose data starts in [from, end) (mem: the bytes at from); its data's
 * address and size. A label that is not good is passed over: a transfer cut at its edges would cut what lies there now, and the second pass
 * (gfx_pass.c, FindMatrix) looks for a draw's matrix in one piece: a model cut in its first quadwords was left at the step's own place in an
 * in-between frame, and a gap opened between it and the ground beside it. */
s32 Pal_HudCornerNext(const void *mem, u32 from, u32 end, u32 *at, u32 *qwc)
{
    u32 a;

    if (!sCornerHead) {
        return 0;   /* no label was ever made: the option is off, or the HUD was never drawn in widescreen */
    }
    for (a = from; a < end; a += 16) {
        u32 k = sCornerMap[(a >> 4) & (CORNER_MAP - 1)];
        if (k && sCornerLabels[k - 1].at == a) {
            if (!CornerGood(k - 1, (const u8 *)mem + (a - from), (end - a) / 16)) {
                    continue;
            }
            *at = a;
            *qwc = sCornerLabels[k - 1].qwc;
            sCornerNext = (s32)k - 1;
            return 1;
        }
    }
    return 0;
}

/* The same for the labels of the freecam's hide alone (inside an anchored element's span the corner labels stay, the hide labels do not). */
s32 Pal_HudHideNext(const void *mem, u32 from, u32 end, u32 *at, u32 *qwc)
{
    u32 a;

    if (!sCornerHead) {
        return 0;
    }
    for (a = from; a < end; a += 16) {
        u32 k = sCornerMap[(a >> 4) & (CORNER_MAP - 1)];
        if (k && sCornerLabels[k - 1].at == a && sCornerLabels[k - 1].side == HUD_HIDE && CornerGood(k - 1, (const u8 *)mem + (a - from), (end - a) / 16)) {
            *at = a;
            *qwc = sCornerLabels[k - 1].qwc;
            sCornerNext = (s32)k - 1;
            return 1;
        }
    }
    return 0;
}

/* The data of the label Pal_HudCornerNext found (n quadwords at p, in the game's memory), as a moved copy in buf. */
const void *Pal_HudCornerMove(const void *p, u32 n, void *buf)
{
    CornerLabel *l = &sCornerLabels[sCornerNext];
    u32 *xyz[16], *g;
    s32 i, count, dx, left, right;

    g = (u32 *)buf;
    memcpy(buf, p, n * 16);
    if (l->side == HUD_HIDE) {
        /* the hide: every vertex to x = 0 in the copy (outside the scissor); the game's memory is as the emitter built it */
        count = VertsAt(g, xyz);
        for (i = 0; i < count; i++) {
            *xyz[i] &= 0xFFFF0000u;
        }
        l->sent++;
        return g;
    }
    dx = (l->side == PAL_HUD_LEFT ? -2 : 2) * l->width;   /* an eighth of the frame's width, in 12.4 */
    left = GS_CENTRE - (l->width / 2 << 4);
    right = GS_CENTRE + (l->width / 2 << 4);
    count = VertsAt(g, xyz);
    for (i = 0; i < count; i++) {
        s32 x = (s32)(*xyz[i] & 0xFFFF);
        if (x <= left || x >= right) {
            continue;   /* at or past a frame edge: stays */
        }
        *xyz[i] = (*xyz[i] & 0xFFFF0000u) | ((u32)(x + dx) & 0xFFFFu);
    }
    l->sent++;
    return g;
}

/* The packet as it was queued (the copy the DMA chain holds, or the glyph's own place in the font's buffer), after
 * Pal_HudPacket: when the stage is hidden, all its vertices go to x = 0, which is outside the scissor (the frame is drawn
 * about x = 2048), so a sprite, a triangle and a line each cover no pixel. The packet is built, queued and sent as the game
 * has it: its place in the buffers, the queue's words and the emitter's scratchpad are the same. */

void Pal_HudQueued(u32 *queued, s32 qwc)
{
    s32 i, count;
    u32 *xyz[16];

    if (sCornerThis) {
        CornerLabelMake(queued, qwc);
        sCornerThis = 0;
    }
    if (!sHideThis) {
        CornerHideDrop(queued);
        return;
    }
    sHideThis = 0;
    count = Verts(queued, xyz);
    if (count < 0) {
        sUnparsed++;
        return;
    }
    if (count > 0) {
        /* The hide is made in the copy that goes to the GS, not in the game's memory (the packet's bytes there stay as the emitter
         * built them, as with the freecam off): a label (side HUD_HIDE) that the DMA emulation looks up. A packet too long for a label,
         * or the control (MH2_HUD_CORNER_CTL=1), is written in place as before. */
        if (qwc >= 2 && qwc <= CORNER_QWC) {
            sCornerThis = HUD_HIDE;
            sCornerWidth = 0;
            CornerLabelMake(queued, qwc);
            sCornerThis = 0;
        } else {
            for (i = 0; i < count; i++) {
                *xyz[i] &= 0xFFFF0000u;
            }
        }
    }
    sHidden++;
}

void Pal_HudPacket(u32 *packet, s32 frameWidth)
{
    s32 marked = sMarked;
    s32 i, count;
    s32 first = 0, last = 0;
    s32 left, right, centre;
    u32 *xyz[16];

    sMarked = 0;
    sCornerThis = PAL_HUD_NONE;
    sHideThis = marked && sHiding;
    /* A hidden packet is shrunk like a shown one, so that the game's memory holds the same bytes with the hide as without it; the
     * hide acts only on the copy that is handed on (Pal_HudQueued's label, Pal_HudCornerMove's copy at x = 0). */
    if (!marked || Pal_WidescreenLevel() < 2 || frameWidth < 64 || frameWidth > 1024) {
        return;
    }
    count = Verts(packet, xyz);
    for (i = 0; i < count; i++) {
        s32 x = (s32)(*xyz[i] & 0xFFFF);
        if (i == 0 || x < first) {
            first = x;
        }
        if (i == 0 || x > last) {
            last = x;
        }
    }
    left = GS_CENTRE - (frameWidth / 2 << 4);
    right = GS_CENTRE + (frameWidth / 2 << 4);
    if (count == 0 || (first <= left && last >= right)) {
        return;
    }
    centre = sPivoted ? left + (sPivot * frameWidth) / 40 : GS_CENTRE;
    for (i = 0; i < count; i++) {
        s32 vx = (s32)(*xyz[i] & 0xFFFF);
        s32 x = (!sPivoted && (vx <= left || vx >= right)) ? vx : Shrink(vx, centre);
        *xyz[i] = (*xyz[i] & 0xFFFF0000u) | ((u32)x & 0xFFFFu);
    }
    if (sCornersOption && !sPivoted && !sHideThis) {   /* a hidden packet gets its hide label alone, never a corner label */
        s32 side = CornerSide();
        if (side == PAL_HUD_LEFT || side == PAL_HUD_RIGHT) {
            sCornerThis = side;   /* labelled when it is queued */
            sCornerWidth = frameWidth;
        }
    }
}
