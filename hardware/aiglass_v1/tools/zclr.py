import pcbnew,sys
MM=pcbnew.FromMM
b=pcbnew.LoadBoard(sys.argv[1]); c=float(sys.argv[3]); t=float(sys.argv[4])
for z in b.Zones():
    if z.GetIsRuleArea() or z.GetNetname()!='GND': continue
    z.SetLocalClearance(MM(c)); z.SetMinThickness(MM(t))
pcbnew.ZONE_FILLER(b).Fill(b.Zones()); b.Save(sys.argv[2])
