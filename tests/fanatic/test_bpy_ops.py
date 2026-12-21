# Requer o módulo 'bpy' (testado com bpy 5.0.1); a UPBGE 0.36.1 é base Blender 3.6.
import sys, os, tempfile, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts", "addons"))
try:
    import bpy
except ImportError:
    print("bpy não instalado: teste pulado (pip install bpy, Python 3.11)"); sys.exit(0)
import numpy as np
import fanatic_studio
fanatic_studio.register()

bpy.ops.wm.read_factory_settings(use_empty=True)
fanatic_studio.register() if not hasattr(bpy.types.Scene, "fanatic_assets") else None
d = tempfile.mkdtemp()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(d, "proj.blend"))
os.makedirs(os.path.join(d, "tex"))
def mkimg(name, w, h, alpha=False, fill=None):
    im = bpy.data.images.new(name, w, h, alpha=True)
    arr = np.random.rand(h, w, 4).astype(np.float32) if fill is None else np.tile(np.array(fill, np.float32), (h, w, 1))
    if not alpha: arr[..., 3] = 1
    im.pixels.foreach_set(arr.ravel())
    im.filepath_raw = os.path.join(d, "tex", name + ".png"); im.file_format = 'PNG'; im.save()
    return im
big = mkimg("wall_albedo", 2048, 1024)
nrm = mkimg("wall_n", 1024, 1024, fill=[0.5, 0.5, 1.0, 1.0])
mkimg("old_unused", 64, 64)
shutil.copy(os.path.join(d, "tex", "old_unused.png"), os.path.join(d, "tex", "old_unused_copy.png"))
ghost = bpy.data.images.load(os.path.join(d, "tex", "old_unused.png"))
ghost.filepath = "//tex/sumiu.png"                       # referência quebrada
bpy.ops.mesh.primitive_cube_add(); cube = bpy.context.object
mat = bpy.data.materials.new("Wall"); mat.use_nodes = True
nt = mat.node_tree; pr = nt.nodes["Principled BSDF"]
t1 = nt.nodes.new("ShaderNodeTexImage"); t1.image = big
t2 = nt.nodes.new("ShaderNodeTexImage"); t2.image = nrm
noise = nt.nodes.new("ShaderNodeTexNoise")
nt.links.new(t1.outputs["Color"], pr.inputs["Base Color"]); nt.links.new(noise.outputs["Fac"], pr.inputs["Roughness"])
cube.data.materials.append(mat)

st = bpy.context.scene.fanatic_assets
print(bpy.ops.fanatic.scan_assets())
print("itens:", [(i.path, i.used, i.duplicate_of) for i in st.items])
rep = bpy.data.texts["Fanatic Assets Report"].as_string(); print(rep)
assert "sumiu.png" in rep and "Duplicados" in rep
assert os.path.exists(os.path.join(d, "fanatic_assets.manifest"))
used = {i.path: i.used for i in st.items}
assert used["tex/wall_albedo.png"] and not used["tex/old_unused_copy.png"]

st.tex_profile = 'PERFORMANCE'; st.tex_platform = 'ANDROID'
print(bpy.ops.fanatic.optimize_textures())
print(bpy.data.texts["Fanatic Texture Report"].as_string())
outd = os.path.join(d, "fanatic_optimized", "performance_android_auto")
files = os.listdir(outd); print(files)
assert "wall_albedo.png" in files and "optimization.json" in files
chk = bpy.data.images.load(os.path.join(outd, "wall_albedo.png"))
assert tuple(chk.size) == (512, 256), chk.size
assert big.size[0] == 2048                               # original intacto
assert os.path.getsize(os.path.join(d, "tex", "wall_albedo.png")) > 1000

cube.select_set(True)
st.bake_resolution = '256'; st.bake_samples = 4
print(bpy.ops.fanatic.bake_materials())
print(bpy.data.texts["Fanatic Bake Report"].as_string())
assert cube.material_slots[0].material.name.endswith("_FanBaked")
print(bpy.ops.fanatic.restore_materials())
assert cube.material_slots[0].material == mat
fanatic_studio.unregister()
print("OPS TEST OK")
