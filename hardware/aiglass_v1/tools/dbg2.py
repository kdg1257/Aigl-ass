import sys
src=open('zonestitch.py').read().split("# 1) fragments")[0]
sys.argv=['x','out/r14.kicad_pcb','/dev/null']
exec(src)
vias=[Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6) for t in b.GetTracks() if t.GetClass()=="PCB_VIA" and t.GetNetCode()==g]
def score(c,r=0.175):
    v=c.buffer(r)
    if not any(bx.buffer(-0.2-r).contains(c) for bx in BOARDS): return None
    if any(k.intersects(v) for k in keep): return None
    if any(h.distance(c)<0.325 for h in holes): return None
    for i in padtree.query(v):
        if smd_gnd[i].intersects(v): return None
    m=9; ml=None
    for L in LAYS:
        for i in trees[L].query(v.buffer(0.3)):
            d=other[L][i].distance(v)
            if d<m: m=d; ml=L
    return m,ml
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g or not z.IsOnLayer(pcbnew.F_Cu): continue
    fpl=z.GetFilledPolysList(pcbnew.F_Cu)
    for i in range(fpl.OutlineCount()):
        o=fpl.Outline(i); poly=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if poly.area<0.25 or any(poly.buffer(0.01).contains(v) for v in vias): continue
        inner=poly.buffer(-0.2); best=(-1,None,None)
        x0,y0,x1,y1=inner.bounds; x=x0
        while x<=x1:
            y=y0
            while y<=y1:
                p=Point(x,y)
                if inner.contains(p):
                    s=score(p)
                    if s and s[0]>best[0]: best=(s[0],s[1],(round(x,2),round(y,2)))
                y+=0.05
            x+=0.05
        print([round(q,1) for q in poly.bounds],round(poly.area,2),best)
