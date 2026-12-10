#!/bin/bash
# view.sh board.kicad_pcb layers out.png [x y w h crop in px]
kicad-cli pcb export svg --exclude-drawing-sheet -l "$2" --page-size-mode 2 -o /tmp/v.svg "$1" >/dev/null 2>&1
python3 -c "import cairosvg; cairosvg.svg2png(url='/tmp/v.svg',write_to='$3',output_width=${4:-2400}, background_color='white')"
