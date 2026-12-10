# Simple 4-layer grid A* router for long-haul signal nets (main board only).
# Usage: python3 gridroute.py in.kicad_pcb out.kicad_pcb
import pcbnew, sys, math, heapq, time
import numpy as np
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, Point, LineString, box
MM = pcbnew.FromMM
src, dst = sys.argv[1], sys.argv[2]
b = pcbnew.LoadBoard(src)
G = 0.05                                   # grid mm
X0, Y0, X1, Y1 = 0.0, 0.0, 94.0, 38.5      # whole panel
BOARDS = [box(3.0, 7.0, 91.0, 18.0), box(3.0, 20.0, 26.0, 31.5), box(29.0, 20.0, 52.0, 31.5)]
from scipy.ndimage import binary_erosion
W, H = int(round((X1 - X0) / G)) + 1, int(round((Y1 - Y0) / G)) + 1
LAY = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
NL = 4
FREE, MULTI = -1, -2
TW, CL, VD, VDR, M = 0.09, 0.10, 0.35, 0.15, 0.02
own = np.full((NL, H, W), FREE, np.int32)   # track placement ownership
vown = np.full((NL, H, W), FREE, np.int32)  # via placement ownership
freevia = np.zeros((H, W), bool)            # cells inside existing vias (layer change free)
POWER = {"GND", "3V3", "VSYS", "VBAT", "VBUS", "SW1", "SW2", "SPK_P", "SPK_N", "CAM_AVDD", "CAM_DVDD", "VDD_SPI",
         "A_O3V3", "B_O3V3", "A_VCC", "B_VCC", "RF_LNA", "RF_ANT"}

def cell(x, y): return int(round((y - Y0) / G)), int(round((x - X0) / G))

def mask_of(geom):
    """rasterize shapely geom -> (iy0, ix0, bool array) using cell centers"""
    if geom.is_empty: return None
    minx, miny, maxx, maxy = geom.bounds
    ix0 = max(0, int(math.floor((minx - X0) / G)) - 1); ix1 = min(W - 1, int(math.ceil((maxx - X0) / G)) + 1)
    iy0 = max(0, int(math.floor((miny - Y0) / G)) - 1); iy1 = min(H - 1, int(math.ceil((maxy - Y0) / G)) + 1)
    if ix1 < ix0 or iy1 < iy0: return None
    im = Image.new("1", (ix1 - ix0 + 1, iy1 - iy0 + 1), 0); d = ImageDraw.Draw(im)
    polys = [geom] if geom.geom_type == "Polygon" else list(getattr(geom, "geoms", []))
    for p in polys:
        if p.geom_type != "Polygon": continue
        d.polygon([((x - X0) / G - ix0, (y - Y0) / G - iy0) for x, y in p.exterior.coords], fill=1)
        for h in p.interiors:
            d.polygon([((x - X0) / G - ix0, (y - Y0) / G - iy0) for x, y in h.coords], fill=0)
    return iy0, ix0, np.array(im, bool)

def stamp(arr, L, geom, net):
    r = mask_of(geom)
    if r is None: return
    iy0, ix0, m = r; sub = arr[L, iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]]
    cur = sub[m]
    cur = np.where(cur == FREE, net, np.where(cur == net, net, MULTI))
    sub[m] = cur

def pad_poly(pad, L):
    ps = pcbnew.SHAPE_POLY_SET()
    pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    out = []
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i); out.append(Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())]))
    return out

# --- obstacles ---
pads_by_net = {}
for fp in b.GetFootprints():
    for pad in fp.Pads():
        net = pad.GetNetCode() if pad.GetNetname() else MULTI
        if pad.GetDrillSize().x > 0:
            pp = pad.GetPosition(); r = max(pad.GetDrillSize().x, pad.GetDrillSize().y) / 2e6
            c = Point(pp.x / 1e6, pp.y / 1e6)
            for L in range(NL):
                stamp(own, L, c.buffer(r + 0.2 + TW / 2 + M), MULTI)
                stamp(vown, L, c.buffer(r + 0.375 + M), MULTI)
        for L in range(NL):
            if not pad.IsOnLayer(LAY[L]): continue
            for p in pad_poly(pad, LAY[L]):
                if p.is_empty: continue
                stamp(own, L, p.buffer(CL + TW / 2 + M), net)
                stamp(vown, L, p.buffer(CL + VD / 2 + M), net)
                if net >= 0: pads_by_net.setdefault(net, []).append((L, p, fp.GetReference() + "." + pad.GetNumber()))
for t in b.GetTracks():
    net = t.GetNetCode()
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); c = Point(p.x / 1e6, p.y / 1e6); r = t.GetWidth() / 2e6
        for L in range(NL):
            stamp(own, L, c.buffer(r + CL + TW / 2 + M), net); stamp(vown, L, c.buffer(r + CL + VD / 2 + M), net)
        iy, ix = cell(c.x, c.y); freevia[max(0, iy - 1):iy + 2, max(0, ix - 1):ix + 2] = True
        pads_by_net.setdefault(net, []).append(("via", c.buffer(r), "via"))
    else:
        L = LAY.index(t.GetLayer()); s, e = t.GetStart(), t.GetEnd()
        ln = LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)]); w = t.GetWidth() / 2e6
        stamp(own, L, ln.buffer(w + CL + TW / 2 + M), net); stamp(vown, L, ln.buffer(w + CL + VD / 2 + M), net)
        pads_by_net.setdefault(net, []).append((L, ln.buffer(w), "trk"))
# board edge
from shapely.ops import unary_union
inner_t = unary_union([bx.buffer(-(0.2 + TW / 2 + M), join_style=2) for bx in BOARDS])
inner_v = unary_union([bx.buffer(-(0.2 + VD / 2 + M), join_style=2) for bx in BOARDS])
for arr, inner in ((own, inner_t), (vown, inner_v)):
    r = mask_of(inner); iy0, ix0, m = r
    full = np.zeros((H, W), bool); full[iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]] = m
    arr[:, ~full] = MULTI
# rule-area keepouts (tracks/vias not allowed)
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowTracks():
        o = z.Outline().Outline(0); poly = Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())])
        for L in range(NL):
            if z.IsOnLayer(LAY[L]):
                stamp(own, L, poly.buffer(TW / 2 + M), MULTI)
            stamp(vown, L, poly.buffer(VD / 2 + M), MULTI)
def reserve(L, geom, net):
    r = mask_of(geom)
    if r is None: return
    iy0, ix0, m = r; sub = own[L, iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]]
    sub[m & (sub == FREE)] = net
# escape-corridor reservations
u1 = b.FindFootprintByReference("U1"); uc = u1.GetPosition(); ucx, ucy = uc.x / 1e6, uc.y / 1e6
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA" and t.GetWidth() < MM(0.38):
        p = t.GetPosition(); x, y = p.x / 1e6, p.y / 1e6; dx, dy = x - ucx, y - ucy
        if max(abs(dx), abs(dy)) > 3.0: continue
        d = (math.copysign(1, dx), 0) if abs(dx) > abs(dy) else (0, math.copysign(1, dy))
        depth = abs(dx) if d[0] else abs(dy); ext = max(0.0, 3.95 - depth)
        ln = LineString([(x, y), (x + d[0] * ext, y + d[1] * ext)])
        for L in (1, 2): reserve(L, ln.buffer(0.19), t.GetNetCode())
for ref in ("U4", "U5", "U6", "U9", "U10", "U3"):
    fp = b.FindFootprintByReference(ref); fc = fp.GetPosition(); fx, fy = fc.x / 1e6, fc.y / 1e6
    pads = [p for p in fp.Pads() if p.GetNetname() and p.GetDrillSize().x == 0]
    big = max(p.GetSize().x for p in pads) if pads else 0
    for p in pads:
        pp = p.GetPosition(); x, y = pp.x / 1e6, pp.y / 1e6; dx, dy = x - fx, y - fy
        if math.hypot(dx, dy) < 0.6: continue          # exposed pad
        if ref == "U1" and any(isinstance(it, tuple) and it[2] == "via" for it in []): pass
        d = (math.copysign(1, dx), 0) if abs(dx) > abs(dy) else (0, math.copysign(1, dy))
        sz = p.GetSize(); half = max(sz.x, sz.y) / 2e6
        ln = LineString([(x, y), (x + d[0] * (half + 0.45), y + d[1] * (half + 0.45))])
        reserve(0, ln.buffer(0.19), p.GetNetCode())
print("grid", W, H, "obstacles ready", flush=True)

# --- A* ---
VIA_COST = 25.0
LCOST = [1.6, 1.0, 1.0, 1.15]   # discourage F.Cu (power & local), slight B.Cu penalty
NB = [(0, 1, 1.0), (0, -1, 1.0), (1, 0, 1.0), (-1, 0, 1.0), (1, 1, 1.4142), (1, -1, 1.4142), (-1, 1, 1.4142), (-1, -1, 1.4142)]

def disk(r):
    k = int(math.ceil(r / G - 1e-9))
    yy, xx = np.mgrid[-k:k + 1, -k:k + 1]
    return (xx * xx + yy * yy) <= (r / G) ** 2 + 1e-9

def route_net(net, sources, targets, tw=TW, vd=VD):
    """sources: set of (L,iy,ix); targets: set of (L,iy,ix). returns path list"""
    passable = (own == FREE) | (own == net)
    if tw > TW + 1e-6:
        st = disk((tw - TW) / 2)
        passable = np.stack([binary_erosion(passable[L], st, border_value=0) for L in range(NL)])
    vok = np.all((vown == FREE) | (vown == net), axis=0)
    if vd > VD + 1e-6:
        vok = binary_erosion(vok, disk((vd - VD) / 2), border_value=0)
    tg = np.zeros((NL, H, W), bool)
    for t in targets: tg[t] = True
    tyx = np.array([(t[1], t[2]) for t in targets])
    ty_c, tx_c = tyx.mean(axis=0)
    # heuristic: distance to target bbox
    tymin, tymax, txmin, txmax = tyx[:, 0].min(), tyx[:, 0].max(), tyx[:, 1].min(), tyx[:, 1].max()
    def h(iy, ix):
        dy = max(tymin - iy, 0, iy - tymax); dx = max(txmin - ix, 0, ix - txmax)
        return math.hypot(dx, dy)
    gbest = {}
    prev = {}
    pq = []
    for s in sources:
        if not passable[s]: continue
        gbest[s] = 0.0; prev[s] = None; heapq.heappush(pq, (h(s[1], s[2]), 0.0, s))
    n = 0
    while pq:
        f, g, s = heapq.heappop(pq)
        if g > gbest.get(s, 1e18): continue
        n += 1
        if n > 1500000: print("   limit hit", flush=True); return None
        L, iy, ix = s
        if tg[s]:
            path = []
            while s is not None: path.append(s); s = prev[s]
            return path[::-1]
        lc = LCOST[L]
        for dy, dx, c in NB:
            y, x = iy + dy, ix + dx
            if 0 <= y < H and 0 <= x < W and passable[L, y, x]:
                if dy and dx and not (passable[L, iy, x] and passable[L, y, ix]): continue
                ns = (L, y, x); ng = g + c * lc
                if ng < gbest.get(ns, 1e18):
                    gbest[ns] = ng; prev[ns] = s; heapq.heappush(pq, (ng + h(y, x), ng, ns))
        if vok[iy, ix] or freevia[iy, ix]:
            vc = 1.0 if freevia[iy, ix] else VIA_COST
            for L2 in range(NL):
                if L2 != L and passable[L2, iy, ix]:
                    ns = (L2, iy, ix); ng = g + vc
                    if ng < gbest.get(ns, 1e18):
                        gbest[ns] = ng; prev[ns] = s; heapq.heappush(pq, (ng + h(iy, ix), ng, ns))
    print("   exhausted", n, flush=True); return None

def cells_of(item):
    L, poly, _ = item
    r = mask_of(poly)
    if r is None: return set()
    iy0, ix0, m = r; ys, xs = np.nonzero(m)
    Ls = range(NL) if L == "via" else [L]
    return {(l, iy0 + y, ix0 + x) for l in Ls for y, x in zip(ys, xs) if 0 <= iy0 + y < H and 0 <= ix0 + x < W}

def commit(net, path, tw=TW, vd=VD):
    """add tracks/vias to board and stamp obstacles"""
    path = [(int(L), int(iy), int(ix)) for L, iy, ix in path]
    pts = [(round(X0 + ix * G, 4), round(Y0 + iy * G, 4), L) for L, iy, ix in path]
    segs = []; vias = []
    run = [pts[0]]
    for k, (a, c) in enumerate(zip(pts[:-1], pts[1:])):
        if a[2] != c[2]:
            if len(run) > 1: segs.append(run)
            iy, ix = path[k][1], path[k][2]
            if not freevia[iy, ix] and (a[0], a[1]) not in vias: vias.append((a[0], a[1]))
            run = [c]
        else:
            run.append(c)
    if len(run) > 1: segs.append(run)
    ni = b.FindNet(b.GetNetInfo().GetNetItem(net).GetNetname())
    for run in segs:
        L = run[0][2]
        # simplify colinear
        simp = [run[0]]
        for k in range(1, len(run) - 1):
            p0, p1, p2 = simp[-1], run[k], run[k + 1]
            if abs((p1[0] - p0[0]) * (p2[1] - p1[1]) - (p1[1] - p0[1]) * (p2[0] - p1[0])) > 1e-9: simp.append(p1)
        simp.append(run[-1])
        for p0, p1 in zip(simp[:-1], simp[1:]):
            t = pcbnew.PCB_TRACK(b); t.SetLayer(LAY[L]); t.SetWidth(MM(tw)); t.SetNet(ni); t.SetLocked(True)
            t.SetStart(pcbnew.VECTOR2I(MM(p0[0]), MM(p0[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(p1[0]), MM(p1[1]))); b.Add(t)
            ln = LineString([(p0[0], p0[1]), (p1[0], p1[1])]) if (p0[0], p0[1]) != (p1[0], p1[1]) else Point(p0[0], p0[1])
            stamp(own, L, ln.buffer(tw / 2 + TW / 2 + CL + M), net); stamp(vown, L, ln.buffer(tw / 2 + CL + VD / 2 + M), net)
    for x, y in vias:
        v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(x), MM(y))); v.SetWidth(MM(vd)); v.SetDrill(MM(0.2 if vd > VD + 1e-6 else VDR))
        v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(ni); v.SetLocked(True); b.Add(v)
        c = Point(x, y)
        for L in range(NL):
            stamp(own, L, c.buffer(vd / 2 + CL + TW / 2 + M), net); stamp(vown, L, c.buffer(vd / 2 + VD / 2 + CL + M), net)
        iy, ix = cell(x, y); freevia[max(0, iy - 1):iy + 2, max(0, ix - 1):ix + 2] = True
    return len(vias)

# --- net list & order ---
mainbox = box(X0, Y0, X1, Y1)
jobs = []
for net, items in pads_by_net.items():
    name = b.GetNetInfo().GetNetItem(net).GetNetname()
    if name in ("RF_LNA", "RF_ANT"): continue
    pins = [it for it in items if it[2] not in ("trk",)]
    padpins = [it for it in pins if it[2] != "via"]
    if len(padpins) < 2: continue
    xs = [it[1].centroid.x for it in padpins]
    jobs.append((max(xs) - min(xs), net, name, items))
ONLY = set(sys.argv[3].split(",")) if len(sys.argv) > 3 else None
import os
FIRST = [n for n in os.environ.get("PRIO","").split(",") if n] + ["FL_CLK", "FL_CS", "FL_DO", "FL_DI", "FL_IO2", "FL_IO3", "XTAL_P", "XTAL_N", "USB_DP", "USB_DN", "USBC_DP", "USBC_DN", "I2C_SDA", "I2C_SCL"]
WIDE = {"VBAT": 0.25, "VSYS": 0.25, "3V3": 0.25, "VBUS": 0.25, "SW1": 0.25, "SW2": 0.25, "GND": 0.2,
        "CAM_AVDD": 0.2, "CAM_DVDD": 0.2, "VDD_SPI": 0.2, "SPK_P": 0.2, "SPK_N": 0.2, "A_O3V3": 0.2, "B_O3V3": 0.2, "A_VCC": 0.2, "B_VCC": 0.2}
PFIRST = ["SW1", "SW2", "VBUS", "VBAT", "VSYS", "3V3", "VDD_SPI", "CAM_AVDD", "CAM_DVDD"]
def prio(j):
    n = j[2]
    if n == "GND": return (999, 0)
    if n in FIRST[:len(FIRST)-14]: return (FIRST.index(n), 0)
    if n in FIRST: return (100 + FIRST.index(n), 0)
    if n in PFIRST: return (400 + PFIRST.index(n), 0)
    if n in WIDE: return (500, 0)
    return (300, -j[0])
jobs.sort(key=prio)
fails = []
t0 = time.time()
DBG = os.environ.get("DBG")
if DBG:
    from scipy.ndimage import label
    for span, net, name, items in jobs:
        if name not in DBG.split(","): continue
        passable = (own == FREE) | (own == net)
        lab = np.zeros((NL, H, W), np.int32)
        for L in range(NL): lab[L] = label(passable[L])[0] + L * 1000000
        print(name)
        for it in items:
            if it[2] == "trk": continue
            cs = cells_of(it)
            ls = {int(lab[c]) for c in cs if passable[c]}
            c = it[1].centroid
            print("  ", it[2], it[0], round(c.x - 3, 2), round(18 - c.y, 2), "components", sorted(ls)[:6], "cells", len(cs), "passable", sum(passable[c] for c in cs))
    sys.exit(0)
for span, net, name, items in jobs:
    if ONLY and name not in ONLY: continue
    # group items into pins: pads are separate pins; vias/tracks merged into nearest pad's group by touching
    groups = []
    for it in items:
        if it[2] in ("trk", "via"): continue
        groups.append([it])
    for it in items:
        if it[2] not in ("trk", "via"): continue
        for gp in groups:
            if any(it[1].buffer(0.01).intersects(g[1]) for g in gp): gp.append(it); break
    # second pass for vias touching tracks
    for it in items:
        if it[2] != "via": continue
        for gp in groups:
            if it not in gp and any(it[1].buffer(0.01).intersects(g[1]) for g in gp): gp.append(it); break
    gcells = [set().union(*[cells_of(it) for it in gp]) for gp in groups]
    gcells = [g for g in gcells if g]
    tree = gcells[0]; rest = gcells[1:]
    ok = True
    nv = 0
    while rest:
        tgt = set().union(*rest)
        p = None
        for tw, vd in ([(WIDE[name], 0.4), (0.15, VD), (TW, VD)] if name in WIDE else [(TW, VD)]):
            p = route_net(net, tree, tgt, tw, vd)
            if p is not None: break
        if p is None: ok = False; break
        nv += commit(net, p, tw, vd)
        end = p[-1]
        hit = [g for g in rest if end in g][0]
        rest.remove(hit)
        tree = tree | hit | set(p)
    print(f"{name:12s} span {span:5.1f} {'OK' if ok else 'FAIL'} vias {nv} t={time.time()-t0:.0f}s", flush=True)
    if not ok: fails.append(name)
print("FAILS", fails)
b.Save(dst)
