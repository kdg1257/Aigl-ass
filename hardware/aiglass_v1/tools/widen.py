# Widen power-net tracks as far as clearance allows (post-route).
import pcbnew, sys
from shapely.geometry import Polygon, Point, LineString, box
from shapely.strtree import STRtree
MM = pcbnew.FromMM
src, dst = sys.argv[1], sys.argv[2]
b = pcbnew.LoadBoard(src)
TARGET = {"RF_LNA": 0.3, "RF_ANT": 0.3, "VBAT": 0.3, "VSYS": 0.3, "3V3": 0.3, "VBUS": 0.3, "SW1": 0.3, "SW2": 0.3, "GND": 0.3,
          "CAM_AVDD": 0.2, "CAM_DVDD": 0.2, "VDD_SPI": 0.2, "SPK_P": 0.2, "SPK_N": 0.2,
          "A_O3V3": 0.2, "B_O3V3": 0.2, "A_VCC": 0.2, "B_VCC": 0.2}
CL = 0.1
BOARDS = [box(3.0, 7.0, 91.0, 18.0), box(3.0, 20.0, 26.0, 31.5), box(29.0, 20.0, 52.0, 31.5)]
LAYS = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
items = {L: [] for L in LAYS}     # (geom, net, obj)
holes = []
def pad_polys(pad, L):
    ps = pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x / 1e6, ps.Outline(i).CPoint(j).y / 1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x > 0:
            p = pad.GetPosition(); holes.append(Point(p.x / 1e6, p.y / 1e6).buffer(pad.GetDrillSize().x / 2e6))
        for L in LAYS:
            if pad.IsOnLayer(L):
                for g in pad_polys(pad, L): items[L].append([g, pad.GetNetCode(), None])
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); g = Point(p.x / 1e6, p.y / 1e6).buffer(t.GetWidth() / 2e6)
        for L in LAYS: items[L].append([g, t.GetNetCode(), None])
        holes.append(Point(p.x / 1e6, p.y / 1e6).buffer(t.GetDrill() / 2e6))
    else:
        s, e = t.GetStart(), t.GetEnd()
        ln = LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)])
        items[t.GetLayer()].append([ln.buffer(t.GetWidth() / 2e6), t.GetNetCode(), t, ln])
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowTracks():
        o = z.Outline().Outline(0); poly = Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())])
        for L in LAYS: items[L].append([poly, -99, None])
edges = [bx.exterior for bx in BOARDS]
nw = 0
for L in LAYS:
    lst = items[L]
    for it in lst:
        t = it[2]
        if t is None: continue
        name = t.GetNetname(); tw = TARGET.get(name)
        if not tw: continue
        ln = it[3]; net = it[1]
        d = min([g.distance(ln) for g, n, *_ in lst if n != net and g.distance(ln) < 1.0] + [1.0])
        dh = min([h.distance(ln) for h in holes if h.distance(ln) < 1.0] + [1.0])
        de = min(e.distance(ln) for e in edges)
        w = min(tw, 2 * (d - CL - 0.005), 2 * (dh - 0.2 - 0.005), 2 * (de - 0.2 - 0.005))
        w = round(int(w / 0.01) * 0.01, 2)
        if w > t.GetWidth() / 1e6 + 0.005:
            t.SetWidth(MM(w)); it[0] = ln.buffer(w / 2); nw += 1
print("widened", nw)
b.Save(dst)
