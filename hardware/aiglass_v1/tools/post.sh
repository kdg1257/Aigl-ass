#!/bin/bash
# post.sh routed.kicad_pcb "DROPPED,NETS"  -> out/final/aiglass_v1.kicad_pcb + DRC
set -e
cd /home/claude/pcb
IN=$1; DROP=$2
python3 fixup.py $IN out/p1.kicad_pcb 2>&1 | grep -v leak
cp out/aiglass_v1_panel.kicad_pro out/p1.kicad_pro
if [ -n "$DROP" ]; then
  timeout 1200 python3 gridroute.py out/p1.kicad_pcb out/p2.kicad_pcb "$DROP" 2>&1 | grep -v leak | grep -E "OK|FAIL" || true
else cp out/p1.kicad_pcb out/p2.kicad_pcb; fi
cp out/aiglass_v1_panel.kicad_pro out/p2.kicad_pro
python3 widen.py out/p2.kicad_pcb out/p3.kicad_pcb 2>&1 | grep -v leak
cp out/aiglass_v1_panel.kicad_pro out/p3.kicad_pro
python3 drc.py out/p3.kicad_pcb fill 2>&1 | grep -v leak
