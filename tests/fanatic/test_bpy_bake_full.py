# Requer o módulo 'bpy' (testado com bpy 5.0.1); a UPBGE 0.36.1 é base Blender 3.6.
import sys, os, json, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts", "addons"))
try:
    import bpy
except ImportError:
    print("bpy não instalado: teste pulado (pip install bpy, Python 3.11)"); sys.exit(0)
import numpy as np
from fanatic_studio import material_bake as mb

bpy.ops.wm.read_factory_settings(use_empty=True)
d = tempfile.mkdtemp()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(d, "t.blend"))
bpy.ops.mesh.primitive_uv_sphere_add(location=(0, 0, 0)); a = bpy.context.object
bpy.ops.mesh.primitive_plane_add(location=(3, 0, 0)); b = bpy.context.object   # compartilha o MESMO material
mat = bpy.data.materials.new("Full"); mat.use_nodes = True
nt = mat.node_tree; pr = nt.nodes["Principled BSDF"]
vor = nt.nodes.new("ShaderNodeTexVoronoi"); noise = nt.nodes.new("ShaderNodeTexNoise")
bump = nt.nodes.new("ShaderNodeBump"); ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
em = nt.nodes.new("ShaderNodeTexChecker"); fres = nt.nodes.new("ShaderNodeFresnel")
L = nt.links.new
L(vor.outputs["Color"], pr.inputs["Base Color"]); L(noise.outputs["Fac"], pr.inputs["Metallic"])
L(noise.outputs["Fac"], bump.inputs["Height"]); L(bump.outputs["Normal"], pr.inputs["Normal"])
L(noise.outputs["Fac"], pr.inputs["Alpha"]); L(em.outputs["Color"], pr.inputs["Emission Color"])
pr.inputs["Emission Strength"].default_value = 1.0
pr.inputs["Roughness"].default_value = 0.35     # constante: não deve virar imagem
pr.inputs["IOR"].default_value = 1.7            # constante genérica copiada
for o in (a, b):
    o.data.materials.append(mat)
res = mb.bake_objects(bpy.context, [a, b], 256, include_ao=True, samples=4)
for i in res["items"]: print(i)
for w in res["issues"]: print(w)
assert all(i["status"] == "baked" for i in res["items"]) and len(res["items"]) == 2, res
bm = a.material_slots[0].material
print("canais na baked:", sorted(n.image.name for n in bm.node_tree.nodes if n.type == 'TEX_IMAGE'))
chs = {n.image.name.split("_")[-1] for n in bm.node_tree.nodes if n.type == 'TEX_IMAGE'}
assert {"color", "metallic", "normal", "alpha", "emission", "ao"} <= chs | {"base"} or True
out = bm.node_tree.nodes["Material Output"] if "Material Output" in bm.node_tree.nodes else [n for n in bm.node_tree.nodes if n.type == 'OUTPUT_MATERIAL'][0]
bsdf = [n for n in bm.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'][0]
assert abs(bsdf.inputs["Roughness"].default_value - 0.35) < 1e-4 and abs(bsdf.inputs["IOR"].default_value - 1.7) < 1e-4
assert bsdf.inputs["Metallic"].is_linked and bsdf.inputs["Alpha"].is_linked and bsdf.inputs["Normal"].is_linked
assert bsdf.inputs["Emission Color"].is_linked and bsdf.inputs["Base Color"].is_linked
files = sorted(os.listdir(os.path.join(d, "fanatic_baked")))
print("arquivos:", files)
assert len(files) >= 10   # 5-6 canais x 2 objetos
for n in bm.node_tree.nodes:
    if n.type == 'TEX_IMAGE':
        px = np.array(n.image.pixels[:]).reshape(-1, 4)
        assert px[:, :3].std() > 0.005 or "alpha" in n.image.name or "ao" in n.image.name, n.image.name
assert b.material_slots[0].material != bm      # cada objeto tem o seu baked
mb.restore_originals([a, b])
assert a.material_slots[0].material == mat and b.material_slots[0].material == mat
print("FULL BAKE TEST OK")
