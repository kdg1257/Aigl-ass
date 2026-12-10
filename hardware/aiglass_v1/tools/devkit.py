import html, cairosvg
OUT="/mnt/project-files/ai-glasses/hardware/devkit_xiao/"
# XIAO ESP32S3 pins (left col top->bottom D0..D6, right col top->bottom 5V,GND,3V3,D10,D9,D8,D7)
left=[("D0","GPIO1","터치 T1 (동박 패드)","TOUCH"),("D1","GPIO2","버튼 A (말하기) → GND","BTN_A"),("D2","GPIO3","버튼 B (촬영) → GND","BTN_B"),
      ("D3","GPIO4","MAX98357A BCLK","BCLK"),("D4","GPIO5","MAX98357A LRC","LRC"),("D5","GPIO6","MAX98357A DIN","DIN"),("D6","GPIO43","OLED 왼쪽 CS","CS_L")]
right=[("5V","VBUS","연결 안 함","5V"),("GND","GND","모든 GND","GND"),("3V3","3V3","OLED ×2 VCC + MAX98357A VIN","3V3"),
       ("D10","GPIO9","OLED ×2 D1 (MOSI)","MOSI"),("D9","GPIO8","OLED ×2 DC","DC"),("D8","GPIO7","OLED ×2 D0 (SCLK)","SCLK"),("D7","GPIO44","OLED 오른쪽 CS","CS_R")]
col={"TOUCH":"#8a5","BTN_A":"#999","BTN_B":"#999","BCLK":"#e0a800","LRC":"#2a9d3a","DIN":"#1f6feb","CS_L":"#2a9d3a","CS_R":"#2a9d3a",
     "5V":"#d62828","GND":"#222","3V3":"#d62828","MOSI":"#1f6feb","DC":"#9aa0a6","SCLK":"#e0a800"}
W,H=1400,900; s=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" font-family="NanumGothic, sans-serif"><rect width="{W}" height="{H}" fill="#fff"/>']
def t(x,y,txt,sz=14,a="start",b="normal",c="#111"): s.append(f'<text x="{x}" y="{y}" font-size="{sz}" text-anchor="{a}" font-weight="{b}" fill="{c}">{html.escape(txt)}</text>')
t(30,40,"devkit_xiao 배선도 — Seeed XIAO ESP32S3 Sense (명세 §2.3, §4 devkit 열)",22,b="bold")
t(30,66,"카메라·PDM 마이크·충전회로는 XIAO Sense에 내장. 11개 핀을 모두 사용하므로 microSD 카드는 넣지 마세요 (GPIO7/8/9 공유).",14,c="#444")
s.append('<rect x="560" y="120" width="280" height="330" rx="14" fill="#eef5ee" stroke="#2a6" stroke-width="3"/>')
t(700,150,"XIAO ESP32S3 Sense",17,"middle","bold"); t(700,172,"(위에서 본 모습, USB-C 위쪽)",12,"middle",c="#555")
s.append('<rect x="665" y="100" width="70" height="26" rx="5" fill="#bbb" stroke="#555"/>'); t(700,118,"USB-C",12,"middle")
for i,(p,g,dst,n) in enumerate(left):
    y=200+i*36; s.append(f'<circle cx="575" cy="{y}" r="7" fill="#c90" stroke="#555"/>'); t(590,y+5,f"{p} ({g})",13)
    s.append(f'<line x1="568" y1="{y}" x2="430" y2="{y}" stroke="{col[n]}" stroke-width="3"/>'); t(420,y+5,dst,14,"end")
for i,(p,g,dst,n) in enumerate(right):
    y=200+i*36; s.append(f'<circle cx="825" cy="{y}" r="7" fill="#c90" stroke="#555"/>'); t(810,y+5,f"{p}" + (f" ({g})" if g not in (p,'VBUS') else ""),13,"end")
    s.append(f'<line x1="832" y1="{y}" x2="970" y2="{y}" stroke="{col[n]}" stroke-width="3"/>'); t(980,y+5,dst,14)
s.append('<rect x="600" y="470" width="200" height="40" rx="6" fill="#fff4e6" stroke="#c60" stroke-width="2"/>'); t(700,495,"뒷면 BAT+ / BAT- 패드",13,"middle","bold")
t(700,530,"→ LiPo 400 mAh (보호회로 내장, 극성 주의)",13,"middle")
notes=["연결 메모",
"① OLED 2개는 SCLK·MOSI·DC·3V3·GND를 병렬로, CS만 따로 (왼쪽 D6, 오른쪽 D7).",
"② OLED RES 핀: 두 모듈 각각 10 kΩ로 3V3에 풀업 + 1 uF로 GND (RC 리셋). 모듈에 리셋 회로가 있으면 RES를 3V3에 직접.",
"③ MAX98357A: VIN은 3V3에 연결 (XIAO 5V 핀은 USB를 꽂았을 때만 전원이 나와서 배터리 사용 시 소리가 끊김).",
"    GAIN 미연결(9 dB), SD 핀 미연결(모듈 내장 1 MΩ 풀업 → (L+R)/2 모드). 스피커는 OUT+/OUT-.",
"④ 버튼은 6×6 택트, 한쪽은 GPIO, 다른 쪽은 GND (펌웨어가 내부 풀업 사용).",
"⑤ 터치 T1: 2×2 cm 동박테이프를 D0에 선으로 연결, 위에 테이프 한 겹 절연.",
"⑥ 배터리는 XIAO 뒷면 BAT 패드에 납땜. 충전은 XIAO의 USB-C (충전전류 100 mA → 400 mAh 완충 약 4~5시간).",
"⑦ XIAO의 사용자 LED(GPIO21)를 촬영 표시등으로 사용. IMU·연료게이지는 개발키트에서 생략(명세)."]
for i,n in enumerate(notes): t(60,600+i*30,n,15 if i==0 else 14,b="bold" if i==0 else "normal")
s.append("</svg>"); svg="\n".join(s)
open(OUT+"devkit_wiring.svg","w").write(svg); cairosvg.svg2png(bytestring=svg.encode(),write_to=OUT+"devkit_wiring.png",output_width=W)
