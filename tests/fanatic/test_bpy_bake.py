# Requer o módulo 'bpy' (testado com bpy 5.0.1); a UPBGE 0.36.1 é base Blender 3.6.
import sys, os, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts", "addons"))
try:
    import bpy
except ImportError:
    print("bpy não instalado: teste pulado (pip install bpy, Python 3.11)"); sys.exit(0)
from fanatic_studio import material_bake as mb

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.mesh.primitive_cube_add()
cube = bpy.context.object
mat = bpy.data.materials.new("Proc"); mat.use_nodes = True
nt = mat.node_tree; pr = nt.nodes["Principled BSDF"]
noise = nt.nodes.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 8
ramp = nt.nodes.new("ShaderNodeValToRGB")
nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
nt.links.new(ramp.outputs["Color"], pr.inputs["Base Color"])
nt.links.new(noise.outputs["Fac"], pr.inputs["Roughness"])
cube.data.materials.append(mat)
plain = bpy.data.materials.new("Plain"); plain.use_nodes = True
cube.data.materials.append(plain)   # 2º material (não elegível) no mesmo objeto
d = mb.describe(mat)
print("describe:", d["eligible"], d["bake"], list(d["constants"]))
assert d["eligible"] and set(d["bake"]) == {"base_color", "roughness"}
assert not mb.describe(plain)["eligible"]

orig_engine = bpy.context.scene.render.engine
res = mb.bake_objects(bpy.context, [cube], 256, samples=4)
print(json.dumps(res, indent=1, ensure_ascii=False))
assert bpy.context.scene.render.engine == orig_engine
baked_items = [i for i in res["items"] if i["status"] == "baked"]
assert len(baked_items) == 1, res
bm = cube.material_slots[0].material
assert bm.name.endswith("_FanBaked") and bm.get("fanatic_baked_from") == "Proc"
assert cube.material_slots[1].material == plain
imgs = [n.image for n in bm.node_tree.nodes if n.type == 'TEX_IMAGE']
assert len(imgs) == 2
import numpy as np
for im in imgs:
    px = np.array(im.pixels[:]).reshape(-1, 4)
    print(im.name, im.colorspace_settings.name, "min/max", px[:, :3].min(), px[:, :3].max(), "std", px[:, :3].std())
    assert px[:, :3].std() > 0.01, "imagem baked sem variação"
assert bpy.data.materials["Proc"].use_fake_user and "Proc" in bpy.data.materials
assert not any(n.name == mb.TARGET_NODE for n in mat.node_tree.nodes)
assert not any(i.name.startswith("FanaticBakeDummy") for i in bpy.data.images)
# estado do material original intacto
assert mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].is_linked
r = mb.restore_originals([cube], delete_baked=False)
assert r == [("Cube", "Proc")] and cube.material_slots[0].material == mat and mb.BACKUP_PROP not in cube
print("restore ok; baked ainda existe:", "Proc_Cube_FanBaked" in bpy.data.materials)
# segundo bake após restaurar funciona; e delete_baked remove
res2 = mb.bake_objects(bpy.context, [cube], 256, samples=4)
assert any(i["status"] == "baked" for i in res2["items"])
mb.restore_originals([cube], delete_baked=True)
print("BAKE TEST OK")
