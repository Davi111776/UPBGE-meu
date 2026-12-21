# SPDX-License-Identifier: GPL-2.0-or-later
"""Módulo 8 (Scene Checker): regras puras, sem bpy."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "scripts", "addons", "fanatic_studio"))
import scene_checker_core as c

ok = 0
def check(cond, msg):
    global ok
    assert cond, msg
    ok += 1

def obj(name, tris=100, **kw):
    d = dict(name=name, type="MESH", visible=True, tris=tris, verts=tris // 2, slots=1, mesh=name, geom_hash="", has_lod=False, collider=None)
    d.update(kw)
    return d

snap = dict(objects=[obj("Predio", 90_000), obj("A", 100, mesh="m1", geom_hash="h"), obj("B", 100, mesh="m2", geom_hash="h"),
                     obj("Chao", 6000, has_lod=True), obj("Caixa", 3000, collider={"kind": "TRIANGLE_MESH", "dynamic": True})],
            materials=[dict(name="Mat", sig="x", users=1), dict(name="Mat.001", sig="x", users=1), dict(name="Outro", sig="y", users=1)],
            images=[dict(name="grande.png", w=4096, h=4096, path="", missing=False, used=True),
                    dict(name="sumiu.png", w=0, h=0, path="/x/sumiu.png", missing=True, used=True)],
            lights=[dict(name="L%d" % i, type="POINT", shadow=True) for i in range(6)],
            particles=[dict(object="Fumaca", count=20_000)],
            sounds=[dict(name="musica.wav", size=40 * 1024 * 1024, missing=False, path="")],
            libraries=[], camera=None, has_game_camera=False)
st, iss = c.check(snap, "PC_MID")
codes = {i["code"]: i for i in iss}
check(st["triangles"] == 90_000 + 200 + 6000 + 3000, "triângulos somados")
check(codes["CAMERA_MISSING"]["sev"] == c.ERROR and codes["FILE_MISSING"]["sev"] == c.ERROR, "erros")
check(iss[0]["sev"] == c.ERROR and iss[-1]["sev"] in (c.INFO, c.WARNING), "ordenado por severidade")
check(codes["MESH_DENSE"]["items"] == ["Predio"], "malha densa só o Predio (limite PC_MID 80k)")
check(set(codes["DUP_MATERIAL"]["items"]) == {"Mat", "Mat.001"}, "materiais duplicados")
check(set(codes["DUP_MESH"]["items"]) == {"A", "B"}, "malhas idênticas")
check(codes["TEX_BIG"]["items"] == ["grande.png"], "textura 4K no perfil PC_MID")
check(codes["SHADOWS"]["sev"] == c.WARNING and codes["PARTICLES"]["sev"] == c.WARNING and codes["AUDIO_BIG"]["sev"] == c.WARNING, "luzes/partículas/áudio")
check(codes["COLLIDER"]["items"] == ["Caixa"], "colisor de malha em objeto dinâmico")
check(set(codes["NO_LOD"]["items"]) == {"Predio"} or "Predio" in codes["NO_LOD"]["items"] and "Chao" not in codes["NO_LOD"]["items"], "LOD: Chao já tem")
# perfis mudam o resultado
_, hi = c.check(snap, "PC_HIGH")
check("TEX_BIG" not in {i["code"] for i in hi} and "MESH_DENSE" not in {i["code"] for i in hi}, "PC_HIGH tolera 4K e 90k tris")
_, an = c.check(snap, "ANDROID")
check("TEX_BIG" in {i["code"] for i in an}, "Android reclama de 4K")
# cena limpa
ok_snap = dict(objects=[obj("X", 500)], materials=[], images=[], lights=[], particles=[], sounds=[], libraries=[],
               camera=dict(name="Cam", clip_start=0.1, clip_end=500), has_game_camera=True)
check([i["code"] for i in c.check(ok_snap)[1]] == ["ALL_OK"], "cena sem problemas")
bad_cam = dict(ok_snap, camera=dict(name="Cam", clip_start=5, clip_end=1))
check(any(i["code"] == "CAMERA_CLIP" and i["sev"] == c.ERROR for i in c.check(bad_cam)[1]), "clip inválido")
check("Triângulos" in c.format_report("PC_MID", st, iss), "relatório")
print("OK: %d verificações" % ok)
