# The GS census (MH2_GSCENSUS=1) of every route summed, decoded, one line a value.
# Usage: python3 tools/pc/gs_census.py runs/*.gsc   (each file: the report's 'gsc: ...' lines of one route's log)
import sys, collections, os
tot = collections.defaultdict(int)
routes = collections.defaultdict(set)
single = collections.defaultdict(int)
zmax = 0
for f in sys.argv[1:]:
    r = os.path.basename(f)[:-4]
    for line in open(f, errors="replace"):
        p = line.split()
        if len(p) < 3 or p[0] != "gsc:":
            continue
        name = p[1]
        if len(p) == 5 and p[3] == "n":
            k = (name, int(p[2], 16))
            tot[k] += int(p[4])
            routes[k].add(r)
        elif len(p) == 3 and p[2].isdigit():
            if name == "z_max":
                zmax = max(zmax, int(p[2]))
            else:
                single[name] += int(p[2])
                if int(p[2]):
                    routes[(name, -1)].add(r)
        elif name in ("alpha_fix_values", "aref_values"):
            for v in p[2:]:
                tot[(name, int(v))] += 1
                routes[(name, int(v))].add(r)

PT = ["point", "line", "linestrip", "tri", "tristrip", "trifan", "sprite", "?7"]
def prim(v):
    s = PT[v & 7]
    for bit, nm in ((3, "gouraud"), (4, "tex"), (5, "fog"), (6, "blend"), (7, "aa1"), (8, "uv"), (9, "ctx2"), (10, "fix")):
        if v >> bit & 1:
            s += "+" + nm
    return s
AT = ["never", "always", "less", "lequal", "equal", "gequal", "greater", "notequal"]
AF = ["keep", "fb_only", "zb_only", "rgb_only"]
ZT = ["never", "always", "gequal", "greater"]
def test(v):
    s = ("atest %s afail %s" % (AT[v >> 1 & 7], AF[v >> 12 & 3])) if v & 1 else "atest off"
    if v >> 14 & 1:
        s += " DATE datm %d" % (v >> 15 & 1)
    s += " ztest %s" % (ZT[v >> 17 & 3] if v >> 16 & 1 else "off(ZTE0)")
    return s
AB = ["Cs", "Cd", "0", "?"]
AC = ["As", "Ad", "FIX", "?"]
def alpha(v):
    return "(%s - %s) * %s + %s" % (AB[v & 3], AB[v >> 2 & 3], AC[v >> 4 & 3], AB[v >> 6 & 3])
PSM = {0: "CT32", 1: "CT24", 2: "CT16", 0xA: "CT16S", 0x13: "T8", 0x14: "T4", 0x1B: "T8H", 0x24: "T4HL", 0x2C: "T4HH", 0x30: "Z32", 0x31: "Z24", 0x32: "Z16", 0x3A: "Z16S"}
TFX = ["modulate", "decal", "highlight", "highlight2"]
def tex(v):
    return "%s tcc %d %s cpsm %s csm %d" % (PSM.get(v & 0x3F, hex(v & 0x3F)), v >> 8 & 1, TFX[v >> 9 & 3], PSM.get(v >> 12 & 0xF, hex(v >> 12 & 0xF)), v >> 16 & 1)
def tex1(v):
    return "lcm %d mxl %d mmag %d mmin %d mtba %d" % (v & 1, v >> 2 & 7, v >> 5 & 1, v >> 6 & 7, v >> 9 & 1)
def frame(v):
    return "fbp 0x%x fbw %d psm %s fbmsk 0x%08x" % (v & 0x1FF, v >> 16 & 0x3F, PSM.get(v >> 24 & 0x3F, "?"), v >> 32)
def zbuf(v):
    return "zbp 0x%x psm %s zmsk %d" % (v & 0x1FF, PSM.get(0x30 | (v >> 24 & 0xF), "?"), v >> 32 & 1)
CL = ["repeat", "clamp", "region_clamp", "region_repeat"]
def clamp(v):
    return "s %s t %s" % (CL[v & 3], CL[v >> 2 & 3])
def down(v):
    return "sbp %d spsm %s dir %d w %d h %d" % (v & 0x3FFF, PSM.get(v >> 16 & 0x3F, "?"), v >> 24 & 3, v >> 32 & 0xFFF, v >> 44 & 0xFFF)
DEC = {"test": test, "alpha_abcd": alpha, "tex_psm_tcc_tfx_cpsm": tex, "tex1_low9": tex1, "frame": frame, "zbuf": zbuf, "clamp_wms_wmt": clamp,
       "upload_dpsm": lambda v: PSM.get(v, hex(v)), "readback_or_move": down}
for i in range(4):
    DEC["prim_path%d" % i] = prim
    DEC["tags_path%d" % i] = lambda v: ["packed", "reglist", "image", "image3"][v]
names = []
for (n, v) in tot:
    if n not in names:
        names.append(n)
print("routes read: %d; z_max 0x%x" % (len(sys.argv) - 1, zmax))
for n in sorted(single):
    print("%s %d (routes %d)" % (n, single[n], len(routes[(n, -1)])))
for n in sorted(names):
    if n.startswith("twh_") or n in ("fogcol", "texa", "ad_addr", "xyoffset", "scissor"):
        ks = sorted(v for (m, v) in tot if m == n)
        if n.startswith("twh_"):
            print("%s: th " % n + " ".join("%d:%d" % (v, tot[(n, v)]) for v in ks))
        elif n == "ad_addr":
            print("ad_addr: " + " ".join("%02x:%d" % (v, tot[(n, v)]) for v in ks))
        else:
            print("%s: %d distinct; %s" % (n, len(ks), " ".join("0x%x:%d" % (v, tot[(n, v)]) for v in ks[:12])))
        continue
    ks = sorted(((tot[(m, v)], v) for (m, v) in tot if m == n), reverse=True)
    s = sum(c for c, v in ks)
    for c, v in ks:
        d = DEC[n](v) if n in DEC else ""
        print("%s 0x%x %s: %d (%.3f%%) routes %d" % (n, v, d, c, 100.0 * c / s if s else 0, len(routes[(n, v)])))
