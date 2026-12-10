import pcbnew,sys,re
b=pcbnew.LoadBoard(sys.argv[1])
t=open(sys.argv[3]).read(); rm=[]
for it in re.split(r'\n(?=\[)',t):
    m=re.match(r'\[(via_dangling|track_dangling)\]',it)
    if not m: continue
    pos=re.search(r'@\(([\d.]+) mm, ([\d.]+) mm\): (Via|Track) \[([^\]]+)\]',it); ln=re.search(r'length ([\d.]+) mm',it); ln=float(ln.group(1)) if ln else None
    x,y,kind,net=float(pos.group(1)),float(pos.group(2)),pos.group(3),pos.group(4)
    if net=='GND': continue
    LOCKSKIP=True
    for tr in b.GetTracks():
        if tr.GetNetname()!=net: continue
        if kind=='Via' and tr.GetClass()=='PCB_VIA' and abs(tr.GetPosition().x/1e6-x)<0.002 and abs(tr.GetPosition().y/1e6-y)<0.002: rm.append(tr)
        if kind=='Track' and tr.GetClass()!='PCB_VIA' and abs(tr.GetLength()/1e6-ln)<0.002:
            for p in (tr.GetStart(),tr.GetEnd()):
                if abs(p.x/1e6-x)<0.002 and abs(p.y/1e6-y)<0.002: rm.append(tr); break
for tr in set(rm): b.Remove(tr)
print('removed',len(set(rm))); b.Save(sys.argv[2])
