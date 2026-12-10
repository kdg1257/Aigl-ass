import pcbnew,sys,csv,collections
sys.path.insert(0,'.'); import netlist
b=pcbnew.LoadBoard(sys.argv[1]); out=sys.argv[2]
info={p["ref"]:p for p in netlist.parts}
# CPL origin = KiCad page origin, identical to the gerber origin (X = x, Y = -y)
bb=b.GetBoardEdgesBoundingBox(); ox,oy=bb.GetLeft(),bb.GetBottom()
rows=[]; groups=collections.OrderedDict()
for f in sorted(b.GetFootprints(),key=lambda f:f.GetReference()):
    r=f.GetReference(); p=info.get(r)
    if not p or p["dnp"] or not p["mpn"]: continue
    pos=f.GetPosition(); x=pos.x/1e6; y=-pos.y/1e6   # same page origin as gerbers / kicad-cli pos
    rows.append([r,f"{x:.3f}mm",f"{y:.3f}mm","Top",f"{f.GetOrientationDegrees()%360:.0f}"])
    key=(p["val"],p["fp"].split(":")[1],p["lcsc"],p["mpn"])
    groups.setdefault(key,[]).append(r)
with open(out+"/aiglass_v1_cpl_jlc.csv","w",newline="") as fh:
    w=csv.writer(fh); w.writerow(["Designator","Mid X","Mid Y","Layer","Rotation"]); w.writerows(rows)
with open(out+"/aiglass_v1_bom_jlc.csv","w",newline="") as fh:
    w=csv.writer(fh); w.writerow(["Comment","Designator","Footprint","LCSC Part #","MPN","Qty/panel"])
    for (val,fp,lcsc,mpn),refs in groups.items(): w.writerow([val,",".join(refs),fp,lcsc,mpn,len(refs)])
print(len(rows),"placements,",len(groups),"BOM lines; missing LCSC:",[ (k[0],v) for k,v in groups.items() if not k[2]])
