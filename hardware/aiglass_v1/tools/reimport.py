import pcbnew, sys
sys.path.insert(0,"/home/claude/pcb"); import ses_import
src,ses,dst=sys.argv[1:4]
b=pcbnew.LoadBoard(src)
print(ses_import.import_ses(b,ses))
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save(dst)
