import pcbnew,sys
from shapely.geometry import Polygon,Point
b=pcbnew.LoadBoard(sys.argv[1]); g=b.FindNet("GND").GetNetCode()
vias=[Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6) for t in b.GetTracks() if t.GetClass()=="PCB_VIA" and t.GetNetCode()==g]
thpads=[]
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetNetCode()==g: thpads.append((fp.GetReference(),p.GetNumber(),p.GetLayerSet().Contains(pcbnew.B_Cu) and p.GetLayerSet().Contains(pcbnew.F_Cu),Point(p.GetPosition().x/1e6,p.GetPosition().y/1e6)))
names={pcbnew.F_Cu:'F',pcbnew.In1_Cu:'In1',pcbnew.In2_Cu:'In2',pcbnew.B_Cu:'B'}
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g: continue
    for L in names:
        if not z.IsOnLayer(L): continue
        fpl=z.GetFilledPolysList(L)
        for i in range(fpl.OutlineCount()):
            o=fpl.Outline(i); poly=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
            nv=sum(1 for v in vias if poly.buffer(0.01).contains(v))
            pads=[f"{r}.{n}" for r,n,th,pt in thpads if poly.buffer(0.01).contains(pt)]
            if nv==0: print(names[L],round(poly.area,2),[round(x,2) for x in poly.bounds],pads)
