# via-in-pad for given GND pads (ref.pad): pick spot inside pad with best clearance on all layers
import pcbnew,sys
from shapely.geometry import Point,LineString,Polygon
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1]); dst=sys.argv[2]; want=sys.argv[3].split(',')
g=b.FindNet('GND').GetNetCode()
LAYS=[pcbnew.F_Cu,pcbnew.In1_Cu,pcbnew.In2_Cu,pcbnew.B_Cu]
cu={L:[] for L in LAYS}; holes=[]
def pp(pad,L):
    ps=pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps,L,0,MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x/1e6,ps.Outline(i).CPoint(j).y/1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x>0: holes.append(Point(pad.GetPosition().x/1e6,pad.GetPosition().y/1e6).buffer(pad.GetDrillSize().x/2e6))
        if pad.GetNetCode()==g: continue
        for L in LAYS:
            if pad.IsOnLayer(L): cu[L]+=pp(pad,L)
for t in b.GetTracks():
    if t.GetClass()=='PCB_VIA':
        c=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6); holes.append(c.buffer(t.GetDrill()/2e6))
        if t.GetNetCode()!=g:
            for L in LAYS: cu[L].append(c.buffer(t.GetWidth()/2e6))
    elif t.GetNetCode()!=g:
        cu[t.GetLayer()].append(LineString([(t.GetStart().x/1e6,t.GetStart().y/1e6),(t.GetEnd().x/1e6,t.GetEnd().y/1e6)]).buffer(t.GetWidth()/2e6))
for w in want:
    r,n=w.split('.'); pad=[p for p in b.FindFootprintByReference(r).Pads() if p.GetNumber()==n][0]
    poly=pp(pad,pcbnew.F_Cu)[0]; best=None
    x0,y0,x1,y1=poly.bounds
    for i in range(41):
        for j in range(41):
            c=Point(x0+(x1-x0)*i/40,y0+(y1-y0)*j/40)
            if c.y<7.0+0.2+0.175 or c.y>18-0.375: continue
            v=c.buffer(0.175)
            m=min([q.distance(v) for L in LAYS for q in cu[L] if q.distance(v)<1]+[1])
            hm=min([h.distance(c)-0.25 for h in holes if h.distance(c)<1]+[1])
            s=min(m-0.1,hm-0.175)
            if best is None or s>best[0]: best=(s,c)
    print(w,round(best[0],3),round(best[1].x,3),round(best[1].y,3))
    if best[0]>=0.005:
        v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(round(best[1].x,3)),MM(round(best[1].y,3)))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
        v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu); v.SetNet(b.FindNet('GND')); v.SetLocked(True); b.Add(v)
b.Save(dst)
