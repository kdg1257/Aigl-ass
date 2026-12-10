# Add GND vias that join separate GND copper components (fills on different layers).
import pcbnew,sys
from shapely.geometry import Polygon,Point,LineString,box
from shapely.strtree import STRtree
from shapely.prepared import prep
MM=pcbnew.FromMM
src,dst=sys.argv[1],sys.argv[2]
exec(open('gndcc.py').read().split("print(\"components\"")[0].replace("b=pcbnew.LoadBoard(sys.argv[1])","b=pcbnew.LoadBoard(src)"))
cid={}
for k,c in enumerate(cs):
    for i in c: cid[i]=k
main=0
# legality
other=[];holes=[];keep=[];gsmd=[]
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetDrillSize().x>0: holes.append(Point(p.GetPosition().x/1e6,p.GetPosition().y/1e6).buffer(p.GetDrillSize().x/2e6))
        for L in LAYS:
            if p.IsOnLayer(L):
                for q in pp(p,L):
                    if p.GetNetCode()!=g: other.append(q)
                    elif L==pcbnew.F_Cu and not (min(p.GetSize().x,p.GetSize().y)>=MM(0.7) and fp.GetReference().startswith('U')): gsmd.append(q)
for t in b.GetTracks():
    if t.GetClass()=='PCB_VIA':
        c=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6); holes.append(c.buffer(t.GetDrill()/2e6))
        if t.GetNetCode()!=g: other.append(c.buffer(t.GetWidth()/2e6))
    elif t.GetNetCode()!=g:
        s,e=t.GetStart(),t.GetEnd(); other.append(LineString([(s.x/1e6,s.y/1e6),(e.x/1e6,e.y/1e6)]).buffer(t.GetWidth()/2e6))
for z in b.Zones():
    if z.GetIsRuleArea() and z.GetDoNotAllowVias():
        o=z.Outline().Outline(0); keep.append(Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())]))
OT=STRtree(other); HT=STRtree(holes); GT=STRtree(gsmd) if gsmd else None
BOARDS=[box(3.0,7.0,91.0,18.0),box(3.0,20.0,26.0,31.5),box(29.0,20.0,52.0,31.5)]
added=[]
def legal(c,r=0.175):
    v=c.buffer(r)
    if not any(bx.buffer(-0.2-r).contains(c) for bx in BOARDS): return False
    if any(k.intersects(v) for k in keep): return False
    for i in HT.query(c.buffer(0.6)):
        if holes[i].distance(c)<0.25+0.075+0.001: return False
    if any(a.distance(c)<0.5 for a in added): return False
    for i in OT.query(v.buffer(0.12)):
        if other[i].distance(v)<0.102: return False
    if GT is not None:
        for i in GT.query(v):
            if gsmd[i].intersects(v): return False
    return True
fills=[(i,items[i]) for i in range(len(items)) if items[i][2].startswith('fill')]
FT=STRtree([it[1].buffer(-0.02) for i,it in fills])
fgeo=[it[1].buffer(-0.02) for i,it in fills]
# union-find over components
P=list(range(len(cs)))
def F(i):
    while P[i]!=i: P[i]=P[P[i]]; i=P[i]
    return i
# skip adapter boards: they are separate PCBs joined by wires
def onmain(k):
    xs=[items[i][1].bounds for i in cs[k]]; return min(x[1] for x in xs)<19
mains=[k for k in range(len(cs)) if onmain(k)]
print("main comps",len(mains))
for rnd in range(3):
    for k in mains:
        if F(k)==F(mains[0]) and rnd==0 and k!=mains[0]: continue
        if k==mains[0]: continue
        if F(k)==F(mains[0]): continue
        xs=[items[i][1].bounds for i in cs[k]]
        bb=(min(x[0] for x in xs),min(x[1] for x in xs),max(x[2] for x in xs),max(x[3] for x in xs))
        best=None
        x=bb[0]
        while x<=bb[2] and best is None:
            y=bb[1]
            while y<=bb[3]:
                c=Point(x,y)
                hit=[fills[j][0] for j in FT.query(c) if fgeo[j].contains(c)]
                comps=set(F(cid[i]) for i in hit)
                if F(k) in comps and len(comps)>1 and legal(c):
                    best=(c,comps); break
                y+=0.05
            x+=0.05
        if best is None: print("no bridge for comp",k,[round(v,2) for v in bb]); continue
        c,comps=best; added.append(c)
        v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(round(c.x,3)),MM(round(c.y,3)))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
        v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu); v.SetNet(b.FindNet('GND')); v.SetLocked(True); b.Add(v)
        cl=list(comps)
        for q in cl[1:]: P[F(q)]=F(cl[0])
        print("bridge comp",k,"at",round(c.x,2),round(c.y,2),"joins",len(comps))
print("unjoined",[k for k in mains if F(k)!=F(mains[0])])
b.Save(dst)
