import sys, uuid, re
sys.path.insert(0,'.'); import netlist
U=lambda: str(uuid.uuid4())
ESP={1:'LNA_IN',2:'VDD3P3',3:'VDD3P3',4:'CHIP_PU',5:'GPIO0',6:'GPIO1/T1',7:'GPIO2/T2',8:'GPIO3/T3',9:'GPIO4',10:'GPIO5',11:'GPIO6',12:'GPIO7',13:'GPIO8',14:'GPIO9',15:'GPIO10',16:'GPIO11',17:'GPIO12',18:'GPIO13',19:'GPIO14',20:'VDD3P3_RTC',21:'GPIO15',22:'GPIO16',23:'GPIO17',24:'GPIO18',25:'GPIO19/D-',26:'GPIO20/D+',27:'GPIO21',28:'SPICS1',29:'VDD_SPI',30:'SPIHD',31:'SPIWP',32:'SPICS0',33:'SPICLK',34:'SPIQ',35:'SPID',36:'GPIO48',37:'GPIO47',38:'GPIO33',39:'GPIO34',40:'GPIO35',41:'GPIO36',42:'GPIO37',43:'GPIO38',44:'GPIO39',45:'GPIO40',46:'VDD3P3_CPU',47:'GPIO41',48:'GPIO42',49:'GPIO43',50:'GPIO44',51:'GPIO45',52:'GPIO46',53:'XTAL_N',54:'XTAL_P',55:'VDDA',56:'VDDA',57:'GND(EP)'}
NAMES={"U1":ESP,
"U2":{1:'/CS',2:'DO',3:'IO2',4:'GND',5:'DI',6:'CLK',7:'IO3',8:'VCC'},
"U4":{1:'SYS',2:'BAT',3:'/PG',4:'/CE',5:'GND',6:'TS/MR',7:'SDA',8:'SCL',9:'/INT',10:'IN',11:'EP'},
"U5":{1:'CTG',2:'CELL',3:'VDD',4:'GND',5:'/ALRT',6:'QSTRT',7:'SCL',8:'SDA',9:'EP'},
"U6":{1:'VOUT',2:'L2',3:'PGND',4:'L1',5:'VIN',6:'EN',7:'PS/SYNC',8:'VINA',9:'GND',10:'FB',11:'EP'},
"U9":{1:'DIN',2:'GAIN_SLOT',3:'GND',4:'SD_MODE',5:'NC',6:'NC',7:'VDD',8:'VDD',9:'OUTP',10:'OUTN',11:'GND',12:'NC',13:'NC',14:'LRCLK',15:'GND',16:'BCLK',17:'EP'},
"U10":{1:'SCL',2:'CS',3:'SA0',4:'SDA',5:'RES',6:'GND',7:'GND',8:'GND',9:'VDD',10:'VDD_IO',11:'INT2',12:'INT1'},
"MK1":{1:'DATA',2:'SEL',3:'GND',4:'CLK',5:'VDD'},
"U3":{1:'IO1',2:'GND',3:'IO2',4:'IO2',5:'VBUS',6:'IO1'},
"U7":{1:'GND',2:'VOUT',3:'VIN'},"U8":{1:'GND',2:'VOUT',3:'VIN'},"Y1":{1:'XIN',2:'GND',3:'XOUT',4:'GND'},
"J2":{1:'NC',2:'AGND',3:'SIOD',4:'AVDD',5:'SIOC',6:'RESET',7:'VSYNC',8:'PWDN',9:'HREF',10:'DVDD',11:'DOVDD',12:'Y9',13:'XCLK',14:'Y8',15:'DGND',16:'Y7',17:'PCLK',18:'Y6',19:'Y2',20:'Y5',21:'Y3',22:'Y4',23:'Y1',24:'Y0'},
}
OLEDN={1:'NC',2:'C2P',3:'C2N',4:'C1P',5:'C1N',6:'VBAT',7:'NC',8:'VSS',9:'VDD',10:'BS0',11:'BS1',12:'BS2',13:'CS#',14:'RES#',15:'D/C#',16:'R/W#',17:'E/RD#',18:'D0/SCLK',19:'D1/SDIN',20:'D2',21:'D3',22:'D4',23:'D5',24:'D6',25:'D7',26:'IREF',27:'VCOMH',28:'VCC',29:'VLSS',30:'NC'}
NAMES["JA1"]=OLEDN; NAMES["JB1"]=OLEDN
def pinlist(p):
    pads=[k for k in p["pads"]]
    def key(k):
        m=re.match(r'([A-Z]*)(\d+)',k) if k else None
        return (m.group(1),int(m.group(2))) if m else (k,0)
    pads=sorted(set(pads),key=key)
    nm=NAMES.get(p["ref"],{})
    out=[]
    for k in pads:
        n=nm.get(int(k)) if k.isdigit() else None
        out.append((k, n or (k if p["ref"].startswith("J1") else (p["pads"][k] or k))))
    return out
syms={}; body=[]
GRID=2.54
def symdef(p):
    name=p["ref"]  # one symbol per instance keeps it simple and exact
    pins=pinlist(p)
    two=len(pins)<=2
    if two:
        s=f'''  (symbol "aiglass:{name}" (pin_names (offset 0) hide) (in_bom yes) (on_board yes)
    (symbol "{name}_0_1" (rectangle (start -1.016 -2.032) (end 1.016 2.032) (stroke (width 0.254) (type default)) (fill (type none))))
    (symbol "{name}_1_1"
'''
        for i,(k,n) in enumerate(pins):
            y=3.81 if i==0 else -3.81; ang=270 if i==0 else 90
            s+=f'      (pin passive line (at 0 {y} {ang}) (length 1.778) (name "{n}" (effects (font (size 1 1)))) (number "{k}" (effects (font (size 1 1)))))\n'
        s+="    )\n  )\n"; return s,[(k,0,(3.81 if i==0 else -3.81)) for i,(k,n) in enumerate(pins)],(2.0,4.0)
    nl=(len(pins)+1)//2; h=nl*GRID
    w=17.78 if len(pins)>6 else 12.7
    s=f'''  (symbol "aiglass:{name}" (pin_names (offset 1.016)) (in_bom yes) (on_board yes)
    (symbol "{name}_0_1" (rectangle (start {-w/2} {h/2+GRID/2}) (end {w/2} {-h/2-GRID/2}) (stroke (width 0.254) (type default)) (fill (type background))))
    (symbol "{name}_1_1"
'''
    pos=[]
    for i,(k,n) in enumerate(pins):
        left=i<nl; j=i if left else i-nl
        y=h/2-j*GRID; x=-w/2-2.54 if left else w/2+2.54
        ang=0 if left else 180
        s+=f'      (pin passive line (at {x:.2f} {y:.2f} {ang}) (length 2.54) (name "{n}" (effects (font (size 1 1)))) (number "{k}" (effects (font (size 1 1)))))\n'
        pos.append((k,x,y))
    s+="    )\n  )\n"; return s,pos,(w+10,h+6)
groups=[("SoC / Flash / RF",["U1","U2","Y1","C1","C2","R1","C3","C4","C5","C6","C7","C8","C9","R2","R3","R4","R5","R6","C10","R7","C11","AE1","LD1","LD2","TP4","TP5"]),
("USB-C / Charger / Gauge / 3V3",["J1","R8","R9","U3","U4","C12","C13","C14","R10","U5","C15","U6","L1","C16","C17","C18","BT1","BT2","SW1","SW2","TP6","TP7","TP8","TP9"]),
("Camera (OV5640 24-pin DVP)",["J2","U7","U8","C19","C20","C21","R11","C22"]),
("Audio / IMU / Mic / Touch",["U9","R12","C23","C24","SP1","SP2","U10","C25","MK1","C26","TP1","TP2","TP3"]),
("Hinge wire pads",[f"H{i}" for i in range(1,11)]),
("OLED adapter A (left pod)",[p["ref"] for p in netlist.parts if p["board"]=="oledA"]),
("OLED adapter B (right pod)",[p["ref"] for p in netlist.parts if p["board"]=="oledB"])]
byref={p["ref"]:p for p in netlist.parts}
assert sum(len(g[1]) for g in groups)==len(netlist.parts), (sum(len(g[1]) for g in groups),len(netlist.parts))
libsyms=[]; inst=[]; labels=[]; texts=[]
# region origins on A2-ish sheet (594x420)
regions=[(20,30,250),(290,30,280),(20,230,250),(290,230,140),(450,230,120),(20,330,250),(290,330,250)]
for (title,refs),(ox,oy,wreg) in zip(groups,regions):
    texts.append((ox,oy-8,title))
    x,y,rowh=ox,oy,0
    for r in refs:
        p=byref[r]; s,pos,(w,h)=symdef(p); libsyms.append(s)
        w=max(w,14); 
        if x+w>ox+wreg: x=ox; y+=rowh+8; rowh=0
        cx,cy=x+w/2,y+h/2
        cx=round(cx/1.27)*1.27; cy=round(cy/1.27)*1.27
        inst.append((p,cx,cy))
        for (k,px,py) in pos:
            n=p["pads"].get(k,"")
            ax,ay=cx+px,cy-py
            if n:
                side=0 if px<0 else 180
                if abs(px)<0.01: side=90 if py>0 else 270
                labels.append((n,ax,ay,{0:180,180:0,90:90,270:270}[side]))
            else:
                labels.append(("__NC__",ax,ay,0))
        x+=w+6; rowh=max(rowh,h)
out=['(kicad_sch (version 20230121) (generator aiglass_ws1)',f'  (uuid {U()})','  (paper "A2")',
 '  (title_block (title "AiGlass v1 main board + OLED adapters") (date "2026-12-10") (rev "1.0") (company "AiGlass DIY / WS1") (comment 1 "Generated from netlist.py — PCB built from the same source"))',
 '  (lib_symbols']
out+=libsyms; out.append('  )')
for (x,y,t) in texts: out.append(f'  (text "{t}" (at {x} {y} 0) (effects (font (size 3 3) bold) (justify left)) (uuid {U()}))')
for (p,cx,cy) in inst:
    props=[("Reference",p["ref"],-0.0,-3),("Value",p["val"],0,3),("Footprint",p["fp"],0,6),("Datasheet","",0,0),("MPN",p["mpn"],0,0),("LCSC",p["lcsc"],0,0)]
    s=f'  (symbol (lib_id "aiglass:{p["ref"]}") (at {cx} {cy} 0) (unit 1) (in_bom {"no" if p["dnp"] else "yes"}) (on_board yes) (dnp {"yes" if p["dnp"] else "no"}) (uuid {U()})\n'
    for i,(k,v,dx,dy) in enumerate(props):
        hide="" if k in("Reference","Value") else " hide"
        s+=f'    (property "{k}" "{v}" (at {cx+dx:.2f} {cy-dy - (0 if k!="Reference" else 0):.2f} 0) (effects (font (size 1.27 1.27)){hide}))\n'
    s+='  )'; out.append(s)
for (n,x,y,a) in labels:
    if n=="__NC__": out.append(f'  (no_connect (at {x:.2f} {y:.2f}) (uuid {U()}))')
    else: out.append(f'  (label "{n}" (at {x:.2f} {y:.2f} {a}) (fields_autoplaced) (effects (font (size 1 1)) (justify {"right" if a==180 else "left"})) (uuid {U()}))')
out.append('  (sheet_instances (path "/" (page "1")))\n)')
open('out/aiglass_v1.kicad_sch','w').write("\n".join(out))
print("symbols",len(inst),"labels",len(labels))
