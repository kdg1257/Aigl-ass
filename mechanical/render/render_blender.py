# AiGlass 제품 렌더 (Blender 4.0, Cycles)
# 사용: blender -b -P render_blender.py -- <stl_dir> <out_dir> [samples]
# stl_dir 에는 scad의 g_black / g_accent / g_glass / g_mirror / g_cam (.stl, 접힘은 *_f.stl) 가 있어야 함
import bpy, sys, math, os
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = argv[0], argv[1]
SAMPLES = int(argv[2]) if len(argv) > 2 else 96
os.makedirs(OUT, exist_ok=True)

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = SAMPLES
    sc.cycles.use_denoising = False  # 배포판 Blender에 OIDN 없을 수 있음
    sc.render.resolution_x, sc.render.resolution_y = 2000, 1250
    sc.render.film_transparent = False
    sc.view_settings.view_transform = 'AgX' if 'AgX' in [v.identifier for v in bpy.types.ColorManagedViewSettings.bl_rna.properties['view_transform'].enum_items] else 'Filmic'
    sc.view_settings.look = 'None'
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.92, 0.92, 0.93, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.06
    return sc

def mat(name, base, rough, metal=0.0, trans=0.0, ior=1.5, alpha=1.0, bump=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*base, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    b.inputs["IOR"].default_value = ior
    if "Transmission Weight" in b.inputs: b.inputs["Transmission Weight"].default_value = trans
    elif "Transmission" in b.inputs: b.inputs["Transmission"].default_value = trans
    b.inputs["Alpha"].default_value = alpha
    if bump > 0:   # MJF 특유의 미세한 표면 질감
        n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 900; n.inputs["Detail"].default_value = 2
        bn = nt.nodes.new("ShaderNodeBump"); bn.inputs["Strength"].default_value = bump; bn.inputs["Distance"].default_value = 0.00005
        nt.links.new(n.outputs["Fac"], bn.inputs["Height"]); nt.links.new(bn.outputs["Normal"], b.inputs["Normal"])
    return m

def imp(fn, material):
    path = os.path.join(SRC, fn)
    if not os.path.exists(path): return None
    if hasattr(bpy.ops.wm, "stl_import"): bpy.ops.wm.stl_import(filepath=path)
    else: bpy.ops.import_mesh.stl(filepath=path)
    o = bpy.context.selected_objects[0]
    o.scale = (0.001, 0.001, 0.001)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.shade_smooth()
    if hasattr(o.data, "use_auto_smooth"):
        o.data.use_auto_smooth = True; o.data.auto_smooth_angle = math.radians(35)
    o.data.materials.append(material)
    return o

def studio(sc):
    # 무한 배경(스윕)
    bpy.ops.mesh.primitive_plane_add(size=3, location=(0, 0.25, -0.045))
    floor = bpy.context.object
    floor.data.materials.append(mat("floor", (0.80, 0.80, 0.82), 0.6))
    bpy.ops.mesh.primitive_plane_add(size=3, location=(0, 1.0, 0.6), rotation=(math.radians(90), 0, 0))
    bpy.context.object.data.materials.append(floor.data.materials[0])
    def area(loc, rot, size, power, color=(1,1,1)):
        bpy.ops.object.light_add(type='AREA', location=loc, rotation=rot)
        l = bpy.context.object; l.data.size = size; l.data.energy = power; l.data.color = color
    area((0.35, -0.35, 0.45), (math.radians(50), 0, math.radians(45)), 0.6, 14)          # 키
    area((-0.45, -0.25, 0.25), (math.radians(65), 0, math.radians(-60)), 0.8, 6, (0.95,0.97,1))  # 필
    area((0, 0.5, 0.35), (math.radians(-60), 0, math.radians(180)), 0.5, 10)              # 림
    area((0, 0, 0.6), (0, 0, 0), 0.8, 4)                                                  # 탑

def cam(sc, loc, target, lens=85):
    bpy.ops.object.camera_add(location=loc)
    c = bpy.context.object; c.data.lens = lens
    d = Vector(target) - Vector(loc); c.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    c.data.dof.use_dof = True; c.data.dof.focus_distance = d.length; c.data.dof.aperture_fstop = 8
    sc.camera = c
    return c

COLORWAYS = {
  "tortoise": ((0.018,0.018,0.02), (0.32,0.17,0.07)),   # 검정 + 토터스 브로우
  "graphite": ((0.018,0.018,0.02), (0.20,0.21,0.22)),   # 올블랙 + 그래파이트 브로우
}
def scene(folded=False, cw="tortoise"):
    sc = reset(); studio(sc)
    black  = mat("nylon_black", COLORWAYS[cw][0], 0.55, bump=0.4)
    accent = mat("accent", COLORWAYS[cw][1], 0.35)
    metal  = mat("alu", (0.8, 0.8, 0.82), 0.25, metal=1.0)
    glass  = mat("smoke_pc", (0.25, 0.27, 0.3), 0.02, trans=0.9, ior=1.58)
    mirr   = mat("half_mirror", (0.85, 0.88, 0.92), 0.05, metal=0.6, trans=0.4)
    camg   = mat("cam_glass", (0.01, 0.01, 0.015), 0.05, metal=0.3)
    sfx = "_f" if folded else ""
    imp(f"g_black{sfx}.stl", black); imp(f"g_accent{sfx}.stl", accent)
    imp("g_glass.stl", glass); imp("g_mirror.stl", mirr); imp("g_cam.stl", camg); imp("g_metal.stl", metal)
    return sc

shots = [
  ("hero_34",   False, "tortoise", (0.24, 0.30, 0.10), (0.0, 0.0, 0.004), 70),
  ("front",     False, "tortoise", (0.0, 0.42, 0.03),  (0.0, 0.0, 0.004), 70),
  ("side_34",   False, "tortoise", (0.36, -0.06, 0.07),(0.02, -0.04, 0.0), 65),
  ("folded",    True,  "tortoise", (0.20, 0.30, 0.20), (0.0, 0.0, 0.0),  70),
  ("graphite_34", False, "graphite", (-0.26, 0.30, 0.09), (0.0, 0.0, 0.004), 70),
  ("camera_detail", False, "graphite", (0.13, 0.16, 0.035), (0.068, 0.03, 0.012), 100),
]
for name, folded, cw, loc, tgt, lens in shots:
    sc = scene(folded, cw)
    cam(sc, loc, tgt, lens)
    sc.render.filepath = os.path.join(OUT, f"product_{name}.png")
    bpy.ops.render.render(write_still=True)
    print("rendered", name)
