# Connect GND fill fragments with stitching vias; EP vias; leftover GND pad bridges.
import pcbnew, sys, math
from shapely.geometry import Polygon, Point, LineString, box
from shapely.strtree import STRtree
MM = pcbnew.FromMM
src, dst = sys.argv[1], sys.argv[2]
b = pcbnew.LoadBoard(src)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
LAYS = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
BOARDS = [box(3.0, 7.0, 91.0, 18.0), box(3.0, 20.0, 26.0, 31.5), box(29.0, 20.0, 52.0, 31.5)]
gnd = b.FindNet("GND"); g = gnd.GetNetCode()
def pad_polys(pad, L):
    ps = pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x / 1e6, ps.Outline(i).CPoint(j).y / 1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
other = {L: [] for L in LAYS}; holes = []; smd_gnd = []
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x > 0:
            p = pad.GetPosition(); holes.append(Point(p.x / 1e6, p.y / 1e6).buffer(pad.GetDrillSize().x / 2e6))
        for L in LAYS:
            if pad.IsOnLayer(L):
                for gg in pad_polys(pad, L):
                    if pad.GetNetCode() != g: other[L].append(gg)
                    else: smd_gnd.append(gg)
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA":
        p = t.GetPosition(); c = Point(p.x / 1e6, p.y / 1e6)
        holes.append(c.buffer(t.GetDrill() / 2e6))
        if t.GetNetCode() != g:
            for L in LAYS: other[L].append(c.buffer(t.GetWidth() / 2e6))
    elif t.GetNetCode() != g:
        s, e = t.GetStart(), t.GetEnd()
        other[t.GetLayer()].append(LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)]).buffer(t.GetWidth() / 2e6))
keep = []
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowVias():
        o = z.Outline().Outline(0); keep.append(Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())]))
trees = {L: STRtree(other[L]) for L in LAYS}
padtree = STRtree(smd_gnd)
added = []
def via_ok(c, r=0.175, allow_pad=False):
    v = c.buffer(r)
    if not any(bx.buffer(-0.2 - r).contains(c) for bx in BOARDS): return False
    if any(k.intersects(v) for k in keep): return False
    if any(h.distance(c) < 0.25 + 0.075 for h in holes): return False
    if any(a.distance(c) < 0.45 for a in added): return False
    for L in LAYS:
        for i in trees[L].query(v.buffer(0.15)):
            if other[L][i].distance(v) < 0.11: return False
    if not allow_pad:
        for i in padtree.query(v):
            if smd_gnd[i].intersects(v): return False
    return True
def add_via(c):
    v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(c.x), MM(c.y))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
    v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(gnd); b.Add(v)
    added.append(c); holes.append(c.buffer(0.075))
# 1) fragments of GND fills on each layer: put up to 2 vias in each fragment (largest-first sampling)
nfrag = 0
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode() != g: continue
    for L in LAYS:
        if not z.IsOnLayer(L): continue
        fp = z.GetFilledPolysList(L)
        for i in range(fp.OutlineCount()):
            o = fp.Outline(i)
            poly = Polygon([(o.CPoint(j).x / 1e6, o.CPoint(j).y / 1e6) for j in range(o.PointCount())])
            if poly.area < 0.3: continue
            nfrag += 1
            inner = poly.buffer(-0.2)
            if inner.is_empty: continue
            minx, miny, maxx, maxy = inner.bounds
            cnt = 0; want = 1 if poly.area < 8 else 2
            yy = miny
            pts = []
            x = minx
            while x <= maxx:
                y = miny
                while y <= maxy:
                    pts.append(Point(x, y)); y += 0.25
                x += 0.25
            # spread: sort by distance from fragment centroid alternately
            cen = poly.centroid
            pts.sort(key=lambda p: p.distance(cen))
            for p in pts:
                if cnt >= want: break
                if inner.contains(p) and via_ok(p):
                    add_via(p); cnt += 1
print("fragments", nfrag, "vias", len(added))
# 2) exposed pads with GND net that have no via: add vias inside EP (via-in-pad allowed for EP)
for ref in ("U6", "U4", "U9", "U5"):
    f = b.FindFootprintByReference(ref)
    for pad in f.Pads():
        if pad.GetNetCode() != g: continue
        sz = pad.GetSize()
        if min(sz.x, sz.y) < MM(0.7): continue
        pp = pad.GetPosition(); c0 = Point(pp.x / 1e6, pp.y / 1e6)
        poly = pad_polys(pad, pcbnew.F_Cu)[0]
        n = 0
        for dx in (0.0, -0.35, 0.35):
            for dy in (0.0, -0.5, 0.5):
                c = Point(c0.x + dx, c0.y + dy)
                if poly.buffer(-0.175).contains(c) and via_ok(c, allow_pad=True) and n < 2: add_via(c); n += 1
        print("EP vias", ref, n)
b.Save(dst)
print("total vias", len(added))
