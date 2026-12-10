import pcbnew, sys, subprocess, os
src, dst = sys.argv[1], sys.argv[2]
passes = sys.argv[3] if len(sys.argv) > 3 else "40"
b = pcbnew.LoadBoard(src)
saved = []
for z in list(b.Zones()):
    if not z.GetIsRuleArea() :
        saved.append(z.Duplicate()); b.Remove(z)
if os.path.exists("/tmp/r.dsn"): os.remove("/tmp/r.dsn")
pcbnew.ExportSpecctraDSN(b, "/tmp/r.dsn")
assert os.path.exists("/tmp/r.dsn"), "DSN export failed"; print("dsn exported", flush=True)
if os.path.exists("/tmp/r.ses"): os.remove("/tmp/r.ses")
r = subprocess.run(["java", "-Djava.awt.headless=true", "-jar", "/home/claude/tools/freerouting.jar",
                    "-de", "/tmp/r.dsn", "-do", "/tmp/r.ses", "-mp", passes, "-mt", "4", "--router.max_passes=" + passes, "--router.job_timeout=00:08:30", "--router.optimizer.max_passes=0"],
                   capture_output=True, text=True, timeout=3000)
print(r.stdout[-4000:]); print(r.stderr[-2000:])
sys.path.insert(0,"/home/claude/pcb"); import ses_import
ok = ses_import.import_ses(b, "/tmp/r.ses") if os.path.exists("/tmp/r.ses") else False
print("import", ok)
for z in saved: b.Add(z)
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save(dst)
