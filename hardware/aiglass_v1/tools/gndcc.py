import pcbnew,sys,os
IGN=os.environ.get('IGN')
BR=set()
if os.path.exists('/tmp/bridges.txt'):
    BR={tuple(map(float,l.split())) for l in open('/tmp/bridges.txt') if l.strip()}
from shapely.geometry import Polygon,Point,LineString
from shapely.strtree import STRtree
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1]); pcbnew.ZONE_FILLER(b).Fill(b.Zones())
g=b.FindNet('GND').GetNetCode()
LAYS=[pcbnew.F_Cu,pcbnew.In1_Cu,pcbnew.In2_Cu,pcbnew.B_Cu]; LN={pcbnew.F_Cu:'F',pcbnew.In1_Cu:'In1',pcbnew.In2_Cu:'In2',pcbnew.B_Cu:'B'}
items=[]
def pp(pad,L):
    ps=pcbnew.SHAPE_POLY_SET(); pad.TransformShapeToPolygon(ps,L,0,MM(0.005))
    return [Polygon([(ps.Outline(i).CPoint(j).x/1e6,ps.Outline(i).CPoint(j).y/1e6) for j in range(ps.Outline(i).PointCount())]) for i in range(ps.OutlineCount())]
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetNetCode()!=g: continue
        for L in LAYS:
            if p.IsOnLayer(L):
                for q in pp(p,L): items.append((L,q,fp.GetReference()+'.'+p.GetNumber()))
for t in b.GetTracks():
    if t.GetNetCode()!=g: continue
    if IGN and t.IsLocked() and (t.GetWidth()==MM(0.12) or (t.GetClass()=='PCB_VIA' and (round(t.GetPosition().x/1e6,2),round(t.GetPosition().y/1e6,2)) in BR)): continue
    if t.GetClass()=='PCB_VIA':
        c=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6).buffer(t.GetWidth()/2e6)
        for L in LAYS: items.append((L,c,'via@%.2f,%.2f'%(t.GetPosition().x/1e6,t.GetPosition().y/1e6)))
    else:
        s,e=t.GetStart(),t.GetEnd(); items.append((t.GetLayer(),LineString([(s.x/1e6,s.y/1e6),(e.x/1e6,e.y/1e6)]).buffer(t.GetWidth()/2e6),'trk'))
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g: continue
    for L in LAYS:
        if not z.IsOnLayer(L): continue
        fpl=pcbnew.SHAPE_POLY_SET(z.GetFilledPolysList(L)); fpl.Unfracture(pcbnew.SHAPE_POLY_SET.PM_FAST)
        for i in range(fpl.OutlineCount()):
            o=fpl.Outline(i); hs=[]
            for h in range(fpl.HoleCount(i)):
                hh=fpl.Hole(i,h); hs.append([(hh.CPoint(j).x/1e6,hh.CPoint(j).y/1e6) for j in range(hh.PointCount())])
            pg=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())],hs).buffer(0)
            items.append((L,pg,'fill%s'%LN[L]))
par=list(range(len(items)))
def f(i):
    while par[i]!=i: par[i]=par[par[i]]; i=par[i]
    return i
# vias: same via string across layers -> union
byname={}
for i,it in enumerate(items):
    if it[2].startswith('via@'): byname.setdefault(it[2],[]).append(i)
for v in byname.values():
    for i in v[1:]: par[f(i)]=f(v[0])
padn={}
for i,it in enumerate(items):
    if not it[2].startswith(('via','trk','fill')): padn.setdefault(it[2]+'%d'%id(0),[]).append(i)
# THT pads on multiple layers: same name + same centroid
pk={}
for i,it in enumerate(items):
    if not it[2].startswith(('via','trk','fill')): pk.setdefault((it[2],round(it[1].centroid.x,2),round(it[1].centroid.y,2)),[]).append(i)
for v in pk.values():
    for i in v[1:]: par[f(i)]=f(v[0])
for L in LAYS:
    idx=[i for i,it in enumerate(items) if it[0]==L]; geo=[items[i][1] for i in idx]; tr=STRtree(geo)
    for a,i in enumerate(idx):
        for bq in tr.query(geo[a]):
            j=idx[bq]
            if j>i and geo[a].intersects(items[j][1]): par[f(i)]=f(j)
comp={}
for i,it in enumerate(items): comp.setdefault(f(i),[]).append(i)
cs=sorted(comp.values(),key=len,reverse=True)
print("components",len(cs))
for c in cs[1:]:
    names=sorted(set(items[i][2] for i in c if not items[i][2].startswith(('trk','fill'))))
    xs=[items[i][1].bounds for i in c]
    bb=(min(x[0] for x in xs),min(x[1] for x in xs),max(x[2] for x in xs),max(x[3] for x in xs))
    print(len(c),[round(v,2) for v in bb],names[:10],sorted(set(items[i][2] for i in c if items[i][2].startswith('fill'))))
