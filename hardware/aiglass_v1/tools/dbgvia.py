import sys,re
src=open('zonestitch.py').read()
src=src.split("# 1) fragments")[0]
sys.argv=['x','out/r14.kicad_pcb','/dev/null']
exec(src)
from collections import Counter
def why(c,r=0.175):
    v=c.buffer(r)
    if not any(bx.buffer(-0.2-r).contains(c) for bx in BOARDS): return 'board'
    if any(k.intersects(v) for k in keep): return 'keep'
    if any(h.distance(c)<0.325 for h in holes): return 'hole'
    for L in LAYS:
        for i in trees[L].query(v.buffer(0.15)):
            if other[L][i].distance(v)<0.11: return 'cu%d'%L
    for i in padtree.query(v):
        if smd_gnd[i].intersects(v): return 'gndpad'
    return 'ok'
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g or not z.IsOnLayer(pcbnew.F_Cu): continue
    fpl=z.GetFilledPolysList(pcbnew.F_Cu)
    for i in range(fpl.OutlineCount()):
        o=fpl.Outline(i); poly=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if poly.area<5: continue
        inner=poly.buffer(-0.2); c=Counter()
        x0,y0,x1,y1=inner.bounds; x=x0
        while x<=x1:
            y=y0
            while y<=y1:
                p=Point(x,y)
                if inner.contains(p): c[why(p)]+=1
                y+=0.25
            x+=0.25
        print([round(q,1) for q in poly.bounds],dict(c))
