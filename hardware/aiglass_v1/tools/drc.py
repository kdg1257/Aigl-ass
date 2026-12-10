import pcbnew,sys,re,collections
b=pcbnew.LoadBoard(sys.argv[1])
if len(sys.argv)>2 and sys.argv[2]=="fill":
    pcbnew.ZONE_FILLER(b).Fill(b.Zones()); b.Save(sys.argv[1])
pcbnew.WriteDRCReport(b,'/tmp/drc.rpt',pcbnew.EDA_UNITS_MILLIMETRES,True)
t=open('/tmp/drc.rpt').read()
items=re.split(r'\n(?=\[)',t)
c=collections.Counter()
for it in items:
    m=re.match(r'\[(\w+)\]',it)
    if m and m.group(1)!='lib_footprint_issues': c[m.group(1)]+=1
print(dict(c))
show=sys.argv[3] if len(sys.argv)>3 else None
if show:
    for it in items:
        if it.startswith('['+show): print(re.sub(r'\s+',' ',it)[:240])
