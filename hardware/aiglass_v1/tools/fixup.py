# Post-route fixups: dedupe vias, GND zones on all layers (full connection, island removal),
# antenna keepout split (feed trace allowed on F.Cu).
import pcbnew, sys
from shapely.geometry import box
MM = pcbnew.FromMM
src, dst = sys.argv[1], sys.argv[2]
b = pcbnew.LoadBoard(src)
# 1) duplicate vias (same net, same position)
seen = {}; rm = []
for t in b.GetTracks():
    if t.GetClass() == "PCB_VIA":
        k = (t.GetNetCode(), t.GetPosition().x, t.GetPosition().y)
        if k in seen: rm.append(t)
        else: seen[k] = t
for t in rm: b.Remove(t)
print("dup vias removed", len(rm))
# 2) zones: drop existing GND zones and antenna keepout, recreate
gnd = b.FindNet("GND")
for z in list(b.Zones()):
    if z.GetIsRuleArea():
        if z.GetBoundingBox().GetLeft() > MM(80): b.Remove(z)   # antenna keepout
    elif z.GetNetname() == "GND":
        b.Remove(z)
ax0, ay0, ax1, ay1 = 3.0 + 79.9, 7.0, 3.0 + 88.0, 7.0 + (11.0 - 7.4)
antb = box(ax0, ay0, ax1, ay1)
def poly_zone(layer, poly, net=None, rule=None):
    z = pcbnew.ZONE(b)
    if rule:
        z.SetIsRuleArea(True); z.SetDoNotAllowCopperPour(True); z.SetDoNotAllowTracks(rule == "all"); z.SetDoNotAllowVias(True)
        z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
        ls = pcbnew.LSET()
        for l in layer: ls.AddLayer(l)
        z.SetLayerSet(ls)
    else:
        z.SetLayer(layer); z.SetNet(net)
        z.SetLocalClearance(MM(0.15)); z.SetMinThickness(MM(0.15))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    ps = pcbnew.SHAPE_POLY_SET(); ps.NewOutline()
    for (x, y) in list(poly.exterior.coords)[:-1]: ps.Append(MM(x), MM(y))
    z.SetOutline(ps)
    b.Add(z)
main = box(3.0, 7.0, 91.0, 18.0).difference(antb).buffer(-0.3, join_style=2)
adps = [box(3.0, 20.0, 26.0, 31.5).buffer(-0.3, join_style=2), box(29.0, 20.0, 52.0, 31.5).buffer(-0.3, join_style=2)]
for L in (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu):
    poly_zone(L, main, gnd)
    for a in adps: poly_zone(L, a, gnd)
poly_zone([pcbnew.F_Cu], antb.buffer(0.01, join_style=2), rule="pour")
poly_zone([pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu], antb.buffer(0.01, join_style=2), rule="all")
b.Save(dst)
print("saved", dst)
