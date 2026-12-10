# Connect isolated GND F.Cu fill fragments: route a 0.2 mm F.Cu GND track from the fragment to
# connected GND copper or a legal via spot; signal F.Cu tracks on the way may be ripped (rerouted later by pf).
import pcbnew, sys, math, heapq
import numpy as np
from PIL import Image, ImageDraw
from shapely.geometry import Polygon, Point, LineString, box, MultiPolygon
from shapely.ops import unary_union
MM=pcbnew.FromMM
src,dst=sys.argv[1],sys.argv[2]; DRY=len(sys.argv)>3 and sys.argv[3]=="dry"
ONLYFR=[tuple(map(float,s.split(","))) for s in (sys.argv[4].split(";") if len(sys.argv)>4 else [])]
b=pcbnew.LoadBoard(src); pcbnew.ZONE_FILLER(b).Fill(b.Zones())
gnd=b.FindNet("GND"); g=gnd.GetNetCode()
F,I1,I2,B=pcbnew.F_Cu,pcbnew.In1_Cu,pcbnew.In2_Cu,pcbnew.B_Cu; LAYS=[F,I1,I2,B]
PROT={'GND','RF_ANT','RF_LNA','XTAL_P','XTAL_N'}
PWR={'3V3','VBAT','VSYS','VBUS','SW1','SW2','USB_DP','USB_DN','USBC_DP','USBC_DN','VDD_SPI'}
G=0.05; X0,Y0=3.0,7.0; W,H=int(88/G)+1,int(11/G)+1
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
def raster(geoms):
    im=Image.new('1',(W,H),0); d=ImageDraw.Draw(im)
    for gm in geoms:
        if gm.is_empty: continue
        for pg in (gm.geoms if hasattr(gm,'geoms') else [gm]):
            if pg.geom_type!='Polygon' or pg.is_empty: continue
            d.polygon([((x-X0)/G,(y-Y0)/G) for x,y in pg.exterior.coords],fill=1)
            for h in pg.interiors: d.polygon([((x-X0)/G,(y-Y0)/G) for x,y in h.coords],fill=0)
    return np.array(im,bool)
hardF=[]; softF=[]; anyL={L:[] for L in LAYS}; holes=[]; gpadsF=[]
for fp in b.GetFootprints():
    for pad in fp.Pads():
        if pad.GetDrillSize().x>0:
            p=pad.GetPosition(); holes.append(Point(p.x/1e6,p.y/1e6).buffer(pad.GetDrillSize().x/2e6))
        for L in LAYS:
            if pad.IsOnLayer(L):
                for q in pp(pad,L):
                    if pad.GetNetCode()!=g:
                        anyL[L].append(q)
                        if L==F: hardF.append(q)
                    elif L==F: gpadsF.append(q)
for t in b.GetTracks():
    nm=t.GetNetname()
    if t.GetClass()=="PCB_VIA":
        p=t.GetPosition(); c=Point(p.x/1e6,p.y/1e6); holes.append(c.buffer(t.GetDrill()/2e6))
        if t.GetNetCode()!=g:
            geo=c.buffer(t.GetWidth()/2e6)
            for L in LAYS: anyL[L].append(geo)
            (softF.append((geo,nm)) if (nm not in PROT and not prefan(t)) else hardF.append(geo))
    elif t.GetNetCode()!=g:
        s,e=t.GetStart(),t.GetEnd(); geo=LineString([(s.x/1e6,s.y/1e6),(e.x/1e6,e.y/1e6)]).buffer(t.GetWidth()/2e6)
        anyL[t.GetLayer()].append(geo)
        if t.GetLayer()==F: (softF.append((geo,nm)) if (nm not in PROT and not prefan(t)) else hardF.append(geo))
keepF=[]; keepV=[]
for z in b.Zones():
    if z.GetIsRuleArea():
        o=z.Outline().Outline(0); pg=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if z.GetDoNotAllowVias(): keepV.append(pg)
        if z.IsOnLayer(F): keepF.append(pg)
TH=0.1; CLR=0.1; E=TH+CLR+0.01
board=box(3.0,7.0,91.0,18.0)
edge=raster([box(0,0,100,40).difference(board.buffer(-(0.2+TH)))])
hard=raster([q.buffer(E) for q in hardF]+[h.buffer(0.2+TH) for h in holes]+[k.buffer(TH) for k in keepF])|edge
soft=raster([q.buffer(E) for q,n in softF if n not in PWR])
softp=raster([q.buffer(E) for q,n in softF if n in PWR])
VR=0.175
vbad=raster([q.buffer(VR+CLR+0.005) for L in LAYS for q in anyL[L]]+[h.buffer(VR+0.25+0.005) for h in holes]+[k.buffer(VR) for k in keepV]+[q.buffer(VR) for q in gpadsF])
vbad|=raster([box(0,0,100,40).difference(board.buffer(-(0.2+VR)))])
# fill fragments
vias=[Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6) for t in b.GetTracks() if t.GetClass()=="PCB_VIA" and t.GetNetCode()==g]
thg=[Point(p.GetPosition().x/1e6,p.GetPosition().y/1e6) for fp in b.GetFootprints() for p in fp.Pads() if p.GetNetCode()==g and p.GetDrillSize().x>0]
frags=[]
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetCode()!=g or not z.IsOnLayer(F): continue
    fpl=z.GetFilledPolysList(F)
    for i in range(fpl.OutlineCount()):
        o=fpl.Outline(i); pg=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if not board.contains(pg.centroid): continue
        conn=any(pg.buffer(0.01).contains(v) for v in vias+thg)
        frags.append((pg,conn))
connected=raster([pg.buffer(-TH) for pg,c in frags if c])
print("fragments",len(frags),"disconnected",sum(1 for f in frags if not f[1]))
newtracks=[]; newvias=[]; rip=set(); ripg=[]
SOFTC=40.0
NB=[(-1,0,1),(1,0,1),(0,-1,1),(0,1,1),(-1,-1,1.414),(-1,1,1.414),(1,-1,1.414),(1,1,1.414)]
for pg,c in frags:
    if c or pg.area<0.2: continue
    if ONLYFR and not any(pg.buffer(0.05).contains(Point(*q)) for q in ONLYFR): continue
    srcm=raster([pg.buffer(-0.02)])&~hard
    goal=connected|(~vbad)
    if not srcm.any(): print("no source", pg.bounds); continue
    dist=np.full((H,W),np.inf); prev={}
    pq=[]
    for y,x in zip(*np.nonzero(srcm)): dist[y,x]=0; pq.append((0.0,y,x))
    heapq.heapify(pq); end=None
    while pq:
        d,y,x=heapq.heappop(pq)
        if d>dist[y,x]: continue
        if goal[y,x] and (not srcm[y,x] or not vbad[y,x]): end=(y,x); break
        if d>4000: break
        for dy,dx,cst in NB:
            ny,nx=y+dy,x+dx
            if 0<=ny<H and 0<=nx<W and not hard[ny,nx]:
                nd=d+cst*(1+(SOFTC if soft[ny,nx] else 0)+(150.0 if softp[ny,nx] else 0))
                if nd<dist[ny,nx]: dist[ny,nx]=nd; prev[(ny,nx)]=(y,x); heapq.heappush(pq,(nd,ny,nx))
    if end is None: print("FAIL",[round(v,2) for v in pg.bounds]); continue
    path=[end]
    while path[-1] in prev: path.append(prev[path[-1]])
    pts=[(float(X0+x*G),float(Y0+y*G)) for y,x in path]
    ls=LineString(pts if len(pts)>1 else pts*2).simplify(0.02)
    hitg=[q for q,nm in softF if q.distance(ls)<TH+CLR]; hit=set(nm for q,nm in softF if q.distance(ls)<TH+CLR); ripg.extend(hitg)
    isvia=not connected[end]
    print([round(v,2) for v in pg.bounds],"len %.2f"%ls.length,"via" if isvia else "to-fill","rip",sorted(hit))
    rip|=hit
    if len(pts)>1: newtracks.append(ls)
    if isvia: newvias.append(pts[0])
    # update: new GND copper becomes connected target for later fragments
    connected|=raster([ls.buffer(0.02)]+([Point(pts[0]).buffer(VR)] if isvia else []))|raster([pg.buffer(-TH)])
print("RIP",sorted(rip))
if DRY: sys.exit()
for ls in newtracks:
    cs=list(ls.coords)
    for a,c2 in zip(cs,cs[1:]):
        t=pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(MM(a[0]),MM(a[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(c2[0]),MM(c2[1])))
        t.SetWidth(MM(2*TH)); t.SetLayer(F); t.SetNet(gnd); t.SetLocked(True); b.Add(t)
for p in newvias:
    v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(p[0]),MM(p[1]))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
    v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(F,B); v.SetNet(gnd); v.SetLocked(True); b.Add(v)
rm=[]
for t in b.GetTracks():
    if t.GetNetCode()==g or prefan(t): continue
    if t.GetClass()=='PCB_VIA': gg=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6).buffer(t.GetWidth()/2e6)
    elif t.GetLayer()==F: gg=LineString([(t.GetStart().x/1e6,t.GetStart().y/1e6),(t.GetEnd().x/1e6,t.GetEnd().y/1e6)]).buffer(t.GetWidth()/2e6)
    else: continue
    if any(r.intersects(gg) and r.symmetric_difference(gg).area<1e-6 for r in ripg): rm.append(t)
for t in rm: b.Remove(t)
print("tracks",len(newtracks),"vias",len(newvias),"removed",len(rm))
b.Save(dst)
