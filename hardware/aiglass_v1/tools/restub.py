import pcbnew, sys, math
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1])
u1=b.FindFootprintByReference('U1'); c=u1.GetPosition()
vias=[t for t in b.GetTracks() if t.GetClass()=='PCB_VIA' and abs(t.GetPosition().x-c.x)<3.0e6 and abs(t.GetPosition().y-c.y)<3.0e6 and t.GetWidth()<MM(0.38)]
added=0
for p in u1.Pads():
    if p.GetNumber()=='57' or not p.GetNetname(): continue
    pp=p.GetPosition()
    cand=[v for v in vias if v.GetNetCode()==p.GetNetCode() and math.hypot(v.GetPosition().x-pp.x, v.GetPosition().y-pp.y)<1.3e6]
    for v in cand:
        # existing stub?
        has=any(t.GetClass()!='PCB_VIA' and t.GetLayer()==pcbnew.F_Cu and t.GetNetCode()==p.GetNetCode() and
                ((t.GetStart()==pp and t.GetEnd()==v.GetPosition()) or (t.GetEnd()==pp and t.GetStart()==v.GetPosition())) for t in b.GetTracks())
        if has: continue
        t=pcbnew.PCB_TRACK(b); t.SetLayer(pcbnew.F_Cu); t.SetWidth(MM(0.12)); t.SetNet(p.GetNet()); t.SetLocked(True)
        t.SetStart(pp); t.SetEnd(v.GetPosition()); b.Add(t); added+=1
print('stubs added',added)
b.Save(sys.argv[2])
