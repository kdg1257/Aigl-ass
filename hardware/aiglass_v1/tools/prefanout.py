# Pre-route ESP32 (U1) escape: vias in the 1.05 mm ring between pad row and EP (two staggered rows), EP GND vias.
import pcbnew, sys, math
MM=pcbnew.FromMM
src,dst=sys.argv[1],sys.argv[2]
b=pcbnew.LoadBoard(src)
f=b.FindFootprintByReference('U1'); c=f.GetPosition(); cx,cy=c.x/1e6,c.y/1e6
SKIP={'RF_LNA',''}
placed=[]
def add_via(x,y,net,d=0.35,dr=0.15):
    v=pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(x),MM(y))); v.SetWidth(MM(d)); v.SetDrill(MM(dr))
    v.SetViaType(pcbnew.VIATYPE_THROUGH); v.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu); v.SetNet(net); v.SetLocked(True); b.Add(v)
def add_trk(a,bb,net,w=0.12):
    t=pcbnew.PCB_TRACK(b); t.SetLayer(pcbnew.F_Cu); t.SetWidth(MM(w)); t.SetStart(pcbnew.VECTOR2I(MM(a[0]),MM(a[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(bb[0]),MM(bb[1])))
    t.SetNet(net); t.SetLocked(True); b.Add(t)
pads=[p for p in f.Pads() if p.GetNumber()!='57']
# order pads along each side; alternate depth rows
cand=[]
for p in pads:
    px,py=p.GetPosition().x/1e6-cx, p.GetPosition().y/1e6-cy
    if abs(abs(px)-3.45)<0.01: inward=(-math.copysign(1,px),0); along=py
    else: inward=(0,-math.copysign(1,py)); along=px
    k=round((along+2.6)/0.4)
    cand.append((p,px,py,inward,k))
# prefer middle pins first so corners lose conflicts
cand.sort(key=lambda t: abs(t[4]-6.5))
n=0
for p,px,py,inw,k in cand:
    net=p.GetNetname()
    if net in SKIP: continue
    for depth in ((2.75,2.3) if k%2==0 else (2.3,2.75)):
        off=3.45-depth
        vx,vy=px+inw[0]*off, py+inw[1]*off
        if all(math.hypot(vx-a,vy-bb)>=0.52 for a,bb in placed):
            placed.append((vx,vy)); add_via(cx+vx,cy+vy,p.GetNet())
            add_trk((cx+px,cy+py),(cx+vx,cy+vy),p.GetNet()); n+=1; break
    else: print("no via for pin",p.GetNumber(),net)
ep=[p for p in f.Pads() if p.GetNumber()=='57'][0]
for i in (-1.2,0,1.2):
    for j in (-1.2,0,1.2): add_via(cx+i,cy+j,ep.GetNet(),0.4,0.2)
print("fanout vias",n)
b.Save(dst)
