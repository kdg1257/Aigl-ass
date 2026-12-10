# PathFinder negotiated-congestion router on a 0.2 mm grid, 4 layers.
# usage: python3 pf.py in.kicad_pcb out.kicad_pcb [iterations]
import pcbnew, sys, math, heapq, time, os
import numpy as np
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, Point, LineString, box
from shapely.ops import unary_union
MM = pcbnew.FromMM
src, dst = sys.argv[1], sys.argv[2]
ITERS = int(sys.argv[3]) if len(sys.argv) > 3 else 40
b = pcbnew.LoadBoard(src)
G = 0.2
X0, Y0 = 0.1, 0.1                      # grid origin aligned with U1 pad pitch
W, H = int(94.0 / G) + 1, int(38.5 / G) + 1
LAY = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
NL = 4
FREE, MULTI = -1, -2
TW, CL, VD, M = 0.09, 0.10, 0.35, 0.005
BOARDS = [box(3.0, 7.0, 91.0, 18.0), box(3.0, 20.0, 26.0, 31.5), box(29.0, 20.0, 52.0, 31.5)]
WIDE = {"VBAT": 0.25, "VSYS": 0.25, "3V3": 0.25, "VBUS": 0.25, "SW1": 0.25, "SW2": 0.25, "GND": 0.25,
        "CAM_AVDD": 0.2, "CAM_DVDD": 0.2, "VDD_SPI": 0.2, "SPK_P": 0.2, "SPK_N": 0.2,
        "A_O3V3": 0.2, "B_O3V3": 0.2, "A_VCC": 0.2, "B_VCC": 0.2}
SKIPN = set(os.environ.get("SKIP", "").split(","))

def cxy(iy, ix): return round(float(X0 + ix * G), 4), round(float(Y0 + iy * G), 4)

def mask_of(geom):
    if geom.is_empty: return None
    minx, miny, maxx, maxy = geom.bounds
    ix0 = max(0, int(math.floor((minx - X0) / G)) - 1); ix1 = min(W - 1, int(math.ceil((maxx - X0) / G)) + 1)
    iy0 = max(0, int(math.floor((miny - Y0) / G)) - 1); iy1 = min(H - 1, int(math.ceil((maxy - Y0) / G)) + 1)
    if ix1 < ix0 or iy1 < iy0: return None
    # supersample-free: test cell centres exactly with shapely prepared geometry
    from shapely.prepared import prep
    pg = prep(geom)
    m = np.zeros((iy1 - iy0 + 1, ix1 - ix0 + 1), bool)
    for yy in range(iy0, iy1 + 1):
        for xx in range(ix0, ix1 + 1):
            x, y = cxy(yy, xx)
            if pg.contains(Point(x, y)): m[yy - iy0, xx - ix0] = True
    return iy0, ix0, m

def stamp(arr, L, geom, net):
    r = mask_of(geom)
    if r is None: return
    iy0, ix0, m = r; sub = arr[L, iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]]
    cur = sub[m]; sub[m] = np.where(cur == FREE, net, np.where(cur == net, net, MULTI))

def pad_polys(pad, L):
    ps = pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    out = []
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i); out.append(Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())]))
    return out

# hard ownership rasters: own[k] for track half-width class k, vown for vias
CLS = {0.09: 0, 0.2: 1, 0.25: 2}
HW = [0.045, 0.1, 0.125]
own = np.full((3, NL, H, W), FREE, np.int32)
vown = np.full((2, NL, H, W), FREE, np.int32)    # 0: via 0.35, 1: via 0.40
VR = [0.175, 0.2]
terms = {}                                         # net -> list of (kind, geom, layers)
copper = []                                        # (net, layer|None(all), geom) for raster
for fp in b.GetFootprints():
    for pad in fp.Pads():
        net = pad.GetNetCode() if pad.GetNetname() else MULTI
        if pad.GetDrillSize().x > 0:
            pp = pad.GetPosition(); r = max(pad.GetDrillSize().x, pad.GetDrillSize().y) / 2e6
            c = Point(pp.x / 1e6, pp.y / 1e6)
            for L in range(NL):
                for k in range(3): stamp(own[k], L, c.buffer(r + 0.2 + HW[k] + M), MULTI)
                for k in range(2): stamp(vown[k], L, c.buffer(r + 0.2 + VR[k] + M), MULTI)
        for L in range(NL):
            if not pad.IsOnLayer(LAY[L]): continue
            for p in pad_polys(pad, LAY[L]):
                if p.is_empty: continue
                copper.append((net, L, p))
                if net >= 0: terms.setdefault(net, []).append(("pad", p, [L], fp.GetReference() + "." + pad.GetNumber()))
for t in b.GetTracks():
    net = t.GetNetCode()
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); c = Point(p.x / 1e6, p.y / 1e6)
        g = c.buffer(t.GetWidth() / 2e6)
        for L in range(NL): copper.append((net, L, g))
        terms.setdefault(net, []).append(("via", g, list(range(NL)), "via"))
    else:
        L = LAY.index(t.GetLayer()); s, e = t.GetStart(), t.GetEnd()
        g = LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)]).buffer(t.GetWidth() / 2e6)
        copper.append((net, L, g)); terms.setdefault(net, []).append(("trk", g, [L], "trk"))
for net, L, g in copper:
    for k in range(3): stamp(own[k], L, g.buffer(CL + HW[k] + M), net)
    for k in range(2): stamp(vown[k], L, g.buffer(CL + VR[k] + M), net)
for net, L, g in copper:
    if g.area > 0.2 or True:
        for k in range(2):
            r = mask_of(g.buffer(VR[k] + 0.02))
            if r is None: continue
            iy0, ix0, m = r
            if g.geom_type == "Polygon" and net >= 0 and g.area < 60:
                pass
            sub = vown[k][L, iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]]
            sub[m] = MULTI

for k in range(3):
    inner = unary_union([bx.buffer(-(0.2 + HW[k] + M), join_style=2) for bx in BOARDS])
    iy0, ix0, m = mask_of(inner); full = np.zeros((H, W), bool); full[iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]] = m
    own[k][:, ~full] = MULTI
for k in range(2):
    inner = unary_union([bx.buffer(-(0.2 + VR[k] + M), join_style=2) for bx in BOARDS])
    iy0, ix0, m = mask_of(inner); full = np.zeros((H, W), bool); full[iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]] = m
    vown[k][:, ~full] = MULTI
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowTracks():
        o = z.Outline().Outline(0); poly = Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())])
        for L in range(NL):
            if z.IsOnLayer(LAY[L]):
                for k in range(3): stamp(own[k], L, poly.buffer(HW[k] + M), MULTI)
            for k in range(2): stamp(vown[k], L, poly.buffer(VR[k] + M), MULTI)
viaown = {}
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); r = mask_of(Point(p.x / 1e6, p.y / 1e6).buffer(t.GetWidth() / 2e6))
        if r is None: continue
        iy0, ix0, m = r; a = viaown.setdefault(t.GetNetCode(), np.zeros((H, W), bool))
        a[iy0:iy0 + m.shape[0], ix0:ix0 + m.shape[1]] |= m
print("obstacles ready", W, H, flush=True)

# ---- nets / terminals ----
def netname(n): return b.GetNetInfo().GetNetItem(n).GetNetname()
def cells_in(geom, layers, net, k):
    r = mask_of(geom.buffer(0.001))
    out = set()
    if r is not None:
        iy0, ix0, m = r
        for yy, xx in zip(*np.nonzero(m)):
            for L in layers:
                if own[k][L, iy0 + yy, ix0 + xx] == net: out.add((L, iy0 + yy, ix0 + xx))
    if not out:   # pad smaller than a cell: nearest passable cells within 0.15 mm, stub added at commit
        r = mask_of(geom.buffer(0.15))
        if r is not None:
            iy0, ix0, m = r
            for yy, xx in zip(*np.nonzero(m)):
                for L in layers:
                    if own[k][L, iy0 + yy, ix0 + xx] == net: out.add((L, iy0 + yy, ix0 + xx))
    return out

nets = []
for net, items in terms.items():
    name = netname(net)
    if name in SKIPN: continue
    groups = [[it] for it in items if it[0] == "pad"]
    others = [it for it in items if it[0] != "pad"]
    changed = True
    while others and changed:
        changed = False
        for it in list(others):
            for gp in groups:
                if any(it[1].buffer(0.01).intersects(g[1]) for g in gp): gp.append(it); others.remove(it); changed = True; break
    # merge groups that already touch (e.g. pad + via + stub chains, multi-pad same copper)
    merged = []
    for gp in groups:
        for mg in merged:
            if any(a[1].buffer(0.01).intersects(c[1]) for a in gp for c in mg): mg.extend(gp); break
        else: merged.append(gp)
    if len(merged) < 2: continue
    w = TW; k = 0
    tcs = []
    for gp in merged:
        cs = set()
        for it in gp: cs |= cells_in(it[1], it[2], net, k)
        if not cs and k:   # fall back to narrow class
            for it in gp: cs |= cells_in(it[1], it[2], net, 0)
        tcs.append((cs, gp))
    bad = [gp[0][3] for cs, gp in tcs if not cs]
    if bad: print("no access cells", name, bad)
    tcs = [t for t in tcs if t[0]]
    if len(tcs) < 2: continue
    nets.append(dict(net=net, name=name, w=w, k=k, terms=tcs, path=[], cells=set()))
print("nets to route", len(nets), flush=True)

# ---- negotiated congestion ----
occ = np.zeros((NL, H, W), np.int16)
hist = np.ones((NL, H, W), np.float32)
LC = np.array([1.4, 1.0, 1.0, 1.1], np.float32)
VIA_C = 8.0
NB = [(0, 1, 1.0), (0, -1, 1.0), (1, 0, 1.0), (-1, 0, 1.0), (1, 1, 1.414), (1, -1, 1.414), (-1, 1, 1.414), (-1, -1, 1.414)]

def footprint(L, iy, ix, wide):
    if wide: return [(L, iy + a, ix + c) for a, c in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)) if 0 <= iy + a < H and 0 <= ix + c < W]
    return [(L, iy, ix)]
def via_fp(iy, ix):
    return [(L, iy + a, ix + c) for L in range(NL) for a in (-1, 0, 1) for c in (-1, 0, 1) if 0 <= iy + a < H and 0 <= ix + c < W]

def path_cells(path, wide):
    cs = set()
    for i, (L, iy, ix) in enumerate(path):
        cs.update(footprint(L, iy, ix, wide))
        if i:
            pL, py, px = path[i - 1]
            if pL != L: cs.update(via_fp(iy, ix))
            elif py != iy and px != ix: cs.update(footprint(L, py, ix, wide)); cs.update(footprint(L, iy, px, wide))
    return cs

def astar(nd, pres):
    net, k = nd["net"], nd["k"]
    vk = 1 if nd["w"] > TW else 0
    passable = own[k] == net
    passable |= own[k] == FREE
    vok = np.all((vown[vk] == FREE) | (vown[vk] == net), axis=0) | viaown[net] if net in viaown else np.all((vown[vk] == FREE) | (vown[vk] == net), axis=0)
    wide = nd["w"] > TW
    oa = occ.sum(axis=0).astype(np.float32)
    vocc = np.zeros_like(oa)
    for a in (-1, 0, 1):
        for c in (-1, 0, 1):
            vocc[max(0, a):H + min(0, a), max(0, c):W + min(0, c)] += oa[max(0, -a):H - max(0, a), max(0, -c):W - max(0, c)]
    cost = hist * (1.0 + pres * occ) * LC[:, None, None]
    tree = set(nd["terms"][0][0]); rest = [t[0] for t in nd["terms"][1:]]
    full = []
    while rest:
        tgt = set().union(*rest)
        tl = np.array([(c[1], c[2]) for c in tgt])
        def h(iy, ix): return float(np.min(np.abs(tl[:, 0] - iy) + np.abs(tl[:, 1] - ix))) * 0.75
        g = {}; prev = {}; pq = []
        for s in tree:
            if passable[s]: g[s] = 0.0; prev[s] = None; heapq.heappush(pq, (h(s[1], s[2]), 0.0, s))
        found = None; n = 0
        while pq:
            f, gc, s = heapq.heappop(pq)
            if gc > g.get(s, 1e18): continue
            if s in tgt: found = s; break
            n += 1
            if n > 400000: break
            L, iy, ix = s
            for dy, dx, c in NB:
                y, x = iy + dy, ix + dx
                if not (0 <= y < H and 0 <= x < W) or not passable[L, y, x]: continue
                if dy and dx and not (passable[L, iy, x] and passable[L, y, ix]): continue
                nc = gc + c * cost[L, y, x]
                if dy and dx: nc += 0.5 * (cost[L, iy, x] + cost[L, y, ix]) * 0.3
                ns = (L, y, x)
                if nc < g.get(ns, 1e18): g[ns] = nc; prev[ns] = s; heapq.heappush(pq, (nc + h(y, x), nc, ns))
            if vok[iy, ix]:
                vc = (1.0 if (net in viaown and viaown[net][iy, ix]) else VIA_C * (1.0 + pres * float(vocc[iy, ix])))
                for L2 in range(NL):
                    if L2 != L and passable[L2, iy, ix]:
                        nc = gc + vc; ns = (L2, iy, ix)
                        if nc < g.get(ns, 1e18): g[ns] = nc; prev[ns] = s; heapq.heappush(pq, (nc + h(iy, ix), nc, ns))
        if found is None:
            nd['partial'] = True
            return full if nd['name'] == 'GND' and full else None
        p = []; s = found
        while s is not None: p.append(s); s = prev[s]
        p = p[::-1]; full.append(p)
        hit = [t for t in rest if found in t][0]; rest.remove(hit)
        tree |= hit | set(p)
    return full

order = sorted(nets, key=lambda d: -len(d["terms"]))
t0 = time.time(); pres = 0.5
for it in range(ITERS):
    for nd in order:
        for c in nd["cells"]: occ[c] -= 1
        nd['partial'] = False
        res = astar(nd, pres)
        if res is None and nd["k"]:
            sv = (nd["w"], nd["k"]); nd["w"], nd["k"] = TW, 0
            res = astar(nd, pres)
            if res is None: nd["w"], nd["k"] = sv
        nd["path"] = res or []
        cs = set()
        for p in nd["path"]: cs |= path_cells(p, nd["w"] > TW)
        nd["cells"] = cs; nd["ok"] = res is not None and not (nd['partial'] and nd['name'] != 'GND')
        for c in cs: occ[c] += 1
    over = occ > 1
    novr = int(over.sum()); fails = [d["name"] for d in nets if not d["ok"] or d.get('partial')]
    bad = sorted({d["name"] for d in nets if any(occ[c] > 1 for c in d["cells"])})
    print(f"iter {it} overused {novr} nets_in_conflict {len(bad)} fails {fails} t={time.time()-t0:.0f}s", flush=True)
    np.save("/tmp/occ.npy", occ)
    import pickle; pickle.dump({d["name"]: list(d["cells"]) for d in nets}, open("/tmp/cells.pkl", "wb"))
    if novr == 0 and all(f == 'GND' for f in fails): break
    hist += over.astype(np.float32) * 0.4
    pres *= 1.3
    # route conflicting nets first next time
    order = sorted(nets, key=lambda d: (d["name"] not in bad, -len(d["terms"])))

# ---- commit (skip nets still in conflict: their later-placed copies are dropped) ----
dropped = []
final_occ = np.zeros((NL, H, W), np.int16)
for nd in sorted(nets, key=lambda d: -len(d["terms"])):
    if not nd["ok"] or any(final_occ[c] > 0 for c in nd["cells"]): dropped.append(nd["name"]); continue
    for c in nd["cells"]: final_occ[c] += 1
    ni = b.FindNet(nd["name"]); wide = nd["w"] > TW
    for p in nd["path"]:
        pts = [(L, *cxy(iy, ix)) for L, iy, ix in p]
        run = [pts[0]]
        def flush(run):
            if len(run) < 2: return
            simp = [run[0]]
            for q in range(1, len(run) - 1):
                a, c_, d = simp[-1], run[q], run[q + 1]
                if abs((c_[1] - a[1]) * (d[2] - c_[2]) - (c_[2] - a[2]) * (d[1] - c_[1])) > 1e-9: simp.append(c_)
            simp.append(run[-1])
            for a, d in zip(simp[:-1], simp[1:]):
                t = pcbnew.PCB_TRACK(b); t.SetLayer(LAY[a[0]]); t.SetWidth(MM(nd["w"])); t.SetNet(ni); t.SetLocked(True)
                t.SetStart(pcbnew.VECTOR2I(MM(a[1]), MM(a[2]))); t.SetEnd(pcbnew.VECTOR2I(MM(d[1]), MM(d[2]))); b.Add(t)
        for a, c_ in zip(pts[:-1], pts[1:]):
            if a[0] != c_[0]:
                flush(run); run = [c_]
                ia = p[pts.index(a)] if False else None
                gx, gy = int(round((a[1] - X0) / G)), int(round((a[2] - Y0) / G))
                if nd["net"] in viaown and viaown[nd["net"]][gy, gx]: continue
                v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(a[1]), MM(a[2])))
                v.SetWidth(MM(0.4 if wide else VD)); v.SetDrill(MM(0.2 if wide else 0.15))
                v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(ni); v.SetLocked(True); b.Add(v)
            else: run.append(c_)
        flush(run)
        # stubs from end cells to terminal copper centre if the cell is outside the copper
        for end in (p[0], p[-1]):
            L, iy, ix = end; x, y = cxy(iy, ix)
            for cs, gp in nd["terms"]:
                if end in cs:
                    for itm in gp:
                        if L in itm[2] and not itm[1].contains(Point(x, y)) and itm[1].distance(Point(x, y)) < 0.2:
                            c = itm[1].centroid
                            t = pcbnew.PCB_TRACK(b); t.SetLayer(LAY[L]); t.SetWidth(MM(min(nd["w"], 0.15))); t.SetNet(ni); t.SetLocked(True)
                            t.SetStart(pcbnew.VECTOR2I(MM(x), MM(y))); t.SetEnd(pcbnew.VECTOR2I(MM(c.x), MM(c.y))); b.Add(t)
                            break
print("DROPPED", dropped)
b.Save(dst)
