import pcbnew,sys
from shapely.geometry import Polygon,LineString,Point
b=pcbnew.LoadBoard(sys.argv[1])
f=b.FindFootprintByReference('C12')
pads=[p for p in f.Pads()]
pv=[p for p in pads if p.GetNetname()=='VBUS'][0]
# rip VBUS F.Cu segments chained from the C12 VBUS pad until a junction
P=pv.GetPosition(); pts={(P.x,P.y)}; rm=[]
changed=True
while changed:
    changed=False
    for t in b.GetTracks():
        if t.GetNetname()!='VBUS' or t in rm or t.GetClass()=='PCB_VIA': continue
        s=(t.GetStart().x,t.GetStart().y); e=(t.GetEnd().x,t.GetEnd().y)
        near=lambda q: any(abs(q[0]-a)<500000 and abs(q[1]-c)<500000 for a,c in pts)
        if near(s) or near(e):
            if len(rm)<int(sys.argv[3]): rm.append(t); pts|={s,e}; changed=True
for t in rm: print('rip',t.GetStart().x/1e6,t.GetStart().y/1e6,t.GetEnd().x/1e6,t.GetEnd().y/1e6); b.Remove(t)
f.SetOrientationDegrees(180)
b.Save(sys.argv[2])
