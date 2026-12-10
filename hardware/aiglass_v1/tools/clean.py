# Remove routing fragments not connected to any pad, and dangling track ends / single-layer vias.
import pcbnew, sys
from shapely.geometry import Polygon, Point, LineString
from shapely.strtree import STRtree
MM = pcbnew.FromMM
b = pcbnew.LoadBoard(sys.argv[1])
LAYS = [pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu]
def pad_polys(pad, L):
    ps = pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps, L, 0, MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x / 1e6, ps.Outline(i).CPoint(j).y / 1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
total = 0
for rnd in range(1):
    items = []   # (kind, obj, net, layers, geom, endpoints)
    for fp in b.GetFootprints():
        for pad in fp.Pads():
            if not pad.GetNetname(): continue
            for L in LAYS:
                if pad.IsOnLayer(L):
                    for g in pad_polys(pad, L): items.append(("pad", pad, pad.GetNetCode(), {L}, g, None))
    for t in b.GetTracks():
        if t.GetClass() == "PCB_VIA":
            p = t.GetPosition(); items.append(("via", t, t.GetNetCode(), set(LAYS), Point(p.x / 1e6, p.y / 1e6).buffer(t.GetWidth() / 2e6), None))
        else:
            s, e = t.GetStart(), t.GetEnd()
            ln = LineString([(s.x / 1e6, s.y / 1e6), (e.x / 1e6, e.y / 1e6)]) if s != e else Point(s.x / 1e6, s.y / 1e6)
            items.append(("trk", t, t.GetNetCode(), {t.GetLayer()}, ln.buffer(t.GetWidth() / 2e6), (Point(s.x / 1e6, s.y / 1e6), Point(e.x / 1e6, e.y / 1e6))))
    bynet = {}
    for i, it in enumerate(items): bynet.setdefault(it[2], []).append(i)
    remove = set()
    for net, idx in bynet.items():
        if net == b.FindNet("GND").GetNetCode(): continue
        geoms = [items[i][4] for i in idx]; tree = STRtree(geoms)
        adj = {i: set() for i in idx}
        for a_pos, i in enumerate(idx):
            for j_pos in tree.query(geoms[a_pos]):
                j = idx[j_pos]
                if j == i: continue
                if items[i][3] & items[j][3] and geoms[a_pos].intersects(items[j][4]): adj[i].add(j)
        # components without pads
        seen = set()
        for i in idx:
            if i in seen: continue
            comp = []; st = [i]; seen.add(i)
            while st:
                k = st.pop(); comp.append(k)
                for j in adj[k]:
                    if j not in seen: seen.add(j); st.append(j)
            if not any(items[k][0] == "pad" for k in comp): remove.update(comp)
        # dangling track ends (an endpoint touching nothing else on its layer) and vias touching <2 items
        for i in idx:
            kind = items[i][0]
            if kind == "trk":
                for ep in items[i][5]:
                    touch = [j for j in adj[i] if items[j][4].distance(ep) < 1e-4]
                    if not touch: remove.add(i)
            elif kind == "via":
                if len(adj[i]) < 2 and not items[i][1].IsLocked() or len(adj[i]) == 0: remove.add(i)
    if not remove: break
    for i in remove: b.Remove(items[i][1])
    total += len(remove); print("round", rnd, "removed", len(remove))
print("total removed", total)
b.Save(sys.argv[2])
