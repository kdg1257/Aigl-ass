import pcbnew,sys
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1]); gnd=b.FindNet('GND')
for r in ['C15','C5','C6','C7']:
    f=b.FindFootprintByReference(r); p=f.GetPosition(); f.SetPosition(pcbnew.VECTOR2I(p.x,MM(7.72)))
def trk(a,c,w=0.1):
    t=pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(MM(a[0]),MM(a[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(c[0]),MM(c[1])))
    t.SetWidth(MM(w)); t.SetLayer(pcbnew.F_Cu); t.SetNet(gnd); t.SetLocked(True); b.Add(t)
Y=7.25
xs=[68.18,70.08,71.98,73.88]
trk((xs[0],Y),(float(sys.argv[3]),Y))
for x in xs: trk((x,Y),(x,7.72),0.1)
b.Save(sys.argv[2])
