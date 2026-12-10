import pcbnew,sys
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1]); gnd=b.FindNet('GND')
f=b.FindFootprintByReference('C12'); p=f.GetPosition(); f.SetPosition(pcbnew.VECTOR2I(p.x,MM(17.04)))
# VBUS diagonal end follows pad
for t in b.GetTracks():
    if t.GetNetname()=='VBUS' and t.GetClass()!='PCB_VIA' and abs(t.GetEnd().x-MM(47.3))<1000 and abs(t.GetEnd().y-MM(16.9))<1000: pass
def trk(a,c,w):
    t=pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(MM(a[0]),MM(a[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(c[0]),MM(c[1])))
    t.SetWidth(MM(w)); t.SetLayer(pcbnew.F_Cu); t.SetNet(gnd); t.SetLocked(True); b.Add(t)
x0=float(sys.argv[3])
trk((x0,17.70),(49.275,17.70),0.09); trk((49.275,17.70),(49.275,17.3),0.12)
b.Save(sys.argv[2])
