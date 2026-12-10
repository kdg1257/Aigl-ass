#!/bin/bash
# negotiated re-ordering: failed nets go first next round
PRIO=""
for i in 1 2 3 4 5; do
  PRIO="$PRIO" timeout 1500 python3 gridroute.py out/prefan.kicad_pcb out/gridit$i.kicad_pcb > out/gridit$i.log 2>&1
  F=$(grep "^FAILS" out/gridit$i.log | sed "s/FAILS //; s/[][' ]//g")
  echo "iter $i fails: $F" >> out/iter.log
  [ -z "$F" ] && break
  # keep previous prio order, append new fails in front
  PRIO=$(python3 -c "import sys; a=[x for x in sys.argv[1].split(',') if x]; b=[x for x in sys.argv[2].split(',') if x]; o=[]; [o.append(x) for x in b+a if x not in o and x!='GND']; print(','.join(o))" "$PRIO" "$F")
done
echo done >> out/iter.log
