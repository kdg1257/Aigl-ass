# For GND F.Cu fragments with no via: pick via spot blocked only by inner-layer tracks; add via; rip those nets.
import pcbnew, sys
from shapely.geometry import Polygon, Point, LineString, box
from shapely.strtree import STRtree
MM=pcbnew.FromMM
src,dst=sys.argv[1],sys.argv[2]; DRY=len(sys.argv)>3 and sys.argv[3]=='dry'
ONLY=[tuple(map(float,q.split(','))) for q in (sys.argv[4].split(';') if len(sys.argv)>4 else [])]
b=pcbnew.LoadBoard(src); pcbnew.ZONE_FILLER(b).Fill(b.Zones())
gnd=b.FindNet("GND"); g=gnd.GetNetCode()
LAYS=[pcbnew.F_Cu,pcbnew.In1_Cu,pcbnew.In2_Cu,pcbnew.B_Cu]
BOARDS=[box(3.0,7.0,91.0,18.0),box(3.0,20.0,26.0,31.5),box(29.0,20.0,52.0,31.5)]
u1=b.FindFootprintByReference("U1").GetPosition()
def prefan(t):
    p=t.GetPosition() if t.GetClass()=="PCB_VIA" else t.GetStart()
    q=t.GetPosition() if t.GetClass()=="PCB_VIA" else t.GetEnd()
    d=max(abs(p.x-u1.x),abs(p.y-u1.y),abs(q.x-u1.x),abs(q.y-u1.y))/1e6
    if t.GetClass()=="PCB_VIA": return d<3.0 or (abs(p.x-u1.x)<1.3e6 and abs(p.y-u1.y)<1.3e6)
    return d<3.6 and t.GetLength()/1e6<0.9 and t.GetWidth()<130000
def pp(pad,L):
    ps=pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps,L,0,MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x/1e6,ps.Outline(i).CPoint(j).y/1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
PROT={'3V3','VBAT','VSYS','VBUS','SW1','SW2','RF_ANT','RF_LNA','GND'}
hard=[]; holes=[]; soft=[]  # soft: (geom, netname) inner tracks rip-able
gpads=[]
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x>0:
            p=pad.GetPosition(); holes.append(Point(p.x/1e6,p.y/1e6).buffer(pad.GetDrillSize().x/2e6))
        for L in LAYS:
            if pad.IsOnLayer(L):
                for q in pp(pad,L):
                    (hard if pad.GetNetCode()!=g else (None if min(pad.GetSize().x,pad.GetSize().y)>=MM(0.7) and pad.GetAttribute()==pcbnew.PAD_ATTRIB_SMD and fp.GetReference().startswith('U') else gpads)).append(q) if not (pad.GetNetCode()==g and min(pad.GetSize().x,pad.GetSize().y)>=MM(0.7) and fp.GetReference().startswith('U')) else None
for t in b.GetTracks():
    if t.GetClass()=="PCB_VIA":
        p=t.GetPosition(); c=Point(p.x/1e6,p.y/1e6); holes.append(c.buffer(t.GetDrill()/2e6))
        if t.GetNetCode()!=g: (soft.append((c.buffer(t.GetWidth()/2e6),t.GetNetname())) if not prefan(t) and t.GetNetname() not in PROT else hard.append(c.buffer(t.GetWidth()/2e6)))
    elif t.GetNetCode()!=g:
        s,e=t.GetStart(),t.GetEnd(); geo=LineString([(s.x/1e6,s.y/1e6),(e.x/1e6,e.y/1e6)]).buffer(t.GetWidth()/2e6)
        if t.GetLayer() in (pcbnew.In1_Cu,pcbnew.In2_Cu) and not prefan(t) and t.GetNetname() not in PROT: soft.append((geo,t.GetNetname()))
        else: hard.append(geo)
keep=[]
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowVias():
        o=z.Outline().Outline(0); keep.append(Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())]))
HT=STRtree(hard); ST=STRtree([s[0] for s in soft]); GT=STRtree(gpads)
vias=[Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6) for t in b.GetTracks() if t.GetClass()=="PCB_VIA" and t.GetNetCode()==g]
added=[]; rip=set()
def cand(c,r=0.175):
    v=c.buffer(r)
    if not any(bx.buffer(-0.2-r).contains(c) for bx in BOARDS): return None
    if any(k.intersects(v) for k in keep): return None
    if any(h.distance(c)<0.325 for h in holes) or any(a.distance(c)<0.5 for a in added): return None
    for i in HT.query(v.buffer(0.12)):
        if hard[i].distance(v)<0.105: return None
    for i in GT.query(v):
        if gpads[i].intersects(v): return None
    ns=set(i for i in ST.query(v.buffer(0.12)) if soft[i][0].distance(v)<0.105)
    return ns
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g or not z.IsOnLayer(pcbnew.F_Cu): continue
    fpl=z.GetFilledPolysList(pcbnew.F_Cu)
    for i in range(fpl.OutlineCount()):
        o=fpl.Outline(i); poly=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if poly.area<0.2 or any(poly.buffer(0.01).contains(v) for v in vias): continue
        best=None; x0,y0,x1,y1=poly.bounds; cen=poly.centroid; x=x0
        while x<=x1:
            y=y0
            while y<=y1:
                p=Point(x,y)
                if poly.contains(p):
                    ns=cand(p)
                    if ns is not None:
                        k=(len(ns),p.distance(cen))
                        if best is None or k<best[0]: best=(k,p,ns)
                y+=0.05
            x+=0.05
        print([round(q,1) for q in poly.bounds],round(poly.area,2),None if best is None else ((round(best[1].x,2),round(best[1].y,2)),sorted(set(soft[i][1] for i in best[2]))))
        if best and len(set(soft[i][1] for i in best[2]))<=1 and (not ONLY or any(poly.buffer(0.05).contains(Point(*q)) for q in ONLY)):
            added.append(best[1]); rip|=best[2]
print("RIP",sorted(set(soft[i][1] for i in rip)))
if DRY: sys.exit()
for c in added:
    v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(round(c.x,3)),MM(round(c.y,3)))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
    v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu); v.SetNet(gnd); v.SetLocked(True); b.Add(v)
rg=[soft[i][0] for i in rip]
rm=[]
for t in b.GetTracks():
    if t.GetNetCode()==g or prefan(t) or t.GetLayer() not in (pcbnew.In1_Cu,pcbnew.In2_Cu) and t.GetClass()!='PCB_VIA': continue
    if t.GetClass()=='PCB_VIA': gg=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6).buffer(t.GetWidth()/2e6)
    else: gg=LineString([(t.GetStart().x/1e6,t.GetStart().y/1e6),(t.GetEnd().x/1e6,t.GetEnd().y/1e6)]).buffer(t.GetWidth()/2e6)
    if any(gg.equals_exact(r,1e-6) or gg.symmetric_difference(r).area<1e-6 for r in rg if r.intersects(gg)): rm.append(t)
for t in rm: b.Remove(t)
print("vias",len(added),"removed",len(rm))
b.Save(dst)
