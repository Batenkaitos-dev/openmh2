/* mh2hw_twin.c: a CPU twin of the GS stream's renderer, a stand-in for the renderer library (development builds on Linux only; never shipped).
 * Built as a library of its own (mh2gs_twin.so) which a development copy of the host loads in the place of mh2gs.so: it takes the ring's records the
 * way mh2gs does, draws what it supports into plain arrays, and makes the pictures the host hashes with its own --gs-hash code. It is the rule book
 * and the test bed of the exact path: where the library's pictures must be matched bit for bit, the rules here are the library's.
 *
 * Licence: GNU LGPL, version 3 or (at your option) any later version. The file follows the code of paraLLEl-GS (Copyright (c) 2023 Hans-Kristian
 * Arntzen, LGPL-3.0-or-later; the port's copy is tools/deps/src/parallel-gs), whose formulas the pictures depend on, so it is distributed under
 * the same licence as that library. The rest of the port is CC0 1.0.
 *
 * Each rule names its source:
 *   [GS]   the GS's public behaviour (register layouts, GIF formats, CSM1 palettes, tests, the blend equation)
 *   [PGS]  paraLLEl-GS's own formula, read in tools/deps/src/parallel-gs/gs: gs_renderer.cpp (the reciprocal table, the scan-out's anti-blur case),
 *          gs_interface.cpp (the transfers, the sprite push, the joined pairs), shaders/triangle_setup.comp and shaders/intersect.h (the vertex order,
 *          the plane equations and their error term, the snap), shaders/ubershader.comp (texel coordinates and their snap, the tests, the blend's
 *          rounding, the depth), shaders/math_utils.h (the fixed reciprocal), shaders/blit_circuit.frag (the stretch from 512 to 640 columns)
 *   [CARD] decided by the graphics card under paraLLEl-GS (the sampler's linear filter, the scan-out's blit): modelled here with switches
 *          (TWIN_SCAN, TWIN_BIL), to be fitted against the library's pictures with the probe's tables
 *   [OWN]  this file's own choice where neither was read
 *
 * Environment: TWIN_LOG=FILE (a census line a VSync), TWIN_3D=1 (draw path 1 too; default: count only),
 * TWIN_SCAN=WR (W weight mode: 0 rounds, 1 floors; R rounding 0..5), TWIN_BIL=0..3, TWIN_CTL=n (a control: one rule
 * changed on purpose: 1 palette index order, 2 no half-texel snap, 3 blend rounds up, 4 scan-out nearest, 5 every picture marked,
 * 6 a 16-bit palette's colours are not widened to 8 bits as [PGS] widens them, 7 an upload of 16-bit pixels takes each pixel's bytes the other way round,
 * 13 the memory's block mask is the 4 MB one whatever vram_mb says, 14 the blit's table is read with its two texels swapped,
 * 8 two triangles that [PGS] joins are drawn one by one, 9 S, T and Q are not chopped as [PGS] chops them, 10 a line's parallelogram has no fold offsets, 16 a line's pixels are cut by the vertex box alone, not by the setup's box as well).
 * TWIN_BLIT=DIR (the card's blit table, DIR/blit.bin: the probe's, 5 phases of x % 5 times 256 left texels times 256 right texels, a 16-bit result each,
 * read in place and never part of the repository): the scan-out takes each channel from that table in place of TWIN_SCAN's arithmetic [CARD].
 * The reciprocal table (rcp_tab.inc) is made at build time from paraLLEl-GS's own source.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "mh2gs.h"
#include "mh2gs_framehash.h"

typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t s32; typedef int64_t s64;

#define FBW 512
#define FBH 448
#define TEXBLOCK0 10752u            /* first block of the texture area (base game): frames and depth lie below */
static u32 *vram;                   /* the GS local memory (vram_mb MB, 4 by default), as 32-bit words; block = 64 words */
static u32 vmask = 0x3FFF;          /* the block pointer's mask: the memory's blocks - 1 (set at init from vram_mb) */
static u32 fbuf[2][FBW * 512];      /* the two frames (FBP 0 and 0x70) */
static u32 zbuf[FBW * 512];         /* the depth buffer (ZBP 0xE0), 32-bit */
static u64 reg[0x80];
static u64 privr[0x40], privhi[0x40];
static FILE *lg;
static int opt_3d, opt_scan_w, opt_scan_r, opt_bil, opt_ctl, opt_fma, opt_adj;
static void pend_draw(void);   /* the held candidate of a joined pair (below) */
/* [PGS] its reciprocal of the area: a table of 256 bytes and two Newton steps in integers, so that every card gives
 * the same float (gs/shaders/math_utils.h, rcp_fixed; the table is gs_renderer.cpp's rcp_tab, taken at build time
 * into rcp_tab.inc and not kept in this file). */
static const u8 rcp_tab[256] = {
#include "rcp_tab.inc"
};
static inline u32 umulhi(u32 a, u32 b) { return (u32)(((u64)a * b) >> 32); }
static float rcp_fixed(u32 b)
{
    int lzb = __builtin_clz(b);
    u32 nb = b << lzb;
    u32 idx = (nb >> 23) & 0xFF;
    u32 rcp = rcp_tab[idx] | 0x100u;
    u32 f = (rcp * rcp) << 14;
    u32 p = umulhi(f, nb);
    rcp = (rcp << 23) - p;
    rcp = rcp << 1;
    p = umulhi(rcp, nb);
    rcp = umulhi(rcp, (u32)(0u - p));
    rcp = (rcp + 64u) >> 7;
    rcp -= 1u << 23;
    rcp += (u32)(127 - 32 + lzb) << 23;
    float r; memcpy(&r, &rcp, 4);
    return r;
}
static inline u32 fbits(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static inline float ufl(u32 u) { float f; memcpy(&f, &u, 4); return f; }
static inline float mad(float m1, float m2, float add) { if (opt_fma) return fmaf(m1, m2, add); volatile float t = m1 * m2; volatile float r = add + t; return r; }

/* ---- census ---------------------------------------------------------------------------------------------- */
typedef struct {
    u32 p1_kicks, p1_tris, p1_runs, p1_abe, p1_eq44, p1_as80, p1_va80, p1_clut80, p1_ate, p1_ztst_ge, p1_zmsk;
    double p1_area_on, p1_area_all, p1_area_as80, p2_area_on;
    u32 flat_spr, tex_spr_exact, tex_spr_filt, tri2d, tri2d_tex, lines, points, unsup;
    u32 p2_runs, ntex; u32 texkeys[256];
    u32 clears;
} FrameStat;
static FrameStat fst[2];
static u64 tot_unsup[16];
enum { U_PSM_UP, U_FRAME_UP, U_FBP, U_ZBP, U_FPSM, U_CPSM, U_TEXPSM, U_CLAMP, U_MXL, U_AA1, U_CTX2, U_DISP, U_PABE, U_DTHE, U_TFX, U_MISC };
static const char *unsup_name[16] = {"upload-psm", "upload-into-frame-nonzero", "fbp", "zbp", "frame-psm", "clut-psm", "tex-psm", "clamp-mode",
    "mip-levels", "aa1", "context-2", "display", "pabe", "dither", "tfx-highlight", "other"};
static void unsup(int k) { tot_unsup[k]++; }

/* ---- GS memory addressing ---------------------------------------------------------------------------------
 * [GS] the page and block order of the pixel formats (public: the block tables). Inside a block this file keeps
 * its own row order: enough while no data is read in another format than it was written in (the census of the game's streams:
 * none), and it does not copy the column tables. A renderer that must serve such reads needs the true order. */
static const u8 blk32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23}, {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}};
static const u8 blk4[8][4] = {{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15}, {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}};
static inline u32 *a32(u32 bp, u32 bw, u32 x, u32 y)
{
    u32 page = (x >> 6) + (y >> 5) * bw;
    u32 block = (bp + page * 32 + blk32[(y >> 3) & 3][(x >> 3) & 7]) & vmask;
    return &vram[block * 64 + (y & 7) * 8 + (x & 7)];
}
static inline u8 *a8(u32 bp, u32 bw, u32 x, u32 y)
{
    u32 page = (x >> 7) + (y >> 6) * (bw >> 1);
    u32 block = (bp + page * 32 + blk32[(y >> 4) & 3][(x >> 4) & 7]) & vmask;
    return (u8 *)vram + block * 256 + (y & 15) * 16 + (x & 15);
}
static inline u32 r4(u32 bp, u32 bw, u32 x, u32 y)
{
    u32 page = (x >> 7) + (y >> 7) * (bw >> 1);
    u32 block = (bp + page * 32 + blk4[(y >> 4) & 7][(x >> 5) & 3]) & vmask;
    u32 n = block * 512 + (y & 15) * 32 + (x & 31);
    return (((u8 *)vram)[n >> 1] >> ((n & 1) * 4)) & 15;
}
static inline void w4(u32 bp, u32 bw, u32 x, u32 y, u32 v)
{
    u32 page = (x >> 7) + (y >> 7) * (bw >> 1);
    u32 block = (bp + page * 32 + blk4[(y >> 4) & 7][(x >> 5) & 3]) & vmask;
    u32 n = block * 512 + (y & 15) * 32 + (x & 31);
    u8 *p = (u8 *)vram + (n >> 1);
    *p = (n & 1) ? ((*p & 0x0F) | (v << 4)) : ((*p & 0xF0) | (v & 15));
}

/* PSMCT16 and PSMCT16S [GS][PGS]: pages of 64 x 64 halfwords, blocks of 16 x 8 (shaders/swizzle_utils.h: the block order of PSMCT16 is the 4-bit
 * table's, that of PSMCT16S has its own: y0, x0, y2, y1, x1 from the low bit up); inside a block this file keeps its own row order, as a32 does. */
static inline uint16_t *a16(u32 bp, u32 bw, u32 x, u32 y, int shifted)
{
    u32 page = (x >> 6) + (y >> 6) * bw, bx = (x >> 4) & 3, by = (y >> 3) & 7, blk;
    if (shifted) blk = (by & 1) | ((bx & 1) << 1) | (by & 4) | ((by & 2) << 2) | ((bx & 2) << 3);
    else blk = blk4[by][bx];
    u32 block = (bp + page * 32 + blk) & vmask;
    return (uint16_t *)vram + block * 128 + (y & 7) * 16 + (x & 15);
}

/* ---- transfers (BITBLTBUF, TRXPOS, TRXREG, TRXDIR, IMAGE data) [GS] -------------------------------------- */
static struct { int active, dir; u32 bp, bw, psm, x0, y0, w, h, x, y; u32 part; int partn; int nonzero; int frame; } xf;
static void xfer_start(void)
{
    u64 bb = reg[0x50], pos = reg[0x51], rr = reg[0x52];
    xf.dir = (int)(reg[0x53] & 3);
    xf.w = (u32)(rr & 0xFFF); xf.h = (u32)((rr >> 32) & 0xFFF);
    xf.partn = 0; xf.part = 0; xf.nonzero = 0;
    if (xf.dir == 0) {
        xf.bp = (u32)((bb >> 32) & 0xFFFF);   /* [PGS] gs_registers.hpp: DBP and SBP are 16 bits (a block at 16384 or more) */ xf.bw = (u32)((bb >> 48) & 0x3F); xf.psm = (u32)((bb >> 56) & 0x3F);
        xf.x0 = (u32)((pos >> 32) & 0x7FF); xf.y0 = (u32)((pos >> 48) & 0x7FF);
        xf.frame = xf.bp < TEXBLOCK0;
    } else {
        xf.bp = (u32)(bb & 0xFFFF); xf.bw = (u32)((bb >> 16) & 0x3F); xf.psm = (u32)((bb >> 24) & 0x3F);
        xf.x0 = (u32)(pos & 0x7FF); xf.y0 = (u32)((pos >> 16) & 0x7FF);
    }
    xf.x = 0; xf.y = 0;
    xf.active = xf.dir <= 1 && xf.w && xf.h;
}
static void xfer_pixel(u32 v)
{
    if (xf.y >= xf.h) return;
    u32 x = xf.x0 + xf.x, y = xf.y0 + xf.y;
    if (xf.frame) { if (v) xf.nonzero = 1; }
    else switch (xf.psm) {
    case 0x00: *a32(xf.bp, xf.bw, x, y) = v; break;
    case 0x01: { u32 *p = a32(xf.bp, xf.bw, x, y); *p = (*p & 0xFF000000u) | (v & 0xFFFFFF); break; }
    case 0x02: case 0x0A: *a16(xf.bp, xf.bw, x, y, xf.psm == 0x0A) = (uint16_t)v; break;   /* [GS] PSMCT16 and PSMCT16S: a pixel is a little-endian halfword */
    case 0x13: *a8(xf.bp, xf.bw, x, y) = (u8)v; break;
    case 0x14: w4(xf.bp, xf.bw, x, y, v); break;
    default: break;
    }
    if (++xf.x >= xf.w) { xf.x = 0; xf.y++; }
}
static void xfer_data(const u8 *d, size_t n)
{
    if (!xf.active || xf.dir != 0) return;
    if (xf.psm != 0 && xf.psm != 1 && xf.psm != 2 && xf.psm != 0x0A && xf.psm != 0x13 && xf.psm != 0x14 && !xf.frame) { unsup(U_PSM_UP); xf.active = 0; return; }
    for (size_t i = 0; i < n; i++) {
        u32 b = d[i];
        if (xf.frame) { if (b) xf.nonzero = 1; continue; }
        switch (xf.psm) {
        case 0x13: xfer_pixel(b); break;
        case 0x14: xfer_pixel(b & 15); xfer_pixel(b >> 4); break;
        case 0x02: case 0x0A: xf.part |= b << (8 * (opt_ctl == 7 ? 1 - xf.partn : xf.partn)); if (++xf.partn == 2) { xfer_pixel(xf.part); xf.part = 0; xf.partn = 0; } break;
        case 0x01: xf.part |= b << (8 * xf.partn); if (++xf.partn == 3) { xfer_pixel(xf.part); xf.part = 0; xf.partn = 0; } break;
        default:   xf.part |= b << (8 * xf.partn); if (++xf.partn == 4) { xfer_pixel(xf.part); xf.part = 0; xf.partn = 0; } break;
        }
    }
    if (xf.frame) {
        /* the census of the game's streams (MH2_GSCENSUS): the only uploads below the texture area are the boot's clear of all memory (zeros). */
        if (xf.nonzero) unsup(U_FRAME_UP);
        else { memset(fbuf, 0, sizeof(fbuf)); memset(zbuf, 0, sizeof(zbuf)); }
    }
}

/* ---- palettes [GS]: CSM1, 32-bit or 16-bit entries; an 8-bit index's bits 3 and 4 are swapped in the 16 x 16 layout -- */
static u32 clut[256]; static int clut_a80;
static void clut_load(u64 tex0, int ctx)
{
    pend_draw();   /* a held triangle takes the palette it was kicked with */
    /* [PGS] gs_registers.hpp tex_cbp: CBP's high bits ride in TEX1 (bits 52 to 55) */
    u32 psm = (u32)((tex0 >> 20) & 0x3F), cbp = (u32)((tex0 >> 37) & 0x3FFF) | ((u32)((reg[0x14 + ctx] >> 52) & 15) << 14), cpsm = (u32)((tex0 >> 51) & 15);
    u32 csm = (u32)((tex0 >> 55) & 1), csa = (u32)((tex0 >> 56) & 31), cld = (u32)((tex0 >> 61) & 7);
    if (psm != 0x13 && psm != 0x14) return;
    if (!cld) return;
    int pal16 = cpsm == 2 || cpsm == 10;
    if ((cpsm != 0 && !pal16) || csm != 0) { static int once; if (lg && once++ < 3) fprintf(lg, "CLUT tex0 %llx cpsm %u csm %u psm %x vs %llu\n", (unsigned long long)tex0, cpsm, csm, psm, (unsigned long long)0); unsup(U_CPSM); return; }
    int n = psm == 0x13 ? 256 : 16, a80 = 1;
    for (int i = 0; i < n; i++) {
        u32 pos = (csa * 16 + (u32)i) & 255;
        if (pal16 && psm == 0x14) pos = (u32)i;          /* [PGS] clut_write.comp: a 4-bit palette is read from entry 0 and kept at CSA * 16 */
        u32 p = (pos & 0xE7) | ((pos & 8) << 1) | ((pos & 16) >> 1);
        if (opt_ctl == 1) p = pos;                       /* control 1: the palette's index order not swapped */
        if (pal16) {
            /* [PGS] shaders/utils.h rgba16_to_rgba32: the colours widened by 3 bits, the alpha from the entry's top bit (TA0 or TA1), AEM: an entry of 0 is clear */
            u32 v = *a16(cbp, 1, p & 15, p >> 4, cpsm == 10), sh = opt_ctl == 6 ? 2 : 3;
            u64 texa = reg[0x3B];
            u32 al = ((texa >> 15) & 1) && v == 0 ? 0 : (v >> 15) ? (u32)((texa >> 32) & 255) : (u32)(texa & 255);
            clut[i] = ((v & 31) << sh) | (((v >> 5) & 31) << sh << 8) | (((v >> 10) & 31) << sh << 16) | (al << 24);
        } else
            clut[i] = *a32(cbp, 1, p & 15, p >> 4);
        if ((clut[i] >> 24) != 0x80) a80 = 0;
    }
    clut_a80 = a80;
}

/* ---- the draw state, taken from the registers at a kick [GS] ---------------------------------------------- */
typedef struct { s32 x, y; u32 z; u32 rgba; float s, t, q; u32 u, v; u32 fog; } Vtx;
typedef struct {
    u32 *fb; int fbi; u32 fbmsk; int sx0, sy0, sx1, sy1;
    int tme, fge, abe, iip, fst, tfx, tcc, lin; u32 tbp, tbw, tpsm, tw, th;
    int ate, atst, aref, afail, date, datm, zte, ztst, zmsk;
    int ba, bb, bc, bd, fix, colclamp, fba; u32 fogcol;
    int ok;
} DS;
static DS ds; static u64 ds_key[8]; static int path_now;
static void ds_build(u32 prim)
{
    int c = (prim >> 9) & 1;
    if (c) unsup(U_CTX2);
    u64 frame = reg[0x4C + c], zb = reg[0x4E + c], test = reg[0x47 + c], alpha = reg[0x42 + c], tex0 = reg[0x06 + c], tex1 = reg[0x14 + c];
    u64 sc = reg[0x40 + c], clamp = reg[0x08 + c];
    memset(&ds, 0, sizeof(ds));
    ds.ok = 1;
    u32 fbp = (u32)(frame & 0x1FF);
    if (fbp == 0) ds.fbi = 0; else if (fbp == 0x70) ds.fbi = 1; else { unsup(U_FBP); ds.ok = 0; }
    ds.fb = fbuf[ds.fbi];
    if (((frame >> 24) & 0x3F) != 0 || ((frame >> 16) & 0x3F) != 8) { unsup(U_FPSM); ds.ok = 0; }
    ds.fbmsk = (u32)(frame >> 32);
    if ((zb & 0x1FF) != 0xE0 || ((zb >> 24) & 15) != 0) { unsup(U_ZBP); }
    ds.zmsk = (int)((zb >> 32) & 1);
    ds.sx0 = (int)(sc & 0x7FF); ds.sx1 = (int)((sc >> 16) & 0x7FF); ds.sy0 = (int)((sc >> 32) & 0x7FF); ds.sy1 = (int)((sc >> 48) & 0x7FF);
    if (ds.sx1 > FBW - 1) ds.sx1 = FBW - 1;
    if (ds.sy1 > FBH - 1) ds.sy1 = FBH - 1;
    ds.iip = (prim >> 3) & 1; ds.tme = (prim >> 4) & 1; ds.fge = (prim >> 5) & 1; ds.abe = (prim >> 6) & 1; ds.fst = (prim >> 8) & 1;
    if (prim & 0x80) unsup(U_AA1);
    ds.tbp = (u32)(tex0 & 0x3FFF) | ((u32)((tex1 >> 48) & 15) << 14);   /* [PGS] tex_tbp0: the bank in TEX1 */ ds.tbw = (u32)((tex0 >> 14) & 0x3F); ds.tpsm = (u32)((tex0 >> 20) & 0x3F);
    ds.tw = 1u << ((tex0 >> 26) & 15); ds.th = 1u << ((tex0 >> 30) & 15);
    ds.tcc = (int)((tex0 >> 34) & 1); ds.tfx = (int)((tex0 >> 35) & 3);
    ds.lin = (int)((tex1 >> 5) & 1);
    if (ds.tme) {
        if (ds.tpsm != 0x13 && ds.tpsm != 0x14 && ds.tpsm != 0 && ds.tpsm != 1) unsup(U_TEXPSM);
        if (clamp & 0xF) unsup(U_CLAMP);
        if ((tex1 >> 2) & 7) unsup(U_MXL);
        if (ds.tfx >= 2) unsup(U_TFX);
    }
    ds.ate = (int)(test & 1); ds.atst = (int)((test >> 1) & 7); ds.aref = (int)((test >> 4) & 0xFF); ds.afail = (int)((test >> 12) & 3);
    ds.date = (int)((test >> 14) & 1); ds.datm = (int)((test >> 15) & 1); ds.zte = (int)((test >> 16) & 1); ds.ztst = (int)((test >> 17) & 3);
    ds.ba = (int)(alpha & 3); ds.bb = (int)((alpha >> 2) & 3); ds.bc = (int)((alpha >> 4) & 3); ds.bd = (int)((alpha >> 6) & 3); ds.fix = (int)((alpha >> 32) & 0xFF);
    ds.colclamp = (int)(reg[0x46] & 1); ds.fba = (int)(reg[0x4A + c] & 1); ds.fogcol = (u32)(reg[0x3D] & 0xFFFFFF);
    if (reg[0x49] & 1) unsup(U_PABE);
    if (reg[0x45] & 1) unsup(U_DTHE);
}

/* ---- the texel and the sampler --------------------------------------------------------------------------- */
static inline u32 texel(int x, int y)
{
    u32 tx = (u32)x & (ds.tw - 1), ty = (u32)y & (ds.th - 1);   /* [GS] repeat on both axes (the census: always) */
    switch (ds.tpsm) {
    case 0x13: return clut[*a8(ds.tbp, ds.tbw, tx, ty)];
    case 0x14: return clut[r4(ds.tbp, ds.tbw, tx, ty)];
    case 0x00: return *a32(ds.tbp, ds.tbw, tx, ty);
    default:   return (*a32(ds.tbp, ds.tbw, tx, ty) & 0xFFFFFF) | ((u32)(reg[0x3B] & 0xFF) << 24);
    }
}
/* U16, V16: the coordinate in sixteenths of a texel after [PGS]'s snap, floor(uv * 16 + 1/64).
 * Nearest: [PGS] hands (U16 + 1/64) / 16 to the card's nearest sampler: the texel is U16 >> 4.
 * Linear: [PGS] hands the same to the card's linear sampler: base (U16 - 8) >> 4, weights ((U16 - 8) & 15) / 16
 * (+ 1/1024, below an 8-bit weight's step), then roundEven(255 * result). [CARD] the filter's own rounding:
 * TWIN_BIL 0 float (N / 65280 as a float, times 255, round to even), 1 half up, 2 half even, 3 down. */
static inline int bil_round(u32 n)
{
    switch (opt_bil) {
    case 1: return (int)((n + 128) >> 8);
    case 2: { u32 q = n >> 8, r = n & 255; return (int)(r > 128 ? q + 1 : r < 128 ? q : q + (q & 1)); }
    case 3: return (int)(n >> 8);
    default: { volatile float f = (float)n / 65280.0f; volatile float g = 255.0f * f; return (int)rintf(g); }
    }
}
static inline void sample(s32 U16, s32 V16, int lin, int *c)
{
    if (!lin) {
        u32 t = texel(U16 >> 4, V16 >> 4);
        c[0] = t & 255; c[1] = (t >> 8) & 255; c[2] = (t >> 16) & 255; c[3] = t >> 24;
        return;
    }
    s32 ub = U16 - 8, vb = V16 - 8;
    int x0 = ub >> 4, y0 = vb >> 4; u32 fx = (u32)ub & 15, fy = (u32)vb & 15;
    if (!fx && !fy) {
        u32 t = texel(x0, y0);
        c[0] = t & 255; c[1] = (t >> 8) & 255; c[2] = (t >> 16) & 255; c[3] = t >> 24;
        return;
    }
    u32 t00 = texel(x0, y0), t10 = texel(x0 + 1, y0), t01 = texel(x0, y0 + 1), t11 = texel(x0 + 1, y0 + 1);
    u32 w00 = (16 - fx) * (16 - fy), w10 = fx * (16 - fy), w01 = (16 - fx) * fy, w11 = fx * fy;
    for (int k = 0; k < 4; k++) {
        u32 n = ((t00 >> (8 * k)) & 255) * w00 + ((t10 >> (8 * k)) & 255) * w10 + ((t01 >> (8 * k)) & 255) * w01 + ((t11 >> (8 * k)) & 255) * w11;
        c[k] = bil_round(n);
    }
}

/* ---- one pixel: texture function, fog, tests, blend, masks ------------------------------------------------
 * [GS] the order and the equations; [PGS] agrees in integers: modulate floor(a * b / 128) clamped, the blend
 * floor((A - B) * C / 128) + D, and the fog's rounding, which is [PGS]'s own: + 0.5 before the floor. */
static inline int clampi(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static u64 a3[5];   /* census of the 3D's blended pixels (TWIN_3D=1): all, source alpha 0x80, 0, killed by the alpha test, depth test failed */
static inline void pixel(int X, int Y, u32 z, const int *vc, const int *tc, int F)
{
    u32 *fp = &ds.fb[Y * FBW + X], *zp = &zbuf[Y * FBW + X];
    if (ds.zte) {
        if (ds.ztst == 0) return;
        if (ds.ztst == 2 && !(z >= *zp)) { if (path_now == 1) a3[4]++; return; }
        if (ds.ztst == 3 && !(z > *zp)) return;
    }
    int r = vc[0], g = vc[1], b = vc[2], a = vc[3];
    if (tc) {
        if (ds.tfx == 0) {
            r = clampi((r * tc[0]) >> 7); g = clampi((g * tc[1]) >> 7); b = clampi((b * tc[2]) >> 7);
            if (ds.tcc) a = clampi((a * tc[3]) >> 7);
        } else if (ds.tfx == 1) {
            r = tc[0]; g = tc[1]; b = tc[2];
            if (ds.tcc) a = tc[3];
        } else {
            r = clampi(((r * tc[0]) >> 7) + a); g = clampi(((g * tc[1]) >> 7) + a); b = clampi(((b * tc[2]) >> 7) + a);
            if (ds.tcc) a = ds.tfx == 2 ? clampi(a + tc[3]) : tc[3];
        }
    }
    if (ds.fge) {
        int fr = ds.fogcol & 255, fg = (ds.fogcol >> 8) & 255, fb = (ds.fogcol >> 16) & 255;
        r = (r * F + fr * (256 - F) + 128) >> 8; g = (g * F + fg * (256 - F) + 128) >> 8; b = (b * F + fb * (256 - F) + 128) >> 8;
    }
    int wfb = 1, wz = 1, wa = 1;
    if (ds.ate) {
        int pass;
        switch (ds.atst) {
        case 0: pass = 0; break; case 1: pass = 1; break; case 2: pass = a < ds.aref; break; case 3: pass = a <= ds.aref; break;
        case 4: pass = a == ds.aref; break; case 5: pass = a >= ds.aref; break; case 6: pass = a > ds.aref; break; default: pass = a != ds.aref; break;
        }
        if (!pass) switch (ds.afail) {
            case 0: if (path_now == 1) a3[3]++; return;
            case 1: wz = 0; break;
            case 2: wfb = 0; wa = 0; break;
            default: wa = 0; wz = 0; break;
        }
    }
    u32 d = *fp;
    int dr = d & 255, dg = (d >> 8) & 255, db = (d >> 16) & 255, da = d >> 24;
    if (ds.date && ((da >> 7) != ds.datm)) return;
    if (path_now == 1 && ds.abe && ds.bc == 0) { a3[0]++; if (a == 0x80) a3[1]++; else if (a == 0) a3[2]++; }
    if (ds.abe) {
        int C = ds.bc == 0 ? a : ds.bc == 1 ? da : ds.fix;
        int A3[3], B3[3], D3[3], S[3] = {r, g, b}, Dd[3] = {dr, dg, db};
        for (int k = 0; k < 3; k++) {
            A3[k] = ds.ba == 0 ? S[k] : ds.ba == 1 ? Dd[k] : 0;
            B3[k] = ds.bb == 0 ? S[k] : ds.bb == 1 ? Dd[k] : 0;
            D3[k] = ds.bd == 0 ? S[k] : ds.bd == 1 ? Dd[k] : 0;
        }
        int rnd = opt_ctl == 3 ? 127 : 0;                 /* control 3: the blend rounds up instead of down */
        r = (((A3[0] - B3[0]) * C + rnd) >> 7) + D3[0]; g = (((A3[1] - B3[1]) * C + rnd) >> 7) + D3[1]; b = (((A3[2] - B3[2]) * C + rnd) >> 7) + D3[2];
    }
    if (!wa) a = da;
    if (!wfb) { r = dr; g = dg; b = db; }
    if (ds.colclamp) { r = clampi(r); g = clampi(g); b = clampi(b); a = clampi(a); }
    else { r &= 255; g &= 255; b &= 255; a &= 255; }
    u32 out = (u32)r | ((u32)g << 8) | ((u32)b << 16) | ((u32)a << 24);
    if (ds.fba && wa) out |= 0x80000000u;
    if (ds.fbmsk != 0xFFFFFFFFu && (wfb || wa))
        *fp = (out & ~ds.fbmsk) | (d & ds.fbmsk);
    if (wz && !ds.zmsk) *zp = z;
}

/* ---- sprites ---------------------------------------------------------------------------------------------
 * [GS] the second vertex gives the colour, the depth and the fog; a pixel is covered when its integer
 * coordinate lies in [min, max) on each axis (top-left rule).
 * [PGS] the texture coordinate: a line between the two corners evaluated at the pixel in float, snapped by
 * floor(uv * 16 + 1/64); a 1/64-pixel push when the first vertex lies right of or below the second and the
 * distance is not a power of two; linear turned to nearest when both corners sit on (or one sixteenth past)
 * a texel's centre and the deltas differ by at most one sixteenth. */
static int spr_exact;   /* census: every pixel of the last textured sprite took one texel */
static inline int tiebreak(s64 ex, s64 ey) { return ey > 0 || (ey == 0 && ex < 0); }
static void draw_sprite(const Vtx *v0, const Vtx *v1)
{
    if (!ds.ok) return;
    const Vtx *A = opt_adj ? v0 : v1, *D = opt_adj ? v1 : v0;     /* [PGS] a: the second vertex; d: the first (TWIN_ADJ=1: the other way) */
    s32 ax = A->x, ay = A->y, dx = D->x, dy = D->y;
    int xmin = ax < dx ? ax : dx, xmax = ax < dx ? dx : ax, ymin = ay < dy ? ay : dy, ymax = ay < dy ? dy : ay;
    int X0 = (xmin + 15) >> 4, X1 = (xmax - 1) >> 4, Y0 = (ymin + 15) >> 4, Y1 = (ymax - 1) >> 4;
    if (X0 < ds.sx0) X0 = ds.sx0;
    if (X1 > ds.sx1) X1 = ds.sx1;
    if (Y0 < ds.sy0) Y0 = ds.sy0;
    if (Y1 > ds.sy1) Y1 = ds.sy1;
    int vc[4] = {v1->rgba & 255, (v1->rgba >> 8) & 255, (v1->rgba >> 16) & 255, v1->rgba >> 24};
    spr_exact = 1;
    if (!ds.tme) {
        for (int Y = Y0; Y <= Y1; Y++)
            for (int X = X0; X <= X1; X++)
                pixel(X, Y, v1->z, vc, NULL, (int)v1->fog);
        return;
    }
    { static int dbg; if (lg && dbg++ < 6) fprintf(lg, "SPR first %d,%d second %d,%d fst %d uv0 %u,%u uv1 %u,%u tex %ux%u psm %x lin %d tfx %d tcc %d abe %d alpha %llx test %llx rgba %08x\n",
        v0->x, v0->y, v1->x, v1->y, ds.fst, v0->u, v0->v, v1->u, v1->v, ds.tw, ds.th, ds.tpsm, ds.lin, ds.tfx, ds.tcc, ds.abe,
        (unsigned long long)reg[0x42], (unsigned long long)reg[0x47], v1->rgba); }
    int lin = ds.lin;
    float ua, va, ud, vd, usc = 1, vsc = 1;
    int xdist = dx - ax, ydist = dy - ay;
    if (ds.fst) {
        ua = (float)A->u / 16.0f; va = (float)A->v / 16.0f; ud = (float)D->u / 16.0f; vd = (float)D->v / 16.0f;
        int d0x = (int)A->u - ax, d0y = (int)A->v - ay, d1x = (int)D->u - dx, d1y = (int)D->v - dy;
        int mnx = d0x < d1x ? d0x : d1x, mxx = d0x < d1x ? d1x : d0x, mny = d0y < d1y ? d0y : d1y, mxy = d0y < d1y ? d1y : d0y;
        int wx = abs(xdist), wy = abs(ydist);
        int cx = (mnx & 15) == 8, cy = (mny & 15) == 8;
        int nx = (mxx & 15) == 9 && (wx & (wx - 1)) != 0, ny = (mxy & 15) == 9 && (wy & (wy - 1)) != 0;
        if ((cx || nx) && (cy || ny) && mxx - mnx <= 1 && mxy - mny <= 1) lin = 0;
        if (lin && !(abs((int)D->u - (int)A->u) == wx && abs((int)D->v - (int)A->v) == wy && ((d0x - 8) & 15) == 0 && ((d0y - 8) & 15) == 0))
            spr_exact = 0;
    } else {
        float iq = A->q == 1.0f ? 1.0f : 1.0f / A->q;            /* [OWN] [PGS] uses its float table reciprocal here */
        ua = A->s * iq; va = A->t * iq; ud = D->s * iq; vd = D->t * iq;
        usc = (float)ds.tw; vsc = (float)ds.th;
        spr_exact = 0;
    }
    /* [PGS] triangle_setup.comp: the sprite as a parallelogram a, b = (d.x, a.y), c = (a.x, d.y) */
    s32 bx = dx, by = ay, cx2 = ax, cy2 = dy;
    float bu = ud, bv = va, cu = ua, cv = vd;
    s64 abx = bx - ax, aby = by - ay, acx = cx2 - ax, acy = cy2 - ay;
    s64 sarea = aby * acx - abx * acy;
    if (!sarea) return;
    if (sarea < 0) {
        s32 t; float tf;
        t = bx; bx = cx2; cx2 = t; t = by; by = cy2; cy2 = t; tf = bu; bu = cu; cu = tf; tf = bv; bv = cv; cv = tf;
        sarea = -sarea; abx = bx - ax; aby = by - ay; acx = cx2 - ax; acy = cy2 - ay;
    }
    s64 cax = -acx, cay = -acy;
    s64 dcdx = aby, dcdy = -abx, dbdx = cay, dbdy = -cax;
    s64 kb = -(s64)cx2 * dbdx - (s64)cy2 * dbdy, kc = -(s64)ax * dcdx - (s64)ay * dcdy;
    int eb = !tiebreak(cax, cay), ec = !tiebreak(abx, aby);
    kb -= eb; kc -= ec;
    int erb = eb + (int)(kb & 1), erc = ec + (int)(kc & 1);
    volatile float inv_area = rcp_fixed((u32)sarea);
    volatile float inv2 = inv_area * 2.0f;
    volatile float err_i = (float)erb * inv_area, err_j = (float)erc * inv_area;
    s32 pbx = (s32)dbdx, pby = (s32)dbdy, pbz = (s32)(kb >> 1), pcx = (s32)dcdx, pcy = (s32)dcdy, pcz = (s32)(kc >> 1);
    s32 dir = 0, djr = 0;
    if (xdist > 0 && (xdist & (xdist - 1)) != 0) { dir += pbx; djr += pcx; }
    if (ydist > 0 && (ydist & (ydist - 1)) != 0) { dir += pby; djr += pcy; }
    { volatile float k8 = 0.125f * inv2; volatile float e1 = (float)dir * k8, e2 = (float)djr * k8; err_i = err_i + e1; err_j = err_j + e2; }
    float du1 = bu - ua, dv1 = bv - va, du2 = cu - ua, dv2 = cv - va;
    float eps = opt_ctl == 2 ? 0.0f : 1.0f / 64.0f;                 /* control 2: no snap epsilon */
    for (int Y = Y0; Y <= Y1; Y++)
        for (int X = X0; X <= X1; X++) {
            s32 bval = pbx * (X * 8) + pby * (Y * 8) + pbz, cval = pcx * (X * 8) + pcy * (Y * 8) + pcz;
            volatile float mi = (float)bval * inv2, mj = (float)cval * inv2;
            volatile float i = mi + err_i, j = mj + err_j;
            float u = mad(du2, j, mad(du1, i, ua)), v = mad(dv2, j, mad(dv1, i, va));
            volatile float tu = (u * usc) * 16.0f + eps, tv = (v * vsc) * 16.0f + eps;
            int tc[4];
            sample((s32)floorf(tu), (s32)floorf(tv), lin, tc);
            pixel(X, Y, v1->z, vc, tc, (int)v1->fog);
        }
}

/* ---- triangles -------------------------------------------------------------------------------------------
 * [GS] the top-left rule on the 12.4 grid, pixels sampled at their integer coordinate.
 * [PGS] everything else: the vertex order (lowest depth first), i and j as float(plane) * inv_area + error, the
 * colour as floor(255 * (c0 + (c1 - c0) i + (c2 - c0) j) + 1/256), depth as the lowest plus roundEven of the
 * float delta, fog roundEven, the coordinate's snap. [OWN] departures, each an open item of R1: the reciprocal
 * of the area is [PGS]'s; the divide is the CPU's. */
static inline int vless(const Vtx *a, const Vtx *b) { if (a->z != b->z) return a->z < b->z; if (a->y != b->y) return a->y < b->y; return a->x < b->x; }
static int line_bb[4];   /* the pixel box draw_line hands draw_tri_x */
static void draw_tri_x(const Vtx *p0, const Vtx *p1, const Vtx *p2, const Vtx *flat, int kind)   /* kind 0 a triangle, 1 a line's parallelogram, 2 a joined pair's */
{
    if (!ds.ok) return;
    int line = kind == 1, para = kind == 2;
    const Vtx *a = p0, *b = p1, *c = p2, *t;
    if (!line && !para) {   /* a line keeps the vertices draw_line made, a joined pair its provoking corner first: its parallelogram's corners in the library's order */
        if (!vless(b, c)) { t = b; b = c; c = t; }
        if (!vless(a, b)) { t = a; a = b; b = t; }
    }
    s64 abx = b->x - a->x, aby = b->y - a->y, acx = c->x - a->x, acy = c->y - a->y;
    s64 sarea = aby * acx - abx * acy;
    if (!sarea) return;
    if (sarea < 0) { t = b; b = c; c = t; sarea = -sarea; abx = b->x - a->x; aby = b->y - a->y; acx = c->x - a->x; acy = c->y - a->y; }
    s64 bcx = c->x - b->x, bcy = c->y - b->y, cax = -acx, cay = -acy;
    s64 dcdx = aby, dcdy = -abx, dadx = bcy, dady = -bcx, dbdx = cay, dbdy = -cax;
    s64 ka = -(s64)b->x * dadx - (s64)b->y * dady, kb = -(s64)c->x * dbdx - (s64)c->y * dbdy, kc = -(s64)a->x * dcdx - (s64)a->y * dcdy;
    int ea = !tiebreak(bcx, bcy), eb = !tiebreak(cax, cay), ec = !tiebreak(abx, aby);
    ka -= ea; kb -= eb; kc -= ec;
    int era = ea + (int)(ka & 1), erb = eb + (int)(kb & 1), erc = ec + (int)(kc & 1);
    /* [PGS] triangle_setup.comp 336 to 345 and intersect.h 134 to 160: a line is a parallelogram (a, b, c, b + c - a); a pixel behind the edge bc takes the planes
     * b and c folded over a with the two offsets, (tie_break_offset + error + error_a + 2) >> 1 as two bits, less one */
    int offb = 0, offc = 0;
    if ((line && opt_ctl != 10) || para) { int tbo = eb + ec - 1; offb = (((tbo + erb + era + 2) >> 1) & 3) - 1; offc = (((tbo + erc + era + 2) >> 1) & 3) - 1; }
    volatile float inv_area = rcp_fixed((u32)sarea);
    volatile float inv2 = inv_area * 2.0f;
    volatile float err_i = (float)erb * inv_area, err_j = (float)erc * inv_area;
    int xmin = a->x < b->x ? a->x : b->x, xmax = a->x > b->x ? a->x : b->x, ymin = a->y < b->y ? a->y : b->y, ymax = a->y > b->y ? a->y : b->y;
    if (c->x < xmin) xmin = c->x;
    if (c->x > xmax) xmax = c->x;
    if (c->y < ymin) ymin = c->y;
    if (c->y > ymax) ymax = c->y;
    int X0 = (xmin + 15) >> 4, X1 = (xmax - 1) >> 4, Y0 = (ymin + 15) >> 4, Y1 = (ymax - 1) >> 4;
    if (line) {   /* [PGS] gs_interface.cpp 2718 to 2737: the box of the two vertices, a pixel wider each way for a line, cut with the setup's box of the parallelogram's four
                   * corners (triangle_setup.comp 620 to 623, intersect.h 83 to 103: lowest + 15 and highest - 1, in whole pixels); control 16 keeps the first box alone */
        X0 = line_bb[0]; Y0 = line_bb[1]; X1 = line_bb[2]; Y1 = line_bb[3];
        if (opt_ctl != 16) {
            int dx = b->x + c->x - a->x, dy = b->y + c->y - a->y;
            int lx = xmin < dx ? xmin : dx, hx = xmax > dx ? xmax : dx, ly = ymin < dy ? ymin : dy, hy = ymax > dy ? ymax : dy;
            int sbx0 = (lx + 15) >> 4, sby0 = (ly + 15) >> 4, sbx1 = (hx - 1) >> 4, sby1 = (hy - 1) >> 4;
            if (X0 < sbx0) X0 = sbx0;
            if (Y0 < sby0) Y0 = sby0;
            if (X1 > sbx1) X1 = sbx1;
            if (Y1 > sby1) Y1 = sby1;
        }
    }
    if (X0 < ds.sx0) X0 = ds.sx0;
    if (X1 > ds.sx1) X1 = ds.sx1;
    if (Y0 < ds.sy0) Y0 = ds.sy0;
    if (Y1 > ds.sy1) Y1 = ds.sy1;
    float c0[4], c1[4], c2[4];
    for (int k = 0; k < 4; k++) {
        const Vtx *va = ds.iip ? a : flat, *vb = ds.iip ? b : flat, *vc = ds.iip ? c : flat;
        c0[k] = (float)((va->rgba >> (8 * k)) & 255) / 255.0f;
        c1[k] = (float)((vb->rgba >> (8 * k)) & 255) / 255.0f - c0[k];
        c2[k] = (float)((vc->rgba >> (8 * k)) & 255) / 255.0f - c0[k];
    }
    float s0 = 0, s1 = 0, s2 = 0, t0 = 0, t1 = 0, t2 = 0, q0 = 1, q1 = 0, q2 = 0, usc = 1, vsc = 1; int persp = 0;
    if (ds.tme) {
        if (ds.fst) {
            s0 = (float)a->u / 16.0f; s1 = (float)b->u / 16.0f - s0; s2 = (float)c->u / 16.0f - s0;
            t0 = (float)a->v / 16.0f; t1 = (float)b->v / 16.0f - t0; t2 = (float)c->v / 16.0f - t0;
        } else {
            usc = (float)ds.tw; vsc = (float)ds.th;
            float qa = a->q, qb = b->q, qc = c->q, sa = a->s, sb = b->s, sc = c->s, ta = a->t, tb = b->t, tc = c->t;
            if (opt_ctl != 9) {
                /* [PGS] triangle_setup.comp 408 to 457: the first vertex's Q negative flips S and T of the three (they all have the sign of Q) and Q is taken as its magnitude;
                 * Q's 8 low mantissa bits are dropped; S and T lose 9 + (the larger of Q's exponent and their own) - their own exponent of their low mantissa bits, at most 23,
                 * the exponents taken of the largest magnitude of the three */
                if (qa < 0.0f) { sa = -sa; sb = -sb; sc = -sc; ta = -ta; tb = -tb; tc = -tc; }
                qa = fabsf(qa); qb = fabsf(qb); qc = fabsf(qc);
                float qm = qa > qb ? qa : qb; qm = qm > qc ? qm : qc;
                u32 qexp = (fbits(qm) >> 23) & 0xFF;
                qa = ufl(fbits(qa) & ~0xFFu); qb = ufl(fbits(qb) & ~0xFFu); qc = ufl(fbits(qc) & ~0xFFu);
                float sm = fabsf(sa) > fabsf(sb) ? fabsf(sa) : fabsf(sb); sm = sm > fabsf(sc) ? sm : fabsf(sc);
                float tm = fabsf(ta) > fabsf(tb) ? fabsf(ta) : fabsf(tb); tm = tm > fabsf(tc) ? tm : fabsf(tc);
                u32 sexp = (fbits(sm) >> 23) & 0xFF, texp = (fbits(tm) >> 23) & 0xFF;
                u32 schop = 9 + (sexp > qexp ? sexp : qexp) - sexp, tchop = 9 + (texp > qexp ? texp : qexp) - texp;
                if (schop > 23) schop = 23;
                if (tchop > 23) tchop = 23;
                u32 smask = ~((1u << schop) - 1u), tmask = ~((1u << tchop) - 1u);
                sa = ufl(fbits(sa) & smask); sb = ufl(fbits(sb) & smask); sc = ufl(fbits(sc) & smask);
                ta = ufl(fbits(ta) & tmask); tb = ufl(fbits(tb) & tmask); tc = ufl(fbits(tc) & tmask);
            }
            if (qa == qb && qa == qc) {
                float iq = qa == 1.0f ? 1.0f : 1.0f / qa;
                s0 = sa * iq; s1 = sb * iq - s0; s2 = sc * iq - s0; t0 = ta * iq; t1 = tb * iq - t0; t2 = tc * iq - t0;
            } else {
                persp = 1;
                s0 = sa; s1 = sb - s0; s2 = sc - s0; t0 = ta; t1 = tb - t0; t2 = tc - t0; q0 = qa; q1 = qb - q0; q2 = qc - q0;
            }
        }
    }
    if (para && ds.fst && !ds.lin && (sarea & (sarea - 1)) != 0) {
        /* [PGS] triangle_setup.comp 548 to 590: a parallelogram sampled nearest from uv that follow the positions one to one, over an area that is not a power of two:
         * where the top left corner (the lowest of a and d = b + c - a) is not on a whole pixel, and the uv gradient there is positive in one axis and zero in the other,
         * i and j lose the plane's step (b's and c's, x and y), and error_i and error_j move by that times 0.125 of the scaled reciprocal: a sample that lay on a texel's
         * edge takes the texel before it */
        int ua = (int)a->u - a->x, va = (int)a->v - a->y;
        if (ua == (int)b->u - b->x && va == (int)b->v - b->y && ua == (int)c->u - c->x && va == (int)c->v - c->y) {
            int ddx = b->x + c->x - a->x, ddy = b->y + c->y - a->y;
            int mnx = a->x < ddx ? a->x : ddx, mny = a->y < ddy ? a->y : ddy;
            volatile float w1 = s1 * (float)dbdx, w2 = s2 * (float)dcdx, w3 = t1 * (float)dbdx, w4 = t2 * (float)dcdx;
            volatile float dudx = w1 + w2, dvdx = w3 + w4;
            w1 = s1 * (float)dbdy; w2 = s2 * (float)dcdy; w3 = t1 * (float)dbdy; w4 = t2 * (float)dcdy;
            volatile float dudy = w1 + w2, dvdy = w3 + w4;
            int di = 0, dj = 0;
            if ((mnx & 15) != 0 && ((dudx > 0.0f && dvdx == 0.0f) || (dvdx > 0.0f && dudx == 0.0f))) { di -= (int)dbdx; dj -= (int)dcdx; }
            if ((mny & 15) != 0 && ((dudy > 0.0f && dvdy == 0.0f) || (dvdy > 0.0f && dudy == 0.0f))) { di -= (int)dbdy; dj -= (int)dcdy; }
            volatile float ri = (float)di * (0.125f * inv2), rj = (float)dj * (0.125f * inv2);
            err_i = err_i + ri;
            err_j = err_j + rj;
        }
    }
    float dzi = (float)(b->z - a->z), dzj = (float)(c->z - a->z);
    float f0 = (float)a->fog, f1 = (float)b->fog - f0, f2 = (float)c->fog - f0;
    for (int Y = Y0; Y <= Y1; Y++)
        for (int X = X0; X <= X1; X++) {
            s64 px = (s64)X * 16, py = (s64)Y * 16;
            s64 fa = dadx * px + dady * py + ka, fb2 = dbdx * px + dbdy * py + kb, fc = dcdx * px + dcdy * py + kc;
            if (line || para) {
                s64 al = fa >> 1, bl = fb2 >> 1, cl = fc >> 1;
                if (al < 0) { bl += al + offb; cl += al + offc; al = 0; }
                if (al < 0 || bl < 0 || cl < 0) continue;
            } else if (fa < 0 || fb2 < 0 || fc < 0) continue;
            volatile float i = (float)(s32)(fb2 >> 1) * inv2 + err_i;
            volatile float j = (float)(s32)(fc >> 1) * inv2 + err_j;
            int vcol[4];
            for (int k = 0; k < 4; k++) {
                volatile float m1 = c1[k] * i, m2 = c2[k] * j;
                volatile float s = c0[k] + m1; s = s + m2;
                volatile float v = 255.0f * s + 1.0f / 256.0f;
                vcol[k] = (int)floorf(v);
            }
            volatile float dzf = dzi * i + dzj * j;
            double dzr = rint((double)dzf);
            if (dzr < 0) dzr = 0;
            if (dzr > 4294967040.0) dzr = 4294967040.0;
            u32 dz = (u32)dzr;
            if (dz > 0xFFFFFFFFu - a->z) dz = 0xFFFFFFFFu - a->z;
            int F = (int)rintf(f0 + f1 * i + f2 * j);
            if (ds.tme) {
                volatile float u = mad(s2, j, mad(s1, i, s0)), v = mad(t2, j, mad(t1, i, t0));
                if (persp) { volatile float q = q0 + q1 * i + q2 * j; if (q != 1.0f) { u = u / q; v = v / q; } }
                volatile float tu = (u * usc) * 16.0f + 1.0f / 64.0f, tv = (v * vsc) * 16.0f + 1.0f / 64.0f;
                int tc[4];
                sample((s32)floorf(tu), (s32)floorf(tv), ds.lin, tc);
                pixel(X, Y, a->z + dz, vcol, tc, F);
            } else
                pixel(X, Y, a->z + dz, vcol, NULL, F);
        }
}

/* a line, [PGS] triangle_setup.comp 150 to 270 (no anti-aliasing): the newest vertex first, the one-subpixel shift where a coordinate sits on the grid and the
 * line runs to the right or downward, the vertices put in order by depth, then row, then column, and the one-pixel parallelogram built as the library's
 * three corners (c has a's attributes); the colour is the newest vertex's unless the line is shaded. */
static void draw_line(const Vtx *older, const Vtx *newer)
{
    Vtx A = *newer, B = *older, C, T;
    { int x0 = older->x < newer->x ? older->x : newer->x, x1 = older->x < newer->x ? newer->x : older->x, y0 = older->y < newer->y ? older->y : newer->y, y1 = older->y < newer->y ? newer->y : older->y;
      line_bb[0] = ((x0 + 15) >> 4) - 1; line_bb[1] = ((y0 + 15) >> 4) - 1; line_bb[2] = ((x1 - 1) >> 4) + 1; line_bb[3] = ((y1 - 1) >> 4) + 1; }
    int sax = !(A.x & 15), sbx = !(B.x & 15), say = !(A.y & 15), sby = !(B.y & 15);
    if ((sax || sbx) && B.x > A.x) { A.x++; B.x++; }
    if ((say || sby) && B.y > A.y) { A.y++; B.y++; }
    if (!vless(&A, &B)) { T = A; A = B; B = T; }
    int abx = B.x - A.x, aby = B.y - A.y;
    C = A;
    if ((abx < 0 ? -abx : abx) >= (aby < 0 ? -aby : aby)) {
        int yd = (abx > 0 ? 1 : abx < 0 ? -1 : 0) * -8;
        C.y = A.y + yd; A.y -= yd; B.y -= yd; A.y += 1; B.y += 1; C.x = A.x;
    } else {
        int xd = (aby > 0 ? 1 : aby < 0 ? -1 : 0) * 8;
        C.x = A.x + xd; A.x -= xd; B.x -= xd; A.x += 1; B.x += 1; C.y = A.y;
    }
    draw_tri_x(&A, &B, &C, newer, 1);
}

/* ---- the joined pairs [PGS] --------------------------------------------------------------------------------
 * gs_util.cpp 237 (triangle_is_parallelogram_candidate) and 310 (triangles_form_parallelogram), gs_interface.cpp 2766 to 2790: a triangle of a right angle at the corner the
 * box's other corner lies opposite to, flat in Q (STQ), Z, fog (FGE) and colour, is a candidate; the next primitive being a candidate too, with no state register changed
 * since (state_tracker.dirty_flags == 0) and the corners and attributes matching, the two are one parallelogram of the first's corners (its provoking corner first) and the
 * second is not drawn. The twin holds a candidate until the next primitive decides it (one slot), and draws it as a triangle before anything else is drawn, a state
 * register changes, a transfer or a palette load is made, the scan-out is made or the frame is read. TWIN_CTL 8 holds none. The vertices are kept in the library's order,
 * the newest first (gs_interface.cpp 2689 to 2705). */
static u32 prim_reg;   /* the PRIM register as the kicks read it (set by write_reg) */
typedef struct { int ok, dr, ord[3]; Vtx lp[3]; } Pend;
static Pend pend; static int jdirty = 1;
static void pend_draw(void)
{
    if (!pend.ok) return;
    pend.ok = 0;
    if (pend.dr) draw_tri_x(&pend.lp[2], &pend.lp[1], &pend.lp[0], &pend.lp[0], 0);
}
static void pend_join(void)
{
    const Vtx *l = pend.lp; int pv = pend.ord[0];
    const Vtx *a = &l[pv], *b = &l[pv == 1 ? 0 : 1], *c = &l[pv == 2 ? 0 : 2];   /* triangle_setup.comp 199 to 210: provoking 1 swaps a and b, 2 swaps a and c */
    pend.ok = 0;
    if (pend.dr) draw_tri_x(a, b, c, a, 2);
}
/* the registers whose change sets a dirty flag ([PGS] gs_interface.cpp 3801 to 4175, update_internal_register 4133): the value they would hold afterwards differs */
static int reg_dirties(u32 a, u64 v)
{
    u64 nv = v;
    switch (a) {
    case 0x00: return v != reg[0];
    case 0x06: case 0x07: case 0x08: case 0x09: case 0x22: case 0x34: case 0x35: case 0x36: case 0x37: case 0x3B:
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47: case 0x48: case 0x49: case 0x4A: case 0x4B:
    case 0x4C: case 0x4D: case 0x4E: case 0x4F:
        return v != reg[a];
    case 0x14: case 0x15:
        if ((v >> 56) & 1) nv = (v & ~(0x1FFull << 48)) | (reg[a] & (0xFFull << 48)); else nv = v & ~(1ull << 56);
        return nv != reg[a];
    case 0x16: case 0x17:
        nv = (reg[a - 0x10] & ~((0x3FULL << 20) | (0xFFFFFFE0ULL << 32))) | (v & ((0x3FULL << 20) | (0xFFFFFFE0ULL << 32)));
        return nv != reg[a - 0x10];
    default: return 0;
    }
}
static int cand_of(const Vtx *p, int *o)   /* gs_util.cpp 237 to 307 */
{
    int tme = (prim_reg >> 4) & 1, fge = (prim_reg >> 5) & 1, aa1 = (prim_reg >> 7) & 1, fst = (prim_reg >> 8) & 1;
    if (aa1) return 0;
    if (!fst && tme && (p[0].q != p[1].q || p[1].q != p[2].q)) return 0;
    if (p[0].z != p[1].z || p[1].z != p[2].z) return 0;
    if (fge && (p[0].fog != p[1].fog || p[1].fog != p[2].fog)) return 0;
    if (p[0].rgba != p[1].rgba || p[1].rgba != p[2].rgba) return 0;
    s64 abx = p[1].x - p[0].x, aby = p[1].y - p[0].y, acx = p[2].x - p[0].x, acy = p[2].y - p[0].y, bcx = p[2].x - p[1].x, bcy = p[2].y - p[1].y;
    s64 area = abx * acy - aby * acx; if (area < 0) area = -area;
    s64 lx = p[0].x, hx = p[0].x, ly = p[0].y, hy = p[0].y;
    for (int k = 1; k < 3; k++) { if (p[k].x < lx) lx = p[k].x; if (p[k].x > hx) hx = p[k].x; if (p[k].y < ly) ly = p[k].y; if (p[k].y > hy) hy = p[k].y; }
    if (area != (hx - lx) * (hy - ly)) return 0;
    if (abx != 0 && aby != 0) { o[0] = 2; o[1] = 1; o[2] = 0; if (acx * bcx + acy * bcy != 0) return 0; }
    else if (acx != 0 && acy != 0) { o[0] = 1; o[1] = 2; o[2] = 0; if (acx * abx + acy * aby != 0) return 0; }
    else { o[0] = 0; o[1] = 1; o[2] = 2; if (acx * abx + acy * aby != 0) return 0; }
    if (p[o[1]].x > p[o[2]].x) { int t = o[1]; o[1] = o[2]; o[2] = t; }
    return 1;
}
static int forms_of(const Vtx *p, const int *o, const Vtx *lp, const int *lo)   /* gs_util.cpp 310 to 389 */
{
    int tme = (prim_reg >> 4) & 1, fge = (prim_reg >> 5) & 1, fst = (prim_reg >> 8) & 1;
    const Vtx *p0 = &p[o[0]], *p1 = &p[o[1]], *p2 = &p[o[2]], *l0 = &lp[lo[0]], *l1 = &lp[lo[1]], *l2 = &lp[lo[2]];
    if (p1->x + p2->x - p0->x != l0->x || p1->y + p2->y - p0->y != l0->y || p1->x != l1->x || p1->y != l1->y || p2->x != l2->x || p2->y != l2->y) return 0;
    if (p[0].z != lp[0].z) return 0;
    if (!fst && tme && p[0].q != lp[0].q) return 0;
    if (fge && p[0].fog != lp[0].fog) return 0;
    if (p[0].rgba != lp[0].rgba) return 0;
    if (tme) {
        if (fst) {
            if (((p1->u + p2->u - p0->u) & 0xFFFF) != l0->u || ((p1->v + p2->v - p0->v) & 0xFFFF) != l0->v) return 0;
            if (p1->u != l1->u || p1->v != l1->v || p2->u != l2->u || p2->v != l2->v) return 0;
        } else {
            volatile float ex = ((p2->s + p1->s) - p0->s) - l0->s, ey = ((p2->t + p1->t) - p0->t) - l0->t;
            ex = fabsf(ex / p0->q); ey = fabsf(ey / p0->q);
            if (p1->s != l1->s || p1->t != l1->t || p2->s != l2->s || p2->t != l2->t || ex > 1e-4f || ey > 1e-4f) return 0;
        }
    }
    return 1;
}
/* a triangle kick: dr says whether it is drawn at all (a path 1 triangle is not, without TWIN_3D; it still takes its place among the primitives) */
static void tri_kick(const Vtx *v0, const Vtx *v1, const Vtx *v2, int dr)
{
    if (!ds.ok) return;
    Vtx lp[3] = { *v2, *v1, *v0 };
    int lx = lp[0].x, hx = lp[0].x, ly = lp[0].y, hy = lp[0].y, o[3] = { 0, 1, 2 };
    for (int k = 1; k < 3; k++) { if (lp[k].x < lx) lx = lp[k].x; if (lp[k].x > hx) hx = lp[k].x; if (lp[k].y < ly) ly = lp[k].y; if (lp[k].y > hy) hy = lp[k].y; }
    int bx0 = (lx + 15) >> 4, bx1 = (hx - 1) >> 4, by0 = (ly + 15) >> 4, by1 = (hy - 1) >> 4;   /* gs_interface.cpp 2718 to 2737: a box emptied by the scissor leaves everything as it is */
    if (bx0 < ds.sx0) bx0 = ds.sx0;
    if (bx1 > ds.sx1) bx1 = ds.sx1;
    if (by0 < ds.sy0) by0 = ds.sy0;
    if (by1 > ds.sy1) by1 = ds.sy1;
    if (bx1 < bx0 || by1 < by0) return;
    int cand = opt_ctl != 8 && cand_of(lp, o);
    if (cand && pend.ok && !jdirty && forms_of(lp, o, pend.lp, pend.ord)) { pend_join(); return; }
    pend_draw();
    if (cand) { pend.ok = 1; pend.dr = dr; memcpy(pend.lp, lp, sizeof(lp)); memcpy(pend.ord, o, sizeof(o)); }
    else if (dr) draw_tri_x(v0, v1, v2, v2, 0);
    jdirty = 0;
}

/* ---- the census of a kick -------------------------------------------------------------------------------- */
static double clip_area(const Vtx *a, const Vtx *b, const Vtx *c, double *all)
{
    double px[16], py[16], qx[16], qy[16]; int n = 3;
    px[0] = a->x / 16.0; py[0] = a->y / 16.0; px[1] = b->x / 16.0; py[1] = b->y / 16.0; px[2] = c->x / 16.0; py[2] = c->y / 16.0;
    double ar = fabs((px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])) * 0.5;
    *all = ar;
    if (ar == 0) return 0;
    for (int e = 0; e < 4; e++) {
        int m = 0;
        for (int k = 0; k < n; k++) {
            double x0 = px[k], y0 = py[k], x1 = px[(k + 1) % n], y1 = py[(k + 1) % n];
            double d0 = e == 0 ? x0 : e == 1 ? FBW - x0 : e == 2 ? y0 : FBH - y0, d1 = e == 0 ? x1 : e == 1 ? FBW - x1 : e == 2 ? y1 : FBH - y1;
            if (d0 >= 0) { qx[m] = x0; qy[m] = y0; m++; }
            if ((d0 >= 0) != (d1 >= 0)) { double t = d0 / (d0 - d1); qx[m] = x0 + (x1 - x0) * t; qy[m] = y0 + (y1 - y0) * t; m++; }
        }
        n = m; memcpy(px, qx, sizeof(double) * (size_t)n); memcpy(py, qy, sizeof(double) * (size_t)n);
        if (n < 3) return 0;
    }
    double s = 0;
    for (int k = 0; k < n; k++) s += px[k] * py[(k + 1) % n] - px[(k + 1) % n] * py[k];
    return fabs(s) * 0.5;
}
static u64 last_key[2][8];
static void state_key(u64 *k, u32 prim)
{
    int c = (prim >> 9) & 1;
    k[0] = (prim & 0x7F8) | ((reg[0x46] & 1) << 12) | ((reg[0x4A + c] & 1) << 13) | ((reg[0x49] & 1) << 14) | ((reg[0x45] & 1) << 15); k[1] = reg[0x06 + c]; k[2] = reg[0x14 + c] ^ (reg[0x08 + c] << 48); k[3] = reg[0x42 + c];
    k[4] = reg[0x47 + c]; k[5] = reg[0x4C + c]; k[6] = reg[0x4E + c] ^ (reg[0x3D] << 8); k[7] = reg[0x40 + c];
}
static void census_tex(FrameStat *f, u64 tex0)
{
    u32 key = (u32)(tex0 & 0x3FFF) | ((u32)((tex0 >> 37) & 0x3FFF) << 14) | ((u32)((tex0 >> 56) & 15) << 28);
    for (u32 i = 0; i < f->ntex && i < 256; i++) if (f->texkeys[i] == key) return;
    if (f->ntex < 256) f->texkeys[f->ntex] = key;
    f->ntex++;
}

/* ---- vertex queue and kicks [GS] -------------------------------------------------------------------------- */
static Vtx vq[3]; static int vqn; static float q_latch = 1.0f;
static void kick_draw(const Vtx *v0, const Vtx *v1, const Vtx *v2, int type)
{
    u32 prim = prim_reg;
    u64 key[8];
    state_key(key, prim);
    if (memcmp(key, ds_key, sizeof(key))) { pend_draw(); memcpy(ds_key, key, sizeof(key)); ds_build(prim); }
    FrameStat *f = &fst[ds.fbi];
    int p1 = path_now == 1;
    int c = (prim >> 9) & 1;
    if (memcmp(key, last_key[p1], sizeof(key))) { memcpy(last_key[p1], key, sizeof(key)); if (p1) f->p1_runs++; else f->p2_runs++; }
    if (ds.tme) census_tex(f, reg[0x06 + c]);
    if (type == 6) {
        pend_draw(); jdirty = 0;
        /* a clear: an untextured, unblended sprite over the whole frame starts a new picture's census */
        int full = !ds.tme && !ds.abe && ((v0->x < v1->x ? v0->x : v1->x) <= 0) && ((v0->y < v1->y ? v0->y : v1->y) <= 0) &&
                   ((v0->x > v1->x ? v0->x : v1->x) >= FBW * 16) && ((v0->y > v1->y ? v0->y : v1->y) >= FBH * 16);
        if (full && (ds.fbmsk & 0xFFFFFF00u) == 0) { u32 cl = f->clears; memset(f, 0, sizeof(*f)); f->clears = cl + 1; }
        if (p1) f->p1_kicks++;
        draw_sprite(v0, v1);
        if (!ds.tme) f->flat_spr++; else if (spr_exact) f->tex_spr_exact++; else f->tex_spr_filt++;
        return;
    }
    if (type >= 3 && type <= 5) {
        double all, on = clip_area(v0, v1, v2, &all);
        if (p1) {
            f->p1_kicks++; f->p1_tris++; f->p1_area_on += on; f->p1_area_all += all;
            int va80 = (v0->rgba >> 24) == 0x80 && (v1->rgba >> 24) == 0x80 && (v2->rgba >> 24) == 0x80;
            int pal = ds.tpsm == 0x13 || ds.tpsm == 0x14;
            int ta80 = !ds.tme || !ds.tcc || (pal && clut_a80);
            if (ds.abe) f->p1_abe++;
            if (ds.abe && ds.ba == 0 && ds.bb == 1 && ds.bc == 0 && ds.bd == 1) f->p1_eq44++;
            if (va80) f->p1_va80++;
            if (ta80) f->p1_clut80++;
            if (va80 && ta80) { f->p1_as80++; f->p1_area_as80 += on; }
            if (ds.ate) f->p1_ate++;
            if (ds.zte && ds.ztst == 2) f->p1_ztst_ge++;
            if (ds.zmsk) f->p1_zmsk++;
            tri_kick(v0, v1, v2, opt_3d);
        } else {
            f->tri2d++; if (ds.tme) f->tri2d_tex++;
            f->p2_area_on += on;
            tri_kick(v0, v1, v2, 1);
        }
        return;
    }
    if (type == 1 || type == 2) { pend_draw(); jdirty = 0; f->lines++; if (!p1 || opt_3d) draw_line(v0, v1); return; }   /* [PGS]: a one-pixel parallelogram, drawn like a triangle */
    pend_draw(); jdirty = 0;
    f->points++;
}
static void vertex_kick(u32 x, u32 y, u32 z, int fogset, u32 fog, int draw)
{
    int c = (prim_reg >> 9) & 1;
    u64 ofs = reg[0x18 + c];
    Vtx v;
    v.x = (s32)x - (s32)(ofs & 0xFFFF); v.y = (s32)y - (s32)((ofs >> 32) & 0xFFFF); v.z = z;
    v.rgba = (u32)reg[0x01];
    memcpy(&v.q, (u8 *)&reg[0x01] + 4, 4);
    memcpy(&v.s, &reg[0x02], 4); memcpy(&v.t, (u8 *)&reg[0x02] + 4, 4);
    v.u = (u32)(reg[0x03] & 0x3FFF); v.v = (u32)((reg[0x03] >> 16) & 0x3FFF);
    if (fogset) reg[0x0A] = (u64)fog << 56;
    v.fog = (u32)(reg[0x0A] >> 56);
    int type = prim_reg & 7;
    if (vqn == 3) { if (type == 5) vq[1] = vq[2]; else { vq[0] = vq[1]; vq[1] = vq[2]; } vqn = 2; }
    vq[vqn++] = v;
    switch (type) {
    case 0: if (draw) kick_draw(&vq[0], NULL, NULL, 0); vqn = 0; break;
    case 1: if (vqn == 2) { if (draw) kick_draw(&vq[0], &vq[1], NULL, 1); vqn = 0; } break;
    case 2: if (vqn == 2) { if (draw) kick_draw(&vq[0], &vq[1], NULL, 2); vq[0] = vq[1]; vqn = 1; } break;
    case 3: if (vqn == 3) { if (draw) kick_draw(&vq[0], &vq[1], &vq[2], 3); vqn = 0; } break;
    case 4: case 5: if (vqn == 3 && draw) kick_draw(&vq[0], &vq[1], &vq[2], type); break;
    case 6: if (vqn == 2) { if (draw) kick_draw(&vq[0], &vq[1], NULL, 6); vqn = 0; } break;
    default: vqn = 0; break;
    }
}
static void write_reg(u32 a, u64 v)
{
    a &= 0x7F;
    if (a == 0x3D) pend_draw();   /* FOGCOL sets no flag but is read when a pixel is drawn */
    else if (a == 0x53 || reg_dirties(a, v)) { pend_draw(); jdirty = 1; }
    switch (a) {
    case 0x00: reg[0] = v; prim_reg = (u32)(v & 0x7FF); vqn = 0; return;
    case 0x04: reg[a] = v; vertex_kick((u32)(v & 0xFFFF), (u32)((v >> 16) & 0xFFFF), (u32)((v >> 32) & 0xFFFFFF), 1, (u32)(v >> 56), 1); return;
    case 0x05: reg[a] = v; vertex_kick((u32)(v & 0xFFFF), (u32)((v >> 16) & 0xFFFF), (u32)(v >> 32), 0, 0, 1); return;
    case 0x0C: reg[a] = v; vertex_kick((u32)(v & 0xFFFF), (u32)((v >> 16) & 0xFFFF), (u32)((v >> 32) & 0xFFFFFF), 1, (u32)(v >> 56), 0); return;
    case 0x0D: reg[a] = v; vertex_kick((u32)(v & 0xFFFF), (u32)((v >> 16) & 0xFFFF), (u32)(v >> 32), 0, 0, 0); return;
    case 0x14: case 0x15:   /* [PGS] TEX1_BANKs, KEEP_BANK: a write that changes the sampling only keeps the banks of the TEX1 it replaces (the bit is not stored) */
        if ((v >> 56) & 1) v = (v & ~(0x1FFull << 48)) | (reg[a] & (0xFFull << 48)); else v &= ~(1ull << 56);
        reg[a] = v; return;
    case 0x06: case 0x07: reg[a] = v; clut_load(v, (int)(a & 1)); return;
    case 0x16: case 0x17: reg[a - 0x10] = (reg[a - 0x10] & ~((0x3FULL << 20) | (0xFFFFFFE0ULL << 32))) | (v & ((0x3FULL << 20) | (0xFFFFFFE0ULL << 32))); clut_load(reg[a - 0x10], (int)(a & 1)); return;
    case 0x53: reg[a] = v; xfer_start(); return;
    default: reg[a] = v; return;
    }
}

/* ---- the GIF's three formats [GS] ------------------------------------------------------------------------- */
typedef struct { u32 nloop, flg, nreg, ri; u64 regs; int active; } GifPath;
static GifPath gp[4];
static void gif(u32 path, const u8 *d, size_t bytes)
{
    GifPath *g = &gp[path & 3];
    path_now = (int)path;
    size_t p = 0;
    while (p + 16 <= bytes) {
        u64 lo, hi;
        memcpy(&lo, d + p, 8); memcpy(&hi, d + p + 8, 8);
        if (!g->active) {
            p += 16;
            g->nloop = (u32)(lo & 0x7FFF); g->flg = (u32)((lo >> 58) & 3); g->nreg = (u32)(lo >> 60); if (!g->nreg) g->nreg = 16;
            g->regs = hi; g->ri = 0;
            if (((lo >> 46) & 1) && g->flg != 2) write_reg(0x00, (lo >> 47) & 0x7FF);
            g->active = g->nloop != 0;
            continue;
        }
        if (g->flg == 0) {
            u32 r = (u32)((g->regs >> (4 * g->ri)) & 15);
            p += 16;
            switch (r) {
            case 0x0: write_reg(0x00, lo & 0x7FF); break;
            case 0x1: { u64 v = (lo & 0xFF) | (((lo >> 32) & 0xFF) << 8) | ((hi & 0xFF) << 16) | (((hi >> 32) & 0xFF) << 24); u32 qb; memcpy(&qb, &q_latch, 4); reg[0x01] = v | ((u64)qb << 32); break; }
            case 0x2: { reg[0x02] = lo; u32 qb = (u32)hi; memcpy(&q_latch, &qb, 4); break; }
            case 0x3: reg[0x03] = (lo & 0x3FFF) | (((lo >> 32) & 0x3FFF) << 16); break;
            case 0x4: { u32 x = (u32)(lo & 0xFFFF), y = (u32)((lo >> 32) & 0xFFFF), z = (u32)((hi >> 4) & 0xFFFFFF), f = (u32)((hi >> 36) & 0xFF); vertex_kick(x, y, z, 1, f, !((hi >> 47) & 1)); break; }
            case 0x5: { u32 x = (u32)(lo & 0xFFFF), y = (u32)((lo >> 32) & 0xFFFF), z = (u32)hi; vertex_kick(x, y, z, 0, 0, !((hi >> 47) & 1)); break; }
            case 0xA: reg[0x0A] = ((hi >> 36) & 0xFF) << 56; break;
            case 0xC: { u32 x = (u32)(lo & 0xFFFF), y = (u32)((lo >> 32) & 0xFFFF), z = (u32)((hi >> 4) & 0xFFFFFF), f = (u32)((hi >> 36) & 0xFF); vertex_kick(x, y, z, 1, f, 0); break; }
            case 0xD: { u32 x = (u32)(lo & 0xFFFF), y = (u32)((lo >> 32) & 0xFFFF), z = (u32)hi; vertex_kick(x, y, z, 0, 0, 0); break; }
            case 0xE: write_reg((u32)(hi & 0xFF), lo); break;
            case 0xF: break;
            default: write_reg(r, lo); break;
            }
            if (++g->ri == g->nreg) { g->ri = 0; if (--g->nloop == 0) g->active = 0; }
        } else if (g->flg == 1) {
            for (int h = 0; h < 2 && g->active; h++) {
                u64 v = h ? hi : lo;
                u32 r = (u32)((g->regs >> (4 * g->ri)) & 15);
                if (r == 0x1) { reg[0x01] = v; } else if (r != 0xE && r != 0xF) write_reg(r, v);
                if (++g->ri == g->nreg) { g->ri = 0; if (--g->nloop == 0) g->active = 0; }
            }
            p += 16;
        } else {
            size_t n = (size_t)g->nloop * 16;
            if (n > bytes - p) n = bytes - p;
            xfer_data(d + p, n);
            p += n; g->nloop -= (u32)(n / 16);
            if (!g->nloop) g->active = 0;
        }
    }
}

/* ---- the scan-out ------------------------------------------------------------------------------------------
 * [PGS] one circuit read as it is (512 x 448, alpha included) and drawn into a 640 x 448 picture with a linear
 * sampler (gs_renderer.cpp, vsync: blit_circuit with LinearClamp; the picture cleared to BGCOLOR, alpha 0).
 * [CARD] that filter's weights and rounding: TWIN_SCAN. */
static u8 pics[MH2GS_READBACKS][640 * 448 * 4]; static u64 pic_id;
static inline int scan_round(u32 a, u32 b, u32 w)
{
    u32 n = a * (256 - w) + b * w;
    switch (opt_scan_r) {
    case 1: return (int)((n + 128) >> 8);
    case 2: { u32 q = n >> 8, r = n & 255; return (int)(r > 128 ? q + 1 : r < 128 ? q : q + (q & 1)); }
    case 3: return (int)(n >> 8);
    case 4: { volatile float fa = (float)a / 255.0f, fb = (float)b / 255.0f, t = (float)w / 256.0f; volatile float f = fa + t * (fb - fa); return (int)floorf(f * 255.0f + 0.5f); }
    case 5: { volatile float fa = (float)a / 255.0f, fb = (float)b / 255.0f, t = (float)w / 256.0f; volatile float f = fa * (1.0f - t) + fb * t; return (int)floorf(f * 255.0f + 0.5f); }
    default: { volatile float f = (float)n / 65280.0f; volatile float g2 = f * 255.0f + 0.5f; return (int)floorf(g2); }
    }
}
static int scan_fbi = -1;
/* [CARD] TWIN_BLIT: the card's own blit table, a result for each phase (x % 5), left texel and right texel of one channel. The card's filter works at a
 * precision no rule of the arithmetic reproduces in every cell, so the table is the model; a table with a cell the probe did not measure is refused. */
static uint16_t *blit_tab;
static inline int scan_cell(u32 ph, u32 a, u32 b) { return blit_tab[ph * 65536 + (opt_ctl == 14 ? b * 256 + a : a * 256 + b)]; }
static int blit_load(const char *dir)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/blit.bin", dir);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint16_t *t = malloc(5 * 65536 * sizeof(uint16_t));
    unsigned char *raw = malloc(5 * 65536 * 2);
    size_t n = t && raw ? fread(raw, 1, 5 * 65536 * 2, f) : 0;
    int extra = fgetc(f);
    fclose(f);
    int bad = n != 5 * 65536 * 2 || extra != EOF;
    for (size_t i = 0; !bad && i < 5 * 65536; i++) { t[i] = (uint16_t)(raw[2 * i] | (raw[2 * i + 1] << 8)); if (t[i] > 255) bad = 1; }
    free(raw);
    if (bad) { free(t); return -1; }
    free(blit_tab);
    blit_tab = t;
    return 0;
}
/* [CARD] measured: the direction the card's blit takes at an exact tie of the mix, by (x % 5, left texel, right texel):
 * 0 not seen (down), 1 down, 2 up. TWIN_TIES=FILE, lines "phase a b down up" (ties.py, from a real picture). */
static u8 (*tie_tab)[256][256];
static u64 *ref_pic; static u32 ref_n; static u32 fit[2][6], fit_tries;
static void scanout(u8 *out)
{
    u64 pmode = privr[0x00];
    int en1 = (int)(pmode & 1), en2 = (int)((pmode >> 1) & 1);
    u32 bg = (u32)(privr[0x0E] & 0xFFFFFF);
    for (int i = 0; i < 640 * 448; i++) { out[4 * i] = bg & 255; out[4 * i + 1] = (bg >> 8) & 255; out[4 * i + 2] = (bg >> 16) & 255; out[4 * i + 3] = 0; }
    scan_fbi = -1;
    if (!en1 && !en2) return;
    u64 dfb = en2 ? privr[0x09] : privr[0x07], disp = en2 ? privr[0x0A] : privr[0x08];
    u32 fbp = (u32)(dfb & 0x1FF), fbw = (u32)((dfb >> 9) & 0x3F), dbx = (u32)((dfb >> 32) & 0x7FF), dby = (u32)((dfb >> 43) & 0x7FF);
    u32 magh = (u32)((disp >> 23) & 15) + 1, magv = (u32)((disp >> 27) & 3) + 1, dw = (u32)((disp >> 32) & 0xFFF) + 1, dh = (u32)((disp >> 44) & 0x7FF) + 1;
    u32 W = dw / magh, H = dh / magv, vw = dw / 4, vh = dh;
    if (en1 && en2) {
        /* [PGS] its anti-blur rule: two circuits on one buffer, one line apart, are shown as the one circuit */
        u64 d1 = privr[0x08], d2 = privr[0x0A];
        u32 dy1 = (u32)((d1 >> 12) & 0x7FF), dy2 = (u32)((d2 >> 12) & 0x7FF);
        int same = privr[0x07] == privr[0x09] && ((d1 ^ d2) & ~(0x7FFULL << 12)) == 0 && (privr[0x02] & 3) == 1;
        if (same && dy1 == dy2 + 1) { dfb = privr[0x09]; disp = d2; en1 = 0; }
        else if (same && dy1 + 1 == dy2) { dfb = privr[0x07]; disp = d1; en2 = 0; }
    }
    if ((fbp != 0 && fbp != 0x70) || fbw != 8 || W != 512 || H != 448 || vw != 640 || vh != 448 || dbx || dby || (en1 && en2)) { static int once; if (lg && once++ < 3) fprintf(lg, "DISP pmode %llx smode2 %llx dfb1 %llx d1 %llx dfb2 %llx d2 %llx W %u H %u vw %u vh %u\n", (unsigned long long)pmode, (unsigned long long)privr[2], (unsigned long long)privr[7], (unsigned long long)privr[8], (unsigned long long)privr[9], (unsigned long long)privr[10], W, H, vw, vh); unsup(U_DISP); return; }
    const u32 *fb = fbuf[fbp ? 1 : 0];
    scan_fbi = fbp ? 1 : 0;
    for (u32 y = 0; y < 448; y++)
        for (u32 x = 0; x < 640; x++) {
            s32 num = (s32)((2 * x + 1) * W) - (s32)vw, den = (s32)(2 * vw);
            s32 i0 = num >= 0 ? num / den : -1, rem = num - i0 * den;
            u32 w = opt_scan_w ? (u32)(rem * 256 / den) : (u32)((rem * 512 + den) / (2 * den));
            s32 i1 = i0 + 1;
            if (i0 < 0) i0 = 0;
            if (i1 > (s32)W - 1) i1 = (s32)W - 1;
            if (blit_tab) {                                /* [CARD] the card's own table, by the column's phase */
                u32 a = fb[y * FBW + (u32)i0], b = fb[y * FBW + (u32)i1];
                u8 *o = out + (y * 640 + x) * 4;
                for (int k = 0; k < 4; k++) o[k] = (u8)scan_cell(x % 5, (a >> (8 * k)) & 255, (b >> (8 * k)) & 255);
                continue;
            }
            if (opt_scan_r == 6 && opt_ctl != 4) {         /* the weights as exact tenths; ties by the measured table */
                static const int m10[5] = {9, 7, 5, 3, 1};
                int ph = (int)(x % 5), m = m10[ph];
                u32 a = fb[y * FBW + (u32)i0], b = fb[y * FBW + (u32)i1];
                u8 *o = out + (y * 640 + x) * 4;
                for (int k = 0; k < 4; k++) {
                    u32 ca = (a >> (8 * k)) & 255, cb = (b >> (8 * k)) & 255, n10 = ca * (u32)(10 - m) + cb * (u32)m, lo = n10 / 10, rem = n10 % 10;
                    o[k] = (u8)(rem < 5 ? lo : rem > 5 ? lo + 1 : (tie_tab && tie_tab[ph][ca][cb] == 2) ? lo + 1 : lo);
                }
                continue;
            }
            if (opt_ctl == 4) { w = 0; }                   /* control 4: the scan-out takes the left texel alone */
            u32 a = fb[y * FBW + (u32)i0], b = fb[y * FBW + (u32)i1];
            u8 *o = out + (y * 640 + x) * 4;
            for (int k = 0; k < 4; k++) o[k] = (u8)scan_round((a >> (8 * k)) & 255, (b >> (8 * k)) & 255, w);
        }
}

/* ---- the library's interface (pc/gs/mh2gs.h) -------------------------------------------------- */
static u64 vcount;
MH2GS_API int mh2gs_abi_version(void) { return MH2GS_ABI_VERSION; }
MH2GS_API int mh2gs_init(const mh2gs_config *cfg)
{
    u32 mb = cfg && cfg->vram_mb ? cfg->vram_mb : 4;   /* mh2gs.h: the local memory's size, a power of two from 4 to 64 MB */
    if (mb < 4 || mb > 64 || (mb & (mb - 1))) return -6;
    vram = calloc((size_t)mb << 18, 4);
    const char *e;
    if ((e = getenv("TWIN_LOG"))) lg = fopen(e, "w");
    opt_3d = (e = getenv("TWIN_3D")) && e[0] == '1';
    if ((e = getenv("TWIN_SCAN"))) { opt_scan_w = (e[0] - '0') & 1; opt_scan_r = e[1] ? e[1] - '0' : 0; }
    if ((e = getenv("TWIN_BIL"))) opt_bil = atoi(e);
    if ((e = getenv("TWIN_CTL"))) opt_ctl = atoi(e);
    vmask = opt_ctl == 13 ? 0x3FFF : (mb << 12) - 1;   /* control 13: the 4 MB mask kept */
    if ((e = getenv("TWIN_BLIT")) && blit_load(e)) { free(vram); vram = NULL; fprintf(stderr, "twin: TWIN_BLIT %s: no blit.bin of 655360 bytes with a result in every cell\n", e); return -7; }
    if ((e = getenv("TWIN_TIES"))) {
        FILE *tf = fopen(e, "r");
        if (tf) {
            tie_tab = calloc(5, sizeof(*tie_tab));
            int ph, a, b2, dn, up;
            while (fscanf(tf, "%d %d %d %d %d", &ph, &a, &b2, &dn, &up) == 5) tie_tab[ph][a][b2] = up > dn ? 2 : 1;
            fclose(tf);
        }
    }
    opt_fma = (e = getenv("TWIN_FMA")) && e[0] == '1';
    opt_adj = (e = getenv("TWIN_ADJ")) && e[0] == '1';
    if ((e = getenv("TWIN_REF"))) {
        FILE *rf = fopen(e, "r");
        if (rf) {
            ref_pic = calloc(40000, 8);
            char l[200]; unsigned long long v, r, p;
            while (ref_n < 40000 && fgets(l, sizeof l, rf)) { p = 0; sscanf(l, "%llu %llx %llx", &v, &r, &p); ref_pic[ref_n++] = p; }
            fclose(rf);
        }
    }
    reg[0x46] = 1;
    pend.ok = 0; jdirty = 1;
    return vram ? 0 : -4;
}
MH2GS_API void mh2gs_gif(uint32_t path, const void *data, size_t bytes) { gif(path, data, bytes); }
MH2GS_API void mh2gs_priv_write(uint32_t addr, uint64_t value)
{
    u32 i = (addr & 0xFFF) >> 4;
    if (i < 0x40) { if (addr & 0x1000) privhi[i] = value; else privr[i] = value; }
}
static int hash_frame_on, frame_set;
static u64 frame_hash;
MH2GS_API void mh2gs_hash_frame(int on) { hash_frame_on = on != 0; }
MH2GS_API int mh2gs_frame_hash(uint64_t *hash)
{
    if (!frame_set || !hash) return 0;
    *hash = frame_hash;
    return 1;
}
MH2GS_API uint64_t mh2gs_vsync(uint32_t field, int readback)
{
    (void)field;
    vcount++;
    pend_draw(); jdirty = 1;   /* a new render pass at each picture */
    frame_set = 0;   /* FRAME: the words of the shown frame (circuit 2 on, DISPFB2 512 wide in 32-bit pixels), hashed as the library hashes its memory's */
    if (hash_frame_on && (privr[0] & 2) && ((privr[0x09] >> 9) & 0x3F) == 8 && ((privr[0x09] >> 15) & 0x1F) == 0) {
        frame_hash = mh2gs_frame_hash_rows(fbuf[(privr[0x09] & 0x1FF) ? 1 : 0], FBW, FBH);
        frame_set = 1;
    }
    u64 id = 0;
    if (readback) { id = ++pic_id; scanout(pics[id % MH2GS_READBACKS]); if (opt_ctl == 5) pics[id % MH2GS_READBACKS][3] ^= 0x55; }   /* control 5: every picture the twin makes is marked */
    if (readback && ref_pic && vcount <= ref_n && fit_tries < 400) {
        u64 dfb0 = (privr[0] & 2) ? privr[0x09] : privr[0x07];
        FrameStat *f0 = &fst[(dfb0 & 0x1FF) ? 1 : 0];
        if (f0->tex_spr_exact + f0->tex_spr_filt + f0->tri2d && !f0->p1_kicks) {
            static u8 tmp[640 * 448 * 4];
            int sw = opt_scan_w, sr = opt_scan_r;
            fit_tries++;
            for (opt_scan_w = 0; opt_scan_w < 2; opt_scan_w++)
                for (opt_scan_r = 0; opt_scan_r < 6; opt_scan_r++) {
                    scanout(tmp);
                    u64 h = 1469598103934665603ull;
                    for (size_t k = 0; k < sizeof(tmp); k++) h = (h ^ tmp[k]) * 1099511628211ull;
                    if (h == ref_pic[vcount - 1]) fit[opt_scan_w][opt_scan_r]++;
                }
            opt_scan_w = sw; opt_scan_r = sr;
        }
    }
    { static u64 fd_v; static const char *fd_p; static int fd_i;
      if (!fd_i) { fd_i = 1; const char *e = getenv("TWIN_FDUMP"); if (e) { fd_v = strtoull(e, NULL, 10); fd_p = strchr(e, ':'); } }
      if (fd_p && vcount == fd_v && scan_fbi >= 0) { FILE *o = fopen(fd_p + 1, "wb"); if (o) { fwrite(fbuf[scan_fbi], 4, FBW * FBH, o); fclose(o); } } }
    if (lg) {
        u64 dfb = (privr[0] & 2) ? privr[0x09] : privr[0x07];
        int fi = (dfb & 0x1FF) ? 1 : 0;
        FrameStat *f = &fst[fi];
        char cls = f->p1_kicks ? 'F' : (f->lines || f->points) ? 'E' : f->tri2d ? 'D' : f->tex_spr_filt ? 'C' : f->tex_spr_exact ? 'B' : 'A';
        fprintf(lg, "V %llu fb %d cls %c p1 %u tris %u runs %u abe %u eq44 %u as80 %u va80 %u ta80 %u ate %u zge %u zmsk %u aon %.0f aall %.0f aas80 %.0f | fs %u te %u tf %u tr %u trt %u ln %u pt %u runs2 %u a2 %.0f tex %u clr %u pm %llx\n",
                (unsigned long long)vcount, fi, cls, f->p1_kicks, f->p1_tris, f->p1_runs, f->p1_abe, f->p1_eq44, f->p1_as80, f->p1_va80, f->p1_clut80, f->p1_ate,
                f->p1_ztst_ge, f->p1_zmsk, f->p1_area_on, f->p1_area_all, f->p1_area_as80, f->flat_spr, f->tex_spr_exact, f->tex_spr_filt, f->tri2d, f->tri2d_tex,
                f->lines, f->points, f->p2_runs, f->p2_area_on, f->ntex, f->clears, (unsigned long long)privr[0]);
    }
    return id;
}
MH2GS_API int mh2gs_get_frame(uint64_t id, mh2gs_frame *out)
{
    if (!id || id > pic_id || pic_id - id >= MH2GS_READBACKS) return 0;
    out->pixels = pics[id % MH2GS_READBACKS]; out->width = 640; out->height = 448; out->stride = 640 * 4; out->mode_width = 640; out->mode_height = 448;
    return 1;
}
MH2GS_API int mh2gs_frame_poll(uint64_t id, mh2gs_frame *out) { return mh2gs_get_frame(id, out); }
MH2GS_API void mh2gs_read_fifo(void *dst, uint32_t qwords)
{
    /* [GS] local to host: the shown frame's words in row order (the pause's capture: 512 x 224, 32-bit, twice) */
    pend_draw();
    u32 *o = dst; u32 n = qwords * 4;
    const u32 *fb = fbuf[xf.bp >= 3584 ? 1 : 0];
    for (u32 i = 0; i < n; i++) {
        u32 v = 0;
        if (xf.dir == 1 && xf.y < xf.h && xf.bp < 7168) { v = fb[((xf.y0 + xf.y) & 511) * FBW + ((xf.x0 + xf.x) & 511)]; if (++xf.x >= xf.w) { xf.x = 0; xf.y++; } }
        o[i] = v;
    }
}
MH2GS_API void mh2gs_shutdown(void)
{
    if (lg) {
        for (int i = 0; i < 16; i++) if (tot_unsup[i]) fprintf(lg, "UNSUP %s %llu\n", unsup_name[i], (unsigned long long)tot_unsup[i]);
        if (a3[0]) fprintf(lg, "ALPHA3D blended pixels %llu; source alpha 0x80 %.2f%%; 0 %.2f%%; other %.2f%%; killed by the alpha test %llu; failed the depth test %llu\n", (unsigned long long)a3[0], 100.0 * a3[1] / a3[0], 100.0 * a3[2] / a3[0], 100.0 * (a3[0] - a3[1] - a3[2]) / a3[0], (unsigned long long)a3[3], (unsigned long long)a3[4]);
        if (ref_pic) { fprintf(lg, "SCANFIT tries %u:", fit_tries); for (int w = 0; w < 2; w++) for (int r = 0; r < 6; r++) fprintf(lg, " %d%d=%u", w, r, fit[w][r]); fprintf(lg, "\n"); }
        fprintf(lg, "END vsyncs %llu\n", (unsigned long long)vcount);
        fclose(lg); lg = NULL;
    }
}
MH2GS_API size_t mh2gs_state_size(void) { return 16; }
MH2GS_API int64_t mh2gs_state_get(void *dst, size_t cap) { if (cap < 16) return -1; memset(dst, 0, 16); return 16; }
MH2GS_API int mh2gs_state_set(const void *src, size_t len) { (void)src; (void)len; return 0; }
MH2GS_API void mh2gs_interp_status_get(mh2gs_interp_status *out) { memset(out, 0, sizeof(*out)); }
