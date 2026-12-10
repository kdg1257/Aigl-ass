import pcbnew,sys
from shapely.geometry import Point,LineString
b=pcbnew.LoadBoard(sys.argv[1])
seen={}; rm=[]
for t in b.GetTracks():
    if t.GetClass()=='PCB_VIA':
        k=(t.GetPosition().x,t.GetPosition().y,t.GetNetCode())
        if k in seen: rm.append(t)
        else: seen[k]=t
vias=[(Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6).buffer(t.GetWidth()/2e6),t.GetNetCode()) for t in b.GetTracks() if t.GetClass()=='PCB_VIA']
for t in b.GetTracks():
    if t.GetClass()=='PCB_VIA' or t.GetNetname()=='GND': continue
    g=LineString([(t.GetStart().x/1e6,t.GetStart().y/1e6),(t.GetEnd().x/1e6,t.GetEnd().y/1e6)]).buffer(t.GetWidth()/2e6)
    for v,n in vias:
        if n!=t.GetNetCode() and v.distance(g)<0.099: rm.append(t); print('rip',t.GetNetname(),t.GetLayerName()); break
for t in set(rm): b.Remove(t)
print('removed',len(set(rm)))
b.Save(sys.argv[2])
