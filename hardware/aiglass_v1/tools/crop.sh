#!/bin/bash
# crop.sh board layers x0 y0 x1 y1 out.png   (board mm coords, 100 px/mm)
kicad-cli pcb export svg --exclude-drawing-sheet -l "$2,Edge.Cuts" --page-size-mode 0 -o /tmp/cv.svg "$1" >/dev/null 2>&1
python3 - "$3" "$4" "$5" "$6" "$7" <<'P'
import sys,re,cairosvg,PIL.Image as I
x0,y0,x1,y1=map(float,sys.argv[1:5]); out=sys.argv[5]
s=open('/tmp/cv.svg').read()
vb=re.search(r'viewBox="([\d.\s-]+)"',s).group(1).split(); W=float(vb[2]); H=float(vb[3])
s=re.sub(r'width="[\d.]+mm" height="[\d.]+mm" viewBox="[\d.\s-]+"','width="%dpx" height="%dpx" viewBox="%f %f %f %f"'%(int((x1-x0)*100),int((y1-y0)*100),x0,y0,x1-x0,y1-y0),s,1)
cairosvg.svg2png(bytestring=s.encode(),write_to=out,background_color='white')
P
