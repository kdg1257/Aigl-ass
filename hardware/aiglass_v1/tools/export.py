# Export JLCPCB gerbers + drill (zip) from a routed board.
import pcbnew, sys, os, zipfile, glob
src, outdir = sys.argv[1], sys.argv[2]
os.makedirs(outdir, exist_ok=True)
gdir = os.path.join(outdir, "gerber_tmp"); os.makedirs(gdir, exist_ok=True)
for f in glob.glob(gdir + "/*"): os.remove(f)
b = pcbnew.LoadBoard(src)
pc = pcbnew.PLOT_CONTROLLER(b); po = pc.GetPlotOptions()
po.SetOutputDirectory(gdir)
po.SetPlotFrameRef(False)
po.SetPlotValue(False); po.SetPlotReference(True)
po.SetSketchPadsOnFabLayers(False)
po.SetUseGerberProtelExtensions(True)
po.SetUseGerberX2format(False)
po.SetIncludeGerberNetlistInfo(False)
po.SetCreateGerberJobFile(False)
po.SetSubtractMaskFromSilk(True)
po.SetPlotViaOnMaskLayer(False)          # tented vias
po.SetUseAuxOrigin(False)
po.SetDrillMarksType(pcbnew.DRILL_MARKS_NO_DRILL_SHAPE)
po.SetScale(1); po.SetMirror(False); po.SetUseGerberAttributes(False)
layers = [("F_Cu", pcbnew.F_Cu), ("In1_Cu", pcbnew.In1_Cu), ("In2_Cu", pcbnew.In2_Cu), ("B_Cu", pcbnew.B_Cu),
          ("F_Mask", pcbnew.F_Mask), ("B_Mask", pcbnew.B_Mask), ("F_Paste", pcbnew.F_Paste), ("B_Paste", pcbnew.B_Paste),
          ("F_Silkscreen", pcbnew.F_SilkS), ("B_Silkscreen", pcbnew.B_SilkS), ("Edge_Cuts", pcbnew.Edge_Cuts)]
for name, lid in layers:
    pc.SetLayer(lid); pc.OpenPlotfile(name, pcbnew.PLOT_FORMAT_GERBER, name); pc.PlotLayer()
pc.ClosePlot()
dw = pcbnew.EXCELLON_WRITER(b)
dw.SetOptions(False, False, pcbnew.VECTOR2I(0, 0), False)   # mirror, minimalHeader, offset, mergeNPTH
dw.SetFormat(True)                                           # metric
dw.CreateDrillandMapFilesSet(gdir, True, False)
files = sorted(os.listdir(gdir))
zp = os.path.join(outdir, "aiglass_v1_gerbers.zip")
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
    for f in files: z.write(os.path.join(gdir, f), f)
print(files); print("zip", zp, os.path.getsize(zp))
