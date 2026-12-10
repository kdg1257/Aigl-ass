# Add GND stitching vias next to GND pads that the pours did not reach.
import pcbnew, sys, re, math
from shapely.geometry import Polygon, Point, LineString, box
from shapely.strtree import STRtree
MM = pcbnew.FromMM
src, rpt, dst = sys.argv[1], sys.argv[2], sys.argv[3]
b = pcbnew.LoadBoard(src)
LAYS = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
BOARDS = [box(3.0, 7.0, 91.0, 18.0), box(3.0, 20.0, 26.0, 31.5), box(29.0, 20.0, 52.0, 31.5)]
gnd = b.FindNet("GND").GetNetCode()
def pad_polys(pad, L):
    ps = pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x / 1e6, ps.Outline(i).CPoint(j).y / 1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
geo = {L: [] for L in LAYS}; holes = []; gpads = {}
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x > 0:
            p = pad.GetPosition(); holes.append(Point(p.x / 1e6, p.y / 1e6).buffer(pad.GetDrillSize().x / 2e6))
        for L in LAYS:
            if pad.IsOnLayer(L):
                for g in pad_polys(pad, L):
                    geo[L].append((g, pad.GetNetCode(), True))
                    if pad.GetNetCode() == gnd and L == pcbnew.F_Cu: gpads[(fp.GetReference(), pad.GetNumber())] = (pad, g)
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); g = Point(p.x / 1e6, p.y / 1e6).buffer(t.GetWidth() / 2e6)
        for L in LAYS: geo[L].append((g, t.GetNetCode(), False))
        holes.append(Point(p.x / 1e6, p.y / 1e6).buffer(t.GetDrill() / 2e6))
    else:
        s, e = t.GetStart(), t.GetEnd()
        geo[t.GetLayer()].append((LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)]).buffer(t.GetWidth() / 2e6), t.GetNetCode(), False))
keep = []
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowVias():
        o = z.Outline().Outline(0); keep.append(Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())]))
# which pads are unconnected? parse DRC report lines mentioning GND pads
txt = open(rpt).read()
targets = set()
for it in re.split(r'\n(?=\[)', txt):
    if it.startswith('[unconnected_items') and '[GND]' in it:
        for m in re.finditer(r'Pad (\S+) \[GND\] of (\S+)', it): targets.add((m.group(2), m.group(1)))
print("unconnected GND pads", len(targets))
trees = {L: STRtree([g for g, n, _ in geo[L]]) for L in LAYS}
def ok_via(c, r=0.175):
    v = c.buffer(r)
    if not any(bx.buffer(-0.2 - r).contains(c) for bx in BOARDS): return False
    if any(k.intersects(v) for k in keep): return False
    for h in holes:
        if h.distance(c) < 0.25 + 0.075: return False
    for L in LAYS:
        for i in trees[L].query(v.buffer(0.12)):
            g, n, ispad = geo[L][i]
            if n != gnd and g.distance(v) < 0.105: return False
            if n == gnd and ispad and g.intersects(v): return False   # no via-in-pad
    return True
def ok_trk(ln, w=0.15):
    t = ln.buffer(w / 2)
    for i in trees[pcbnew.F_Cu].query(t.buffer(0.12)):
        g, n, _ = geo[pcbnew.F_Cu][i]
        if n != gnd and g.distance(t) < 0.105: return False
    return True
added = 0
for key in sorted(targets):
    if key not in gpads: continue
    pad, g = gpads[key]; c0 = g.centroid
    done = False
    for d in (0.0, 0.1, 0.2, 0.3, 0.45, 0.6, 0.8, 1.0, 1.2):
        for k in range(24):
            a = 2 * math.pi * k / 24
            # start from pad edge point in direction a
            far = Point(c0.x + 5 * math.cos(a), c0.y + 5 * math.sin(a))
            edge = g.exterior.intersection(LineString([c0, far]))
            if edge.is_empty: continue
            ep = edge if edge.geom_type == "Point" else list(edge.geoms)[0]
            c = Point(ep.x + (d + 0.18) * math.cos(a), ep.y + (d + 0.18) * math.sin(a))
            if not ok_via(c): continue
            ln = LineString([c0, c])
            if not ok_trk(ln): continue
            ni = b.FindNet("GND")
            v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(c.x), MM(c.y))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
            v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(ni); b.Add(v)
            t = pcbnew.PCB_TRACK(b); t.SetLayer(pcbnew.F_Cu); t.SetWidth(MM(0.15)); t.SetNet(ni)
            t.SetStart(pcbnew.VECTOR2I(MM(c0.x), MM(c0.y))); t.SetEnd(pcbnew.VECTOR2I(MM(c.x), MM(c.y))); b.Add(t)
            vg = c.buffer(0.175)
            for L in LAYS: geo[L].append((vg, gnd, False))
            geo[pcbnew.F_Cu].append((ln.buffer(0.075), gnd, False))
            trees = {L: STRtree([gg for gg, n, _ in geo[L]]) for L in LAYS}
            holes.append(c.buffer(0.075))
            added += 1; done = True; break
        if done: break
    if not done: print("no stitch for", key)
print("stitch vias", added)
b.Save(dst)
