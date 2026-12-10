#!/usr/bin/env bash
# AiGlass 기구 — STL / DXF / 렌더 PNG 일괄 생성
# 필요: openscad (2021.01+), 렌더용 xvfb-run(헤드리스 리눅스)
set -euo pipefail
cd "$(dirname "$0")"
SCAD=scad/aiglass.scad
mkdir -p stl renders dxf
OS="openscad"
command -v xvfb-run >/dev/null && OSR="xvfb-run -a openscad" || OSR="openscad"

PARTS="front brow tray_R tray_L temple_R temple_L ear_R ear_L earcap_R earcap_L rx_insert"
for p in $PARTS; do
  echo "STL  $p"
  $OS -o "stl/$p.stl" -D "part=\"$p\"" "$SCAD" >/dev/null 2>&1
done
echo "DXF  lens_shapes"
$OS -o dxf/lens_shapes.dxf -D 'part="lens_dxf"' "$SCAD" >/dev/null 2>&1

render() { # name camera extra
  echo "PNG  $1"
  $OSR -o "renders/$1.png" --imgsize=2000,1300 --colorscheme=Tomorrow --camera=$2 ${3:-} "$SCAD" >/dev/null 2>&1
}
render hero_34      "0,8,6,62,0,212,300"
render front        "0,0,6,90,0,180,240" "--projection=o"
render side         "0,-45,0,90,0,270,330" "--projection=o"
render top          "0,-40,0,0,0,0,330" "--projection=o"
render exploded     "0,0,10,60,0,215,380" "-D explode=1"
render folded       "0,-5,8,55,0,200,280" "-D part=\"folded\""
render corner_cam   "66,12,10,75,0,130,110"
render optics_cut   "40,20,10,90,0,180,150" "-D part=\"front\""
echo done

# ---- 제품 렌더 (선택, Blender 4.x 필요) ----
# mkdir -p /tmp/rg && for g in g_black g_accent g_glass g_mirror g_cam g_metal; do openscad -o /tmp/rg/$g.stl -D "part=\"$g\"" $SCAD; done
# for g in g_black g_accent; do openscad -o /tmp/rg/${g}_f.stl -D "part=\"$g\"" -D rfold=88 $SCAD; done
# blender -b -P render/render_blender.py -- /tmp/rg renders 64
