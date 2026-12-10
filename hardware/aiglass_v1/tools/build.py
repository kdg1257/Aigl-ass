import pcbnew, sys, math
from shapely.geometry import box, Polygon, MultiPolygon
from shapely.ops import unary_union
sys.path.insert(0,'/home/claude/pcb'); import netlist
MM=pcbnew.FromMM
LIBS="/usr/share/kicad/footprints/"; LOCAL="/home/claude/pcb/aiglass.pretty"
OUT=sys.argv[1] if len(sys.argv)>1 else "/home/claude/pcb/out/aiglass_v1_panel.kicad_pcb"
L_MAIN,H_MAIN=88.0,11.0; AW,AH=23.0,11.5
# panel geometry (panel coords, y down)
PW=94.0; RAIL=5.0; GAP=2.0
MX,MY=3.0,RAIL+GAP                 # main board top-left
AY=MY+H_MAIN+GAP                   # adapters top
AXS={"oledA":3.0,"oledB":3.0+AW+3.0}
PH=AY+AH+GAP+RAIL
def main_xy(x,y): return (MX+x, MY+H_MAIN-y)
def adp_xy(b,x,y): return (AXS[b]+x, AY+AH-y)

# placement: ref -> (x_local, y_up_local, rot)
pl={}
for i in range(10): pl[f"H{i+1}"]=(1.1,10.0-i*1.0,0)
pl.update({"J2":(12.0,6.0,180),"U7":(4.3,1.6,0),"U8":(9.3,1.6,0),"C19":(6.8,0.6,0),"C20":(11.8,0.6,0),"C21":(6.8,2.3,0),
 "R11":(13.8,0.6,0),"C22":(13.8,2.2,0),"R6":(15.8,0.6,0),"LD1":(18.0,0.8,0),"LD2":(18.0,2.2,0),
 "MK1":(23.4,2.0,90),"C26":(21.0,1.0,90),
 "U9":(25.8,7.3,0),"C23":(28.8,7.6,90),"C24":(22.6,8.2,90),"R12":(22.6,6.0,90),"SP1":(24.2,10.2,0),"SP2":(27.4,10.2,0),
 "U10":(28.9,3.6,0),"C25":(28.9,1.2,0),
 "J1":(37.0,3.65,0),"R8":(34.2,9.9,0),"R9":(36.0,9.9,0),
 "U3":(45.3,8.6,90),"U4":(46.1,3.6,0),"C12":(45.5,0.9,0),"C13":(49.1,0.9,0),"C14":(48.8,3.6,90),"R10":(52.3,3.4,0),
 "U6":(52.1,7.7,0),"L1":(48.9,7.2,90),"C16":(55.3,10.1,0),"C17":(55.7,6.6,90),"C18":(55.7,3.0,90),
 "U5":(53.0,1.3,0),"C15":(60.9,10.1,0),"U2":(60.7,5.5,90),"C8":(64.1,1.0,90),"R4":(64.1,7.2,90),"R5":(64.1,9.6,90),
 "U1":(69.1,5.5,180),"C5":(65.8,10.3,0),"C6":(67.9,10.3,0),"C7":(70.0,10.3,0),"C9":(72.1,10.3,0),"C4":(74.1,9.6,90),
 "R1":(65.8,0.6,0),"C3":(67.9,0.6,0),"R2":(70.0,0.6,0),"R3":(72.1,0.6,0),
 "Y1":(76.1,3.0,90),"C1":(74.5,6.0,90),"C2":(77.7,6.0,90),
 "C10":(75.4,8.3,90),"R7":(76.9,8.9,0),"C11":(78.5,8.3,90),"AE1":(83.9,9.6,0),
 "BT1":(80.9,1.1,0),"BT2":(85.1,1.1,0),"SW1":(80.9,3.4,0),"SW2":(85.1,3.4,0),
 "TP1":(27.5,5.5,0),"TP2":(47.0,5.5,0),"TP3":(60.5,5.5,0)})
for i,r in enumerate(["TP4","TP5","TP6","TP7","TP8","TP9"]): pl[r]=(5.0+i*2.2,5.5,0)
apl={}
for s in "AB":
    apl[f"J{s}1"]=(11.5,6.0,180)
    for i,r in enumerate(["C1","C2","C3","C4","C5","R1"]): apl[f"{r[0]}{s}{r[1]}"]=(1.4+i*1.7,1.3,90)
    for i in range(7): apl[f"W{s}{i+1}"]=(12.6+i*1.4,1.3,90)

board=pcbnew.BOARD()
board.SetCopperLayerCount(4)
ds=board.GetDesignSettings()
ds.SetBoardThickness(MM(1.0))
ds.m_TrackMinWidth=MM(0.09); ds.m_MinClearance=MM(0.1); ds.m_ViasMinSize=MM(0.35); ds.m_ViasMinAnnularWidth=MM(0.1); ds.m_MinThroughDrill=MM(0.15); ds.m_HoleClearance=MM(0.2); ds.m_HoleToHoleMin=MM(0.25)
ds.m_CopperEdgeClearance=MM(0.2)
nc=ds.m_NetSettings.m_DefaultNetClass
nc.SetTrackWidth(MM(0.09)); nc.SetClearance(MM(0.1)); nc.SetViaDiameter(MM(0.35)); nc.SetViaDrill(MM(0.15))
pwr=pcbnew.NETCLASS("PWR"); pwr.SetTrackWidth(MM(0.2)); pwr.SetClearance(MM(0.1)); pwr.SetViaDiameter(MM(0.4)); pwr.SetViaDrill(MM(0.2))
ds.m_NetSettings.m_NetClasses["PWR"]=pwr
PWR_NETS={"GND","3V3","VSYS","VBAT","VBUS","SW1","SW2","SPK_P","SPK_N","CAM_AVDD","CAM_DVDD","VDD_SPI","A_O3V3","B_O3V3","A_VCC","B_VCC"}
nets={}
def net(n):
    if not n: return None
    if n not in nets:
        ni=pcbnew.NETINFO_ITEM(board,n); board.Add(ni); nets[n]=ni
        if n in PWR_NETS: ds.m_NetSettings.m_NetClassPatternAssignments.append((pcbnew.EDA_COMBINED_MATCHER(n,pcbnew.CTX_NETCLASS) if False else None, "PWR")) if False else None
    return nets[n]
for p in netlist.parts:
    lib,name=p["fp"].split(":")
    path=LOCAL if lib=="aiglass" else LIBS+lib+".pretty"
    f=pcbnew.FootprintLoad(path,name)
    assert f, p["fp"]
    f.SetReference(p["ref"]); f.SetValue(p["val"])
    f.SetFPID(pcbnew.LIB_ID(lib,name))
    for pad in f.Pads():
        n=p["pads"].get(pad.GetNumber())
        if n: pad.SetNet(net(n))
    if p["board"]=="main": x,y,r=pl[p["ref"]]; X,Y=main_xy(x,y)
    else: x,y,r=apl[p["ref"]]; X,Y=adp_xy(p["board"],x,y)
    f.SetPosition(pcbnew.VECTOR2I(MM(X),MM(Y))); f.SetOrientationDegrees(r)
    if name.startswith("Hirose_FH12"):
        for g in list(f.GraphicalItems()):
            if g.GetLayer()==pcbnew.F_CrtYd: f.Remove(g)
        xs=[];ys=[]
        for pd in f.Pads():
            bb=pd.GetBoundingBox(); xs+=[bb.GetLeft(),bb.GetRight()]; ys+=[bb.GetTop(),bb.GetBottom()]
        for g in f.GraphicalItems():
            if g.GetLayer()==pcbnew.F_Fab: bb=g.GetBoundingBox(); xs+=[bb.GetLeft(),bb.GetRight()]; ys+=[bb.GetTop(),bb.GetBottom()]
        x0,y0,x1,y1=min(xs)-MM(0.15),min(ys)-MM(0.15),max(xs)+MM(0.15),max(ys)+MM(0.15)
        for (a,b_) in (((x0,y0),(x1,y0)),((x1,y0),(x1,y1)),((x1,y1),(x0,y1)),((x0,y1),(x0,y0))):
            r=pcbnew.FP_SHAPE(f); r.SetShape(pcbnew.SHAPE_T_SEGMENT); r.SetLayer(pcbnew.F_CrtYd); r.SetWidth(MM(0.05))
            r.SetStart(pcbnew.VECTOR2I(*a)); r.SetEnd(pcbnew.VECTOR2I(*b_)); f.Add(r); r.SetLocalCoord()
    f.SetField("LCSC",p["lcsc"]) if hasattr(f,"SetField") else None
    if p["dnp"] or not p["mpn"]:
        f.SetAttributes(f.GetAttributes()|pcbnew.FP_EXCLUDE_FROM_BOM|pcbnew.FP_EXCLUDE_FROM_POS_FILES)
    f.Reference().SetVisible(False); f.Value().SetVisible(False)
    board.Add(f)
# ---- simple legalizer: nudge small parts so courtyards don't overlap ----
def crt(f):
    xs=[];ys=[]
    for g in f.GraphicalItems():
        if g.GetLayer()==pcbnew.F_CrtYd:
            bb=g.GetBoundingBox(); xs+= [bb.GetLeft(),bb.GetRight()]; ys+=[bb.GetTop(),bb.GetBottom()]
    if not xs:
        bb=f.GetBoundingBox(False,False); return box(bb.GetLeft()/1e6,bb.GetTop()/1e6,bb.GetRight()/1e6,bb.GetBottom()/1e6)
    return box(min(xs)/1e6,min(ys)/1e6,max(xs)/1e6,max(ys)/1e6)
FIXED=lambda r: r[:1] in ("U","J","L","Y","H","A","M","T","W") and r not in ("U3","U5","U7","U8","U10")
fps={f.GetReference():f for f in board.GetFootprints()}
areas={"main":box(MX,MY,MX+L_MAIN,MY+H_MAIN),"oledA":box(AXS["oledA"],AY,AXS["oledA"]+AW,AY+AH),"oledB":box(AXS["oledB"],AY,AXS["oledB"]+AW,AY+AH)}
antzone=box(*main_xy(79.7,11.0),*main_xy(88.0,7.2))
pb={p["ref"]:p["board"] for p in netlist.parts}
placed=[]
order=sorted(fps, key=lambda r:(not FIXED(r), not r.startswith("U"), r))
import itertools
for r in order:
    f=fps[r]
    if r.startswith("TP"): continue   # bottom side items
    if FIXED(r): placed.append(crt(f)); continue
    area=areas[pb[r]].buffer(-0.05); base=f.GetPosition(); best=None
    cands=[(0,0)]+[(dx*0.2,dy*0.2) for rad in range(1,40) for dx in range(-rad,rad+1) for dy in range(-rad,rad+1) if max(abs(dx),abs(dy))==rad]
    for dx,dy in cands:
        f.SetPosition(pcbnew.VECTOR2I(base.x+MM(dx),base.y+MM(dy))); c=crt(f)
        if area.contains(c) and not any(c.intersects(o) and c.intersection(o).area>1e-4 for o in placed) and (r=="AE1" or not c.intersects(antzone)):
            best=(dx,dy); break
    if best is None: print("LEGALIZE FAIL",r); f.SetPosition(base)
    elif best!=(0,0): print(f"moved {r} by {best[0]:.1f},{best[1]:.1f}")
    placed.append(crt(f))
# net classes by name
for n,ni in nets.items():
    if n in PWR_NETS: ni.SetNetClass(pwr)
# ---- outline (panel minus routed slots) ----
mainb=box(MX,MY,MX+L_MAIN,MY+H_MAIN)
adps=[box(AXS[b],AY,AXS[b]+AW,AY+AH) for b in AXS]
rails=[box(0,0,PW,RAIL),box(0,PH-RAIL,PW,PH)]
TW=3.0
tabs=[]; bites=[]
def vtab(xc,y0,y1):
    tabs.append(box(xc-TW/2,y0,xc+TW/2,y1))
    for yy in (y0+0.2,y1-0.2):
        for k in range(-2,3): bites.append((xc+k*0.75,yy))
for xl in (10,44,78): vtab(MX+xl,RAIL,MY)
vtab(MX+12,MY+H_MAIN,AY); vtab(MX+45,MY+H_MAIN,AY)
for b in AXS:
    for xl in (5,18): vtab(AXS[b]+xl,AY+AH,PH-RAIL)
solid=unary_union([mainb,*adps,*rails,*tabs])
cut=box(0,0,PW,PH).difference(solid)
def addpoly(coords):
    pts=list(coords)
    for a,b in zip(pts[:-1],pts[1:]):
        s=pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(MM(0.1))
        s.SetStart(pcbnew.VECTOR2I(MM(a[0]),MM(a[1]))); s.SetEnd(pcbnew.VECTOR2I(MM(b[0]),MM(b[1]))); board.Add(s)
for g in (solid.geoms if isinstance(solid,MultiPolygon) else [solid]):
    addpoly(g.exterior.coords)
    for h in g.interiors: addpoly(h.coords)
# mouse bites (NPTH 0.5) and tooling holes / fiducials as footprints
NPC=[0]
def npth(x,y,d):
    NPC[0]+=1; f=pcbnew.FOOTPRINT(board); f.SetReference(f"MH{NPC[0]}"); f.Reference().SetVisible(False)
    pd=pcbnew.PAD(f); pd.SetAttribute(pcbnew.PAD_ATTRIB_NPTH); pd.SetShape(pcbnew.PAD_SHAPE_CIRCLE)
    pd.SetSize(pcbnew.VECTOR2I(MM(d),MM(d))); pd.SetDrillSize(pcbnew.VECTOR2I(MM(d),MM(d))); pd.SetLayerSet(pd.UnplatedHoleMask())
    f.Add(pd); f.SetPosition(pcbnew.VECTOR2I(MM(x),MM(y)))
    f.SetAttributes(pcbnew.FP_EXCLUDE_FROM_BOM|pcbnew.FP_EXCLUDE_FROM_POS_FILES|pcbnew.FP_BOARD_ONLY); board.Add(f)
for (x,y) in bites: npth(x,y,0.5)
for (x,y) in [(8,2.5),(PW-8,2.5),(8,PH-2.5),(PW-8,PH-2.5)]: npth(x,y,1.152)
for i,(x,y) in enumerate([(3,2.5),(PW-3,2.5),(3,PH-2.5)]):
    f=pcbnew.FootprintLoad(LIBS+"Fiducial.pretty","Fiducial_1mm_Mask2mm"); f.SetReference(f"FID{i+1}"); f.SetPosition(pcbnew.VECTOR2I(MM(x),MM(y)))
    f.SetAttributes(f.GetAttributes()|pcbnew.FP_EXCLUDE_FROM_BOM); board.Add(f)
# ---- zones ----
def zone(layer,netname,poly,prio=0,name=""):
    z=pcbnew.ZONE(board); z.SetLayer(layer); z.SetNet(net(netname)); z.SetAssignedPriority(prio)
    o=z.Outline(); o.NewOutline()
    for (x,y) in list(poly.exterior.coords)[:-1]: o.Append(MM(x),MM(y))
    z.SetLocalClearance(MM(0.15)); z.SetMinThickness(MM(0.15)); z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    z.SetThermalReliefGap(MM(0.2)); z.SetThermalReliefSpokeWidth(MM(0.25))
    board.Add(z); return z
def keepout(poly,layers):
    z=pcbnew.ZONE(board); z.SetIsRuleArea(True); z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowTracks(True); z.SetDoNotAllowVias(True)
    z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
    ls=pcbnew.LSET();
    for l in layers: ls.AddLayer(l)
    z.SetLayerSet(ls); o=z.Outline(); o.NewOutline()
    for (x,y) in list(poly.exterior.coords)[:-1]: o.Append(MM(x),MM(y))
    board.Add(z)
ant=box(*main_xy(77.6,11.0),*main_xy(85.0,6.6)) if False else None
ax0,ay0=main_xy(79.9,11.0); ax1,ay1=main_xy(88.0,7.4)
ant=box(ax0,ay0,ax1,ay1)
mb=mainb.difference(ant)
zone(pcbnew.In1_Cu,"GND",mb.buffer(-0.3,join_style=2))
zone(pcbnew.B_Cu,"GND",mb.buffer(-0.3,join_style=2),0)
zone(pcbnew.F_Cu,"GND",mb.buffer(-0.3,join_style=2),0)
for a in adps:
    zone(pcbnew.In1_Cu,"GND",a.buffer(-0.3,join_style=2)); zone(pcbnew.B_Cu,"GND",a.buffer(-0.3,join_style=2))
keepout(ant.buffer(0.01,join_style=2),[pcbnew.F_Cu,pcbnew.In1_Cu,pcbnew.In2_Cu,pcbnew.B_Cu])
# keep B.Cu GND pour away from touch electrodes (they need low parasitic C): rule area no pour on B around pads
for r in ("TP1","TP2","TP3"):
    x,y,_=pl[r]; X,Y=main_xy(x,y)
    z=pcbnew.ZONE(board); z.SetIsRuleArea(True); z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowTracks(False); z.SetDoNotAllowVias(False)
    z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False); z.SetLayer(pcbnew.B_Cu)
    o=z.Outline(); o.NewOutline()
    for (px,py) in list(box(X-5.2,Y-4.2,X+5.2,Y+4.2).exterior.coords)[:-1]: o.Append(MM(px),MM(py))
    board.Add(z)
# text
t=pcbnew.PCB_TEXT(board); t.SetText("AiGlass v1  WS1  2026-12"); t.SetLayer(pcbnew.F_SilkS); t.SetPosition(pcbnew.VECTOR2I(MM(PW/2),MM(2.5))); t.SetTextSize(pcbnew.VECTOR2I(MM(1.0),MM(1.0))); t.SetTextThickness(MM(0.15)); board.Add(t)
import os; os.makedirs(os.path.dirname(OUT),exist_ok=True)
board.Save(OUT)
print("saved",OUT,"panel",PW,"x",PH, "nets",len(nets))
