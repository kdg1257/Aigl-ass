# Join separate GND copper components with GND tracks (+vias) using a 4-layer grid Dijkstra.
import pcbnew,sys,heapq,math,os
import numpy as np
from PIL import Image, ImageDraw
from shapely.geometry import Polygon,Point,LineString,box
src,dst=sys.argv[1],sys.argv[2]
NBR=int(sys.argv[3]) if len(sys.argv)>3 else 1     # bridges per component
exec(open('gndcc.py').read().split("print(\"components\"")[0].replace("b=pcbnew.LoadBoard(sys.argv[1])","b=pcbnew.LoadBoard(src)"))
MM=pcbnew.FromMM
G=0.05; X0,Y0=3.0,7.0; W,H=int(88/G)+1,int(11/G)+1
TW=float(os.environ.get("TW","0.15")); HW=TW/2; CL=0.1; VR=0.175
def raster(geoms):
    out=np.zeros((H,W),bool)
    for gm in geoms:
        if gm.is_empty: continue
        for pg in (gm.geoms if hasattr(gm,'geoms') else [gm]):
            if pg.geom_type!='Polygon' or pg.is_empty: continue
            x0,y0,x1,y1=pg.bounds
            ix0=max(0,int((x0-X0)/G)-1); iy0=max(0,int((y0-Y0)/G)-1); ix1=min(W,int((x1-X0)/G)+2); iy1=min(H,int((y1-Y0)/G)+2)
            if ix1<=ix0 or iy1<=iy0: continue
            im=Image.new('1',(ix1-ix0,iy1-iy0),0); d=ImageDraw.Draw(im)
            d.polygon([((x-X0)/G-ix0,(y-Y0)/G-iy0) for x,y in pg.exterior.coords],fill=1)
            for h in pg.interiors: d.polygon([((x-X0)/G-ix0,(y-Y0)/G-iy0) for x,y in h.coords],fill=0)
            out[iy0:iy1,ix0:ix1]|=np.array(im,bool)
    return out
board=box(3.0,7.0,91.0,18.0)
other={L:[] for L in LAYS}; holes=[]; gsmd=[]; keepV=[]; keepT={L:[] for L in LAYS}
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetDrillSize().x>0: holes.append(Point(p.GetPosition().x/1e6,p.GetPosition().y/1e6).buffer(p.GetDrillSize().x/2e6))
        for L in LAYS:
            if p.IsOnLayer(L):
                for q in pp(p,L):
                    if p.GetNetCode()!=g: other[L].append(q)
                    elif L==pcbnew.F_Cu and not (min(p.GetSize().x,p.GetSize().y)>=MM(0.7) and fp.GetReference().startswith('U')): gsmd.append(q)
u1=b.FindFootprintByReference("U1").GetPosition()
def prefan(t):
    p=t.GetPosition() if t.GetClass()=="PCB_VIA" else t.GetStart()
    q=t.GetPosition() if t.GetClass()=="PCB_VIA" else t.GetEnd()
    d=max(abs(p.x-u1.x),abs(p.y-u1.y),abs(q.x-u1.x),abs(q.y-u1.y))/1e6
    if t.GetClass()=="PCB_VIA": return d<3.0 or (abs(p.x-u1.x)<1.3e6 and abs(p.y-u1.y)<1.3e6)
    return d<3.6 and t.GetLength()/1e6<0.9 and t.GetWidth()<130000
SOFTON=os.environ.get('SOFT')
PROT=set(os.environ.get('NORIP','').split(','))|set(os.environ.get('PROTSET','3V3,VBAT,VSYS,VBUS,SW1,SW2').split(','))|{'RF_ANT','RF_LNA','USB_DP','USB_DN','USBC_DP','USBC_DN','XTAL_P','XTAL_N','VDD_SPI'}
softI={L:[] for L in LAYS}; softG={L:[] for L in LAYS}
for t in b.GetTracks():
    sf=SOFTON and t.GetNetCode()!=g and t.GetNetname() not in PROT and not prefan(t)
    if t.GetClass()=='PCB_VIA':
        c=Point(t.GetPosition().x/1e6,t.GetPosition().y/1e6)
        if t.GetNetCode()!=g:
            for L in LAYS:
                (softG[L].append(c.buffer(t.GetWidth()/2e6)) or softI[L].append(t)) if sf else other[L].append(c.buffer(t.GetWidth()/2e6))
        if not sf: holes.append(c.buffer(t.GetDrill()/2e6))
    elif t.GetNetCode()!=g:
        s_,e_=t.GetStart(),t.GetEnd(); geo=LineString([(s_.x/1e6,s_.y/1e6),(e_.x/1e6,e_.y/1e6)]).buffer(t.GetWidth()/2e6)
        (softG[t.GetLayer()].append(geo) or softI[t.GetLayer()].append(t)) if sf else other[t.GetLayer()].append(geo)
for z in b.Zones():
    if z.GetIsRuleArea():
        o=z.Outline().Outline(0); pg=Polygon([(o.CPoint(j).x/1e6,o.CPoint(j).y/1e6) for j in range(o.PointCount())])
        if z.GetDoNotAllowVias(): keepV.append(pg)
        if z.GetDoNotAllowTracks():
            for L in LAYS:
                if z.IsOnLayer(L): keepT[L].append(pg)
outside=lambda r: box(0,0,100,40).difference(board.buffer(-(0.2+r)))
blockT=np.stack([raster([q.buffer(HW+CL+0.035) for q in other[L]]+[h.buffer(0.2+HW+0.035) for h in holes]+[k.buffer(HW) for k in keepT[L]]+[outside(HW)]) for L in LAYS])
blockV=raster([q.buffer(VR+CL+0.01) for L in LAYS for q in other[L]]+[h.buffer(VR+0.25+0.01) for h in holes]+[k.buffer(VR) for k in keepV]+[q.buffer(VR) for q in gsmd]+[outside(VR)])
softT=np.stack([raster([q.buffer(HW+CL+0.035) for q in softG[L]]) for L in LAYS])
softV=raster([q.buffer(VR+CL+0.01) for L in LAYS for q in softG[L]])
SC=60.0
cid={}
for k,c in enumerate(cs):
    for i in c: cid[i]=k
def onmain(k): return min(items[i][1].bounds[1] for i in cs[k])<19
mains=[k for k in range(len(cs)) if onmain(k)]
P=list(range(len(cs)))
def F(i):
    while P[i]!=i: P[i]=P[P[i]]; i=P[i]
    return i
# label rasters per layer: component id of copper (eroded a bit so path endpoints are inside)
lab=np.full((4,H,W),-1,np.int32)
for li,L in enumerate(LAYS):
    for k in mains:
        geo=[items[i][1].buffer(-0.03) for i in cs[k] if items[i][0]==L]
        m=raster(geo); lab[li][m]=k
newT=[]; newV=[]; pathgeo=[]
NB=[(-1,0,1),(1,0,1),(0,-1,1),(0,1,1),(-1,-1,1.414),(-1,1,1.414),(1,-1,1.414),(1,1,1.414)]
VC=25.0
def route(k,ban=None):
    root=F(k)
    L2=np.where(lab>=0, np.array([F(v) for v in range(len(cs))]+[-1])[lab], -1)
    srcm=(L2==root)&~blockT&~softT; tgt=(L2>=0)&(L2!=root)&~blockT&~softT
    if os.environ.get('TGT0'): tgt=(L2==F(mains[0]))&~blockT&~softT
    if ban is not None:
        tgt&=~ban[None]
    bT=blockT|(ban[None] if ban is not None else False); bV=blockV|(ban if ban is not None else False)
    dist={}; prev={}; pq=[]
    for li,y,x in zip(*np.nonzero(srcm)):
        dist[(li,y,x)]=0.0; pq.append((0.0,li,y,x))
    heapq.heapify(pq); end=None; n=0
    while pq:
        d,li,y,x=heapq.heappop(pq)
        if d>dist.get((li,y,x),1e18): continue
        if tgt[li,y,x]: end=(li,y,x); break
        n+=1
        if n>2_500_000: break
        ins=srcm[li,y,x]
        for dy,dx,c in NB:
            ny,nx=y+dy,x+dx
            if not(0<=ny<H and 0<=nx<W): continue
            if bT[li,ny,nx] and not srcm[li,ny,nx] and not tgt[li,ny,nx]: continue
            nd=d+(0 if (ins and srcm[li,ny,nx]) else c*(1+(SC if softT[li,ny,nx] else 0)))
            kk=(li,ny,nx)
            if nd<dist.get(kk,1e18): dist[kk]=nd; prev[kk]=(li,y,x); heapq.heappush(pq,(nd,li,ny,nx))
        if not bV[y,x]:
            for l2 in range(4):
                if l2==li: continue
                kk=(l2,y,x); nd=d+VC+(SC*float(os.environ.get("VSC","8")) if softV[y,x] else 0)
                if nd<dist.get(kk,1e18): dist[kk]=nd; prev[kk]=(li,y,x); heapq.heappush(pq,(nd,l2,y,x))
    if end is None: return None
    path=[end]
    while path[-1] in prev: path.append(prev[path[-1]])
    path.reverse()
    # keep only part outside source copper (from last src cell)
    last=max(i for i,p in enumerate(path) if srcm[p])
    path=path[last:]
    return path, int(L2[end])

REDUN={int(x) for x in (sys.argv[4].split(',') if len(sys.argv)>4 else [])}
ONLYC={int(x) for x in os.environ.get('ONLYC','').split(',') if x}
if os.environ.get('ONLYPAD'):
    ONLYC={k for k in range(len(cs)) if any(items[i][2]==os.environ['ONLYPAD'] for i in cs[k])}
    print('ONLYC',ONLYC)
for k in mains:
    if k==mains[0]: continue
    if ONLYC and k not in ONLYC: continue
    ban=np.zeros((H,W),bool)
    for t in b.GetTracks():
        if t.GetNetCode()==g and t.GetClass()!='PCB_VIA' and t.IsLocked() and t.GetWidth()==MM(0.12):
            for pt in (t.GetStart(),t.GetEnd()):
                x=int((pt.x/1e6-X0)/G); y=int((pt.y/1e6-Y0)/G); ban[max(0,y-16):y+17,max(0,x-16):x+17]=True
    for rep in range(NBR if k in REDUN else 1):
        r=route(k,ban)
        if r is None: print("FAIL comp",k,"rep",rep); break
        path,tk=r
        segs=[]; cur=[path[0]]
        for p in path[1:]:
            if p[0]!=cur[-1][0]:
                segs.append(cur); newV.append((p[2],p[1])); cur=[p]
            else: cur.append(p)
        segs.append(cur)
        for sg in segs:
            if len(sg)<2: continue
            newT.append((LAYS[sg[0][0]],LineString([(X0+x*G,Y0+y*G) for li,y,x in sg]).simplify(0.02)))
        for sg in segs: pathgeo.append((sg[0][0],LineString([(X0+x*G,Y0+y*G) for li,y,x in (sg if len(sg)>1 else sg*2)])))
        nv=sum(1 for i in range(1,len(path)) if path[i][0]!=path[i-1][0])
        print("comp",k,"rep",rep,"->",tk,"len",len(path),"vias",nv,"start",round(X0+path[0][2]*G,2),round(Y0+path[0][1]*G,2),"layer",path[0][0])
        for li,y,x in path: ban[max(0,y-16):y+17,max(0,x-16):x+17]=True
        # new copper is GND: block for other nets not needed; but keep spacing between our own new tracks via ban
    P[F(k)]=F(mains[0])
print("unjoined",[k for k in mains if F(k)!=F(mains[0])])
gnd=b.FindNet('GND')
rm=set()
for li,ls in pathgeo:
    L=LAYS[li]
    for geo,t in zip(softG[L],softI[L]):
        if geo.distance(ls)<HW+CL+0.03: rm.add(t)
for x,y in newV:
    c=Point(X0+x*G,Y0+y*G)
    for L in LAYS:
        for geo,t in zip(softG[L],softI[L]):
            if geo.distance(c)<VR+CL+0.01: rm.add(t)
if os.environ.get('WHOLE'):
    nets={t.GetNetname() for t in rm}
    rm=[t for t in b.GetTracks() if t.GetNetname() in nets and not prefan(t)]
    print('whole rip',sorted(nets),len(rm))
seen=set()
for t in rm:
    if id(t) in seen: continue
    seen.add(id(t)); print("rip",t.GetNetname(),t.GetClass()); b.Remove(t)
for L,ls in newT:
    cs_=list(ls.coords)
    for a,c2 in zip(cs_,cs_[1:]):
        t=pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(MM(float(a[0])),MM(float(a[1])))); t.SetEnd(pcbnew.VECTOR2I(MM(float(c2[0])),MM(float(c2[1]))))
        t.SetWidth(MM(TW)); t.SetLayer(L); t.SetNet(gnd); t.SetLocked(True); b.Add(t)
bf=open('/tmp/bridges.txt','a')
for x,y in newV:
    bf.write('%.2f %.2f\n'%(round(float(X0+x*G),2),round(float(Y0+y*G),2)))
    v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(float(X0+x*G)),MM(float(Y0+y*G)))); v.SetWidth(MM(0.35)); v.SetDrill(MM(0.15))
    v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu); v.SetNet(gnd); v.SetLocked(True); b.Add(v)
b.Save(dst)
print("tracks",len(newT),"vias",len(newV))
