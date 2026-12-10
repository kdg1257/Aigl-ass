# Rip up all routing of nets that pass through a local box (keeping ESP32 prefanout), so they can be rerouted.
import pcbnew, sys
src, dst, x0, x1 = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
keep_extra = set(sys.argv[5].split(",")) if len(sys.argv) > 5 else set()
b = pcbnew.LoadBoard(src)
u1 = b.FindFootprintByReference("U1").GetPosition()
def prefan(t):
    p = t.GetPosition() if t.GetClass() == "PCB_VIA" else t.GetStart()
    q = t.GetPosition() if t.GetClass() == "PCB_VIA" else t.GetEnd()
    d = max(abs(p.x - u1.x), abs(p.y - u1.y), abs(q.x - u1.x), abs(q.y - u1.y)) / 1e6
    if t.GetClass() == "PCB_VIA": return d < 3.0 or (abs(p.x - u1.x) < 1.3e6 and abs(p.y - u1.y) < 1.3e6)
    return d < 3.6 and t.GetLength() / 1e6 < 0.9 and t.GetWidth() < 130000
X0, X1 = 3.0 + x0, 3.0 + x1
nets = set()
for t in b.GetTracks():
    if prefan(t): continue
    xs = [t.GetPosition().x] if t.GetClass() == "PCB_VIA" else [t.GetStart().x, t.GetEnd().x]
    if any(X0 * 1e6 <= x <= X1 * 1e6 for x in xs) and t.GetY() < 18.5e6: nets.add(t.GetNetname())
nets -= {"GND"} | keep_extra
rm = [t for t in b.GetTracks() if t.GetNetname() in nets and not prefan(t)]
for t in rm: b.Remove(t)
print("ripped nets", len(nets), sorted(nets), "items", len(rm))
b.Save(dst)
