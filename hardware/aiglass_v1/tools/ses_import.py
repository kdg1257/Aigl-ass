import pcbnew, re, sys
def parse(s):
    tok=re.findall(r'\(|\)|"[^"]*"|[^\s()]+',s); st=[[]]
    for t in tok:
        if t=='(': st.append([])
        elif t==')': x=st.pop(); st[-1].append(x)
        else: st[-1].append(t.strip('"'))
    return st[0][0]
def find(node,key):
    for c in node:
        if isinstance(c,list) and c and c[0]==key: yield c
def import_ses(board,path):
    tree=parse(open(path).read())
    routes=next(find(tree,'routes')); res=next(find(routes,'resolution')); div=float(res[2])  # um per unit = 1/div
    k=1000/div  # nm per unit
    lay={board.GetLayerName(l):l for l in range(pcbnew.PCB_LAYER_ID_COUNT)}
    nw=nv=0
    for no in find(routes,'network_out'):
        for n in find(no,'net'):
            ni=board.FindNet(n[1])
            for w in find(n,'wire'):
                for p in find(w,'path'):
                    L=lay[p[1]]; wd=int(float(p[2])*k); pts=[float(v) for v in p[3:] if not isinstance(v,list)]
                    xy=[(int(pts[i]*k),int(-pts[i+1]*k)) for i in range(0,len(pts)-1,2)]
                    for a,b in zip(xy[:-1],xy[1:]):
                        t=pcbnew.PCB_TRACK(board); t.SetLayer(L); t.SetWidth(wd); t.SetStart(pcbnew.VECTOR2I(*a)); t.SetEnd(pcbnew.VECTOR2I(*b))
                        if ni: t.SetNet(ni)
                        board.Add(t); nw+=1
            for v in find(n,'via'):
                m=re.search(r'_(\d+):(\d+)_um',v[1]); d,dr=int(m.group(1))*1000,int(m.group(2))*1000
                x,y=int(float(v[2])*k),int(-float(v[3])*k)
                via=pcbnew.PCB_VIA(board); via.SetPosition(pcbnew.VECTOR2I(x,y)); via.SetWidth(d); via.SetDrill(dr); via.SetViaType(pcbnew.VIATYPE_THROUGH)
                via.SetLayerPair(pcbnew.F_Cu,pcbnew.B_Cu)
                if ni: via.SetNet(ni)
                board.Add(via); nv+=1
    return nw,nv
if __name__=="__main__":
    b=pcbnew.LoadBoard(sys.argv[1]); print(import_ses(b,sys.argv[2])); b.Save(sys.argv[3])
