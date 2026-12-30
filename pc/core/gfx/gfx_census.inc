/* A development tool (not in a release build): a census of what the GS is asked to do, counted at the one place every record of the
 * stream passes (Record). MH2_GSCENSUS=1 turns it on; the report is logged at the run's end. Its tables are allocated at the first
 * count, so that the core's own data does not grow but by one pointer. A VBlank record does not pass Record, so the line 'vblanks' stays 0. */

#define CZ_CAP 192
typedef struct CzTab {
    u64 key[CZ_CAP];
    u64 cnt[CZ_CAP];
    u32 n, last;
    u64 over;
} CzTab;

typedef struct CzState {
u64 Reg[256];            /* the GS's registers as last written (A+D addresses) */
u64 Ad[256];             /* writes by A+D address */
u64 Prim[4][2048];       /* drawing kicks by path and PRIM's 11 bits */
u64 Alpha[256];          /* kicks with ABE by ALPHA's A, B, C, D */
u8 Fix[256], Aref[256];
CzTab Test, Frame, Zbuf, Tex, Texa, Ofs, Sci, Up, Tex1, Down, Fog;
u64 Clamp[16], Twh[16][16];
u64 TexLow, TbwOdd, Fba, Dthe, NoClamp, Scan, Pabe, ZHigh, ZMax, Kicks, NoKick;
u64 FracSpr[16], FracTri[16], UvFrac[16];
u64 Dir[4], UpLow, UpPix, ImageQ[4], Tags[4][4], Steps, AcOff, OffFrame;
u64 RegList[16];
u32 Done;
} CzState;

/* NULL: not looked at yet; CZ_OFF: not asked for (the switch is read once); else the tables (Host_Alloc'ed at the first count). */
static CzState *sCz;
#define CZ_OFF ((CzState *)1)
#define sCzAcOff (sCz->AcOff)
#define sCzAd (sCz->Ad)
#define sCzAlpha (sCz->Alpha)
#define sCzAref (sCz->Aref)
#define sCzClamp (sCz->Clamp)
#define sCzDir (sCz->Dir)
#define sCzDone (sCz->Done)
#define sCzDown (sCz->Down)
#define sCzDthe (sCz->Dthe)
#define sCzFba (sCz->Fba)
#define sCzFix (sCz->Fix)
#define sCzFog (sCz->Fog)
#define sCzFracSpr (sCz->FracSpr)
#define sCzFracTri (sCz->FracTri)
#define sCzFrame (sCz->Frame)
#define sCzImageQ (sCz->ImageQ)
#define sCzKicks (sCz->Kicks)
#define sCzNoClamp (sCz->NoClamp)
#define sCzNoKick (sCz->NoKick)
#define sCzOffFrame (sCz->OffFrame)
#define sCzOfs (sCz->Ofs)
#define sCzPabe (sCz->Pabe)
#define sCzPrim (sCz->Prim)
#define sCzReg (sCz->Reg)
#define sCzRegList (sCz->RegList)
#define sCzScan (sCz->Scan)
#define sCzSci (sCz->Sci)
#define sCzSteps (sCz->Steps)
#define sCzTags (sCz->Tags)
#define sCzTbwOdd (sCz->TbwOdd)
#define sCzTest (sCz->Test)
#define sCzTex (sCz->Tex)
#define sCzTex1 (sCz->Tex1)
#define sCzTexLow (sCz->TexLow)
#define sCzTexa (sCz->Texa)
#define sCzTwh (sCz->Twh)
#define sCzUp (sCz->Up)
#define sCzUpLow (sCz->UpLow)
#define sCzUpPix (sCz->UpPix)
#define sCzUvFrac (sCz->UvFrac)
#define sCzZHigh (sCz->ZHigh)
#define sCzZMax (sCz->ZMax)
#define sCzZbuf (sCz->Zbuf)


static void CzBump(CzTab *t, u64 key)
{
    u32 i;
    if (t->n && t->key[t->last] == key) {
        t->cnt[t->last]++;
        return;
    }
    for (i = 0; i < t->n; i++)
        if (t->key[i] == key) {
            t->cnt[i]++;
            t->last = i;
            return;
        }
    if (t->n == CZ_CAP) {
        t->over++;
        return;
    }
    t->key[t->n] = key;
    t->cnt[t->n] = 1;
    t->last = t->n++;
}

static void CzKick(u32 path, u32 x, u32 y, u64 z)
{
    u64 prim = sCzReg[0x00], test, tex0, frame;
    u32 p, ctx, type;
    if (!(sCzReg[0x1A] & 1)) {
        prim = (prim & 7) | (sCzReg[0x1B] & 0x7F8);
        sCzAcOff++;
    }
    p = (u32)prim & 0x7FF;
    ctx = (p >> 9) & 1;
    type = p & 7;
    sCzKicks++;
    sCzPrim[path & 3][p]++;
    if (p & 0x40) {
        u64 a = sCzReg[0x42 + ctx];
        sCzAlpha[a & 0xFF]++;
        if (((a >> 4) & 3) == 2)
            sCzFix[(a >> 32) & 0xFF] = 1;
        if (sCzReg[0x49] & 1)
            sCzPabe++;
    }
    test = sCzReg[0x47 + ctx];
    sCzAref[(test >> 4) & 0xFF] = 1;
    CzBump(&sCzTest, test & 0x7F00F);
    frame = sCzReg[0x4C + ctx];
    CzBump(&sCzFrame, frame);
    CzBump(&sCzZbuf, sCzReg[0x4E + ctx]);
    if (p & 0x10) {
        u64 t1 = sCzReg[0x14 + ctx], cl = sCzReg[0x08 + ctx];
        u32 tw, tbw;
        tex0 = sCzReg[0x06 + ctx];
        /* PSM, TCC, TFX, CPSM, CSM */
        CzBump(&sCzTex, ((tex0 >> 20) & 0x3F) | (((tex0 >> 34) & 7) << 8) | (((tex0 >> 51) & 0x1F) << 12));
        tw = (u32)(tex0 >> 26) & 15;
        sCzTwh[tw][(tex0 >> 30) & 15]++;
        tbw = (u32)(tex0 >> 14) & 0x3F;
        if (tbw * 64 != (1u << tw) && !(tw < 6 && tbw == 1))
            sCzTbwOdd++;
        if ((tex0 & 0x3FFF) < 10752 && sCzReg[0x16 + 0] == 0)
            sCzTexLow++;
        CzBump(&sCzTex1, t1 & 0x1FF);
        sCzClamp[cl & 15]++;
        CzBump(&sCzTexa, sCzReg[0x3B]);
        if ((p & 0x100) && type == 6)
            sCzUvFrac[sCzReg[0x03] & 15]++;
    }
    if (p & 0x20)
        CzBump(&sCzFog, sCzReg[0x3D]);
    if (sCzReg[0x4A + ctx] & 1)
        sCzFba++;
    if (sCzReg[0x45] & 1)
        sCzDthe++;
    if (!(sCzReg[0x46] & 1))
        sCzNoClamp++;
    if (sCzReg[0x22] & 3)
        sCzScan++;
    if (z >= (1u << 24))
        sCzZHigh++;
    if (z > sCzZMax)
        sCzZMax = z;
    {
        u64 ofs = sCzReg[0x18 + ctx];
        u32 fx = (x - (u32)(ofs & 0xFFFF)) & 0xFFFF, fy = (y - (u32)((ofs >> 32) & 0xFFFF)) & 0xFFFF;
        if (type == 6)
            sCzFracSpr[fx & 15]++;
        else
            sCzFracTri[fx & 15]++;
        if (fx >= 512 * 16 || fy >= 448 * 16)
            sCzOffFrame++;
    }
}

static void CzWrite(u32 path, u32 addr, u64 v)
{
    addr &= 0xFF;
    sCzAd[addr]++;
    sCzReg[addr] = v;
    switch (addr) {
    case 0x04: /* XYZF2 */
        CzKick(path, (u32)v & 0xFFFF, (u32)(v >> 16) & 0xFFFF, (v >> 32) & 0xFFFFFF);
        break;
    case 0x05: /* XYZ2 */
        CzKick(path, (u32)v & 0xFFFF, (u32)(v >> 16) & 0xFFFF, v >> 32);
        break;
    case 0x0C:
    case 0x0D:
        sCzNoKick++;
        break;
    case 0x18:
    case 0x19:
        CzBump(&sCzOfs, v);
        break;
    case 0x40:
    case 0x41:
        CzBump(&sCzSci, v);
        break;
    case 0x53: { /* TRXDIR */
        u64 bb = sCzReg[0x50], rr = sCzReg[0x52];
        u32 dir = (u32)v & 3;
        sCzDir[dir]++;
        if (dir == 0) {
            CzBump(&sCzUp, (bb >> 56) & 0x3F);
            if (((bb >> 32) & 0x3FFF) < 10752)
                sCzUpLow++;
            sCzUpPix += (rr & 0xFFF) * ((rr >> 32) & 0xFFF);
        } else {
            CzBump(&sCzDown, (bb & 0x3FFF) | (((bb >> 24) & 0x3F) << 16) | ((u64)dir << 24) | ((rr & 0xFFF) << 32) | (((rr >> 32) & 0xFFF) << 44));
        }
        break;
    }
    }
}

static void CzGif(u32 path, const u8 *p, u32 qwords)
{
    u32 q = 0;
    while (q < qwords) {
        u64 t, regs;
        u32 nloop, flg, nreg, len, i;
        memcpy(&t, p + q * 16, 8);
        memcpy(&regs, p + q * 16 + 8, 8);
        nloop = (u32)(t & 0x7FFF);
        flg = (u32)(t >> 58) & 3;
        nreg = (u32)(t >> 60) & 15;
        if (!nreg)
            nreg = 16;
        len = flg == 0 ? nloop * nreg : flg == 1 ? (nloop * nreg + 1) / 2 : nloop;
        sCzTags[path & 3][flg]++;
        q++;
        if (flg != 2 && ((t >> 46) & 1))
            CzWrite(path, 0x00, (t >> 47) & 0x7FF);
        if (flg == 0) {
            for (i = 0; i < nloop * nreg && q + i < qwords; i++) {
                u64 lo, hi;
                u32 r = (u32)(regs >> (4 * (i % nreg))) & 15;
                memcpy(&lo, p + (q + i) * 16, 8);
                memcpy(&hi, p + (q + i) * 16 + 8, 8);
                switch (r) {
                case 0x0:
                    CzWrite(path, 0x00, lo & 0x7FF);
                    break;
                case 0x1:
                    CzWrite(path, 0x01, (lo & 0xFF) | (((lo >> 32) & 0xFF) << 8) | ((hi & 0xFF) << 16) | (((hi >> 32) & 0xFF) << 24));
                    break;
                case 0x2:
                    CzWrite(path, 0x02, lo);
                    break;
                case 0x3:
                    CzWrite(path, 0x03, (lo & 0x3FFF) | (((lo >> 32) & 0x3FFF) << 16));
                    break;
                case 0x4:
                    CzWrite(path, (hi >> 47) & 1 ? 0x0C : 0x04,
                            (lo & 0xFFFF) | (((lo >> 32) & 0xFFFF) << 16) | (((hi >> 4) & 0xFFFFFF) << 32) | (((hi >> 36) & 0xFF) << 56));
                    break;
                case 0x5:
                    CzWrite(path, (hi >> 47) & 1 ? 0x0D : 0x05, (lo & 0xFFFF) | (((lo >> 32) & 0xFFFF) << 16) | ((hi & 0xFFFFFFFFull) << 32));
                    break;
                case 0xE:
                    CzWrite(path, (u32)hi & 0xFF, lo);
                    break;
                case 0xF:
                    break;
                default:
                    CzWrite(path, r, lo);
                    break;
                }
            }
        } else if (flg == 1) {
            for (i = 0; i < nloop * nreg && q * 2 + i < qwords * 2; i++) {
                u64 v;
                u32 r = (u32)(regs >> (4 * (i % nreg))) & 15;
                memcpy(&v, p + q * 16 + i * 8, 8);
                sCzRegList[r]++;
                if (r != 0xE && r != 0xF)
                    CzWrite(path, r, v);
            }
        } else {
            sCzImageQ[path & 3] += len;
        }
        q += len;
    }
}

static void CzRecord(u32 kind, u32 arg, const void *data, u32 bytes)
{
    if (!sCz) {
        const char *e = Host_Getenv("MH2_GSCENSUS");
        if (e && e[0] == '1') {
            sCz = Host_Alloc(sizeof(CzState));
            memset(sCz, 0, sizeof(CzState));
            sCzReg[0x1A] = 1;
        } else
            sCz = CZ_OFF;
    }
    if (sCz == CZ_OFF)
        return;
    if (kind == GFX_GS_GIF)
        CzGif(arg, data, bytes / 16);
    else if (kind == GFX_GS_VBLANK)
        sCzSteps++;
}

static void CzS(char *l, u32 *n, const char *s)
{
    while (*s && *n < 1000)
        l[(*n)++] = *s++;
}
static void CzN(char *l, u32 *n, u64 v)
{
    char b[24];
    u32 k = 0;
    do {
        b[k++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (k && *n < 1000)
        l[(*n)++] = b[--k];
}
static void CzH(char *l, u32 *n, u64 v)
{
    static const char kHex[] = "0123456789abcdef";
    int s, on = 0;
    for (s = 60; s >= 0; s -= 4) {
        u32 d = (u32)(v >> s) & 15;
        if (d || on || s == 0) {
            on = 1;
            if (*n < 1000)
                l[(*n)++] = kHex[d];
        }
    }
}
static void CzOut(char *l, u32 *n)
{
    l[*n] = 0;
    Host_Log(l);
    *n = 0;
}
static void CzTabOut(const char *name, const CzTab *t)
{
    char l[1024];
    u32 n = 0, i;
    CzS(l, &n, "gsc: ");
    CzS(l, &n, name);
    CzS(l, &n, " distinct ");
    CzN(l, &n, t->n);
    CzS(l, &n, " over ");
    CzN(l, &n, t->over);
    CzOut(l, &n);
    for (i = 0; i < t->n; i++) {
        CzS(l, &n, "gsc: ");
        CzS(l, &n, name);
        CzS(l, &n, " 0x");
        CzH(l, &n, t->key[i]);
        CzS(l, &n, " n ");
        CzN(l, &n, t->cnt[i]);
        CzOut(l, &n);
    }
}
static void CzArr(const char *name, const u64 *a, u32 count)
{
    char l[1024];
    u32 n = 0, i;
    for (i = 0; i < count; i++) {
        if (!a[i])
            continue;
        CzS(l, &n, "gsc: ");
        CzS(l, &n, name);
        CzS(l, &n, " 0x");
        CzH(l, &n, i);
        CzS(l, &n, " n ");
        CzN(l, &n, a[i]);
        CzOut(l, &n);
    }
}
static void CzOne(const char *name, u64 v)
{
    char l[1024];
    u32 n = 0;
    CzS(l, &n, "gsc: ");
    CzS(l, &n, name);
    CzS(l, &n, " ");
    CzN(l, &n, v);
    CzOut(l, &n);
}
static void CzBits(const char *name, const u8 *a)
{
    char l[1024];
    u32 n = 0, i;
    CzS(l, &n, "gsc: ");
    CzS(l, &n, name);
    for (i = 0; i < 256; i++)
        if (a[i]) {
            CzS(l, &n, " ");
            CzN(l, &n, i);
        }
    CzOut(l, &n);
}

void GsCensus_Report(void);
void GsCensus_Report(void)
{
    u32 i;
    if (!sCz || sCz == CZ_OFF || sCzDone)
        return;
    sCzDone = 1;
    CzOne("vblanks", sCzSteps);
    CzOne("kicks", sCzKicks);
    CzOne("nokick_xyz3", sCzNoKick);
    CzOne("prmodecont_ac_off_kicks", sCzAcOff);
    for (i = 0; i < 4; i++) {
        static const char *const kP[4] = { "prim_path0", "prim_path1", "prim_path2", "prim_path3" };
        static const char *const kT[4] = { "tags_path0", "tags_path1", "tags_path2", "tags_path3" };
        CzArr(kP[i], sCzPrim[i], 2048);
        CzArr(kT[i], sCzTags[i], 4);
    }
    CzArr("image_qwords_path", sCzImageQ, 4);
    CzArr("reglist_reg", sCzRegList, 16);
    CzArr("ad_addr", sCzAd, 256);
    CzArr("alpha_abcd", sCzAlpha, 256);
    CzBits("alpha_fix_values", sCzFix);
    CzBits("aref_values", sCzAref);
    CzOne("pabe_kicks", sCzPabe);
    CzTabOut("test", &sCzTest);
    CzTabOut("frame", &sCzFrame);
    CzTabOut("zbuf", &sCzZbuf);
    CzTabOut("tex_psm_tcc_tfx_cpsm", &sCzTex);
    CzTabOut("tex1_low9", &sCzTex1);
    CzTabOut("texa", &sCzTexa);
    CzTabOut("fogcol", &sCzFog);
    CzArr("clamp_wms_wmt", sCzClamp, 16);
    for (i = 0; i < 16; i++) {
        static const char *const kW[16] = { "twh_tw0", "twh_tw1", "twh_tw2", "twh_tw3", "twh_tw4", "twh_tw5", "twh_tw6", "twh_tw7",
                                            "twh_tw8", "twh_tw9", "twh_tw10", "twh_tw11", "twh_tw12", "twh_tw13", "twh_tw14", "twh_tw15" };
        CzArr(kW[i], sCzTwh[i], 16);
    }
    CzOne("tex_tbp_below_10752", sCzTexLow);
    CzOne("tex_tbw_not_width", sCzTbwOdd);
    CzOne("fba_kicks", sCzFba);
    CzOne("dthe_kicks", sCzDthe);
    CzOne("colclamp_off_kicks", sCzNoClamp);
    CzOne("scanmsk_kicks", sCzScan);
    CzOne("z_ge_2pow24_kicks", sCzZHigh);
    CzOne("z_max", sCzZMax);
    CzOne("xy_off_frame_kicks", sCzOffFrame);
    CzArr("xfrac_sprite", sCzFracSpr, 16);
    CzArr("xfrac_other", sCzFracTri, 16);
    CzArr("ufrac_sprite_fst", sCzUvFrac, 16);
    CzTabOut("xyoffset", &sCzOfs);
    CzTabOut("scissor", &sCzSci);
    CzArr("trxdir", sCzDir, 4);
    CzTabOut("upload_dpsm", &sCzUp);
    CzOne("upload_dbp_below_10752", sCzUpLow);
    CzOne("upload_pixels", sCzUpPix);
    CzTabOut("readback_or_move", &sCzDown);
}
