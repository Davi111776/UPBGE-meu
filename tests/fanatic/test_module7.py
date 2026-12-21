# SPDX-License-Identifier: GPL-2.0-or-later
"""Módulo 7 (animações no runtime) + miniaturas de modelos. Sem bpy: só lógica pura e numpy."""
import json, os, struct, sys, tempfile, types
ADDON = os.path.join(os.path.dirname(__file__), "..", "..", "scripts", "addons", "fanatic_studio")
sys.path.insert(0, ADDON)
import runtime_anim_core as core
import model_thumbs as mt

ok = 0
def check(c, m):
    global ok
    assert c, m
    ok += 1

# --- canais
check(core.split_group('modifiers["Bevel"].width') == ("MODIFIER", "Bevel"), "modifier")
check(core.split_group('constraints["Track"].influence') == ("CONSTRAINT", "Track"), "constraint")
check(core.split_group('["vida"]') == ("PROPERTY", "vida"), "idprop")
check(core.split_group('location') is None and core.split_group('pose.bones["a"].location') is None, "transform/pose")
check(core.channel_class('key_blocks["Smile"].value') == "SHAPE_KEY", "shape key")
check(core.channel_class('pose.bones["a"].rotation_quaternion') == "ARMATURE", "armature")
check(core.channel_class('rotation_euler') == "OBJECT", "obj")

# --- merge preserva edição, novo clip usa o range da action, sumido some
sc = [{"id": "OBJECT|A|Act", "kind": "OBJECT", "owner": "A", "action": "Act", "display": "Act",
       "range_start": 1.0, "range_end": 60.0, "unsupported": [], "channels": ""},
      {"id": "MODIFIER|A|FN_x", "kind": "MODIFIER", "owner": "A", "action": "FN_x", "display": "x",
       "range_start": 1.0, "range_end": 24.0, "unsupported": [], "channels": ""}]
m = core.merge_clips(sc, {"OBJECT|A|Act": {"speed": 2.5, "mode": "PLAY", "autoplay": False}, "OBJECT|B|Old": {"speed": 9}})
check(m[0]["speed"] == 2.5 and m[0]["mode"] == "PLAY" and not m[0]["autoplay"], "edição preservada")
check(m[1]["frame_end"] == 24 and m[1]["mode"] == "LOOP", "novo clip: padrão + range")
check(len(m) == 2, "clip removido some")
core.assign_layers(m)
check([c["layer"] for c in m] == [0, 1], "layers por objeto")
man = core.build_manifest(m, "Scene")
check(len(man["clips"]) == 2 and man["clips"][0]["end"] == 60 and man["clips"][0]["speed"] == 2.5, "manifesto")
m[0]["use_range"], m[0]["frame_start"], m[0]["frame_end"] = True, 10, 20
check(core.build_manifest(m)["clips"][0]["start"] == 10, "intervalo próprio")
m[1]["enabled"] = False
check(len(core.build_manifest(m)["clips"]) == 1, "desabilitado fora do manifesto")
m[1]["enabled"], m[0]["speed"] = True, 0
check(any(s == "ERROR" for s, _ in core.validate_clips(m)), "velocidade 0 é erro")
json.loads(core.manifest_text(man))

# --- script do jogo com bge falso
class Obj:
    def __init__(s, n): s.name, s.calls, s.playing = n, [], {}
    def playAction(s, *a): s.calls.append(a); s.playing[a[3]] = a[1]
    def stopAction(s, l): s.playing.pop(l, None)
    def isPlayingAction(s, l): return l in s.playing
    def getActionFrame(s, l): return 5.0
bge = types.ModuleType("bge")
bge.logic = types.SimpleNamespace(KX_ACTION_MODE_PLAY=0, KX_ACTION_MODE_LOOP=1, KX_ACTION_MODE_PING_PONG=2, expandPath=lambda p: p)
bge.types = types.SimpleNamespace(KX_PythonComponent=object)
sys.modules["bge"] = bge
import runtime_anim_game as g
objs = {"A": Obj("A")}
mgr = g.AnimationManager(types.SimpleNamespace(objects=objs, objectsInactive={}), man)
check(mgr.autoplay_all() == 1 and len(objs["A"].calls) == 1, "autoplay só toca o que está marcado (Act foi desmarcado)")
check(mgr.play("Act") and objs["A"].calls[-1][:4] == ("Act", 1, 60, 0) and objs["A"].calls[-1][6] == 0
      and objs["A"].calls[-1][9] == 2.5, "args do playAction (modo PLAY, velocidade 2.5)")
check(mgr.set_speed("Act", 3.0) and objs["A"].calls[-1][1] == 5.0 and objs["A"].calls[-1][9] == 3.0, "set_speed continua do frame atual")
check(mgr.stop("Act") and not mgr.is_playing("Act"), "stop")
check(not mgr.play("nao_existe"), "clip inexistente não quebra")

# --- miniaturas
d = tempfile.mkdtemp()
def uv_sphere(n=24):
    import math
    v, f = [], []
    for i in range(n + 1):
        for j in range(n):
            a, b = math.pi * i / n, 2 * math.pi * j / n
            v.append((math.sin(a) * math.cos(b), math.cos(a), math.sin(a) * math.sin(b)))
    for i in range(n):
        for j in range(n):
            p, q = i * n + j, i * n + (j + 1) % n
            f.append((p, q, p + n)); f.append((q, q + n, p + n))
    return v, f
v, f = uv_sphere()
with open(os.path.join(d, "bola.obj"), "w") as fh:
    fh.write("".join("v %f %f %f\n" % t for t in v) + "".join("f %d %d %d\n" % (a + 1, b + 1, c + 1) for a, b, c in f))
# glb mínimo: 1 triângulo, translação no nó
import numpy as np
pos = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0]], "<f4").tobytes()
gj = json.dumps({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],
                 "nodes": [{"mesh": 0, "translation": [1, 2, 3]}],
                 "meshes": [{"primitives": [{"attributes": {"POSITION": 0}}]}],
                 "buffers": [{"byteLength": len(pos)}], "bufferViews": [{"buffer": 0, "byteLength": len(pos)}],
                 "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"}]}).encode()
gj += b" " * (-len(gj) % 4)
glb = b"glTF" + struct.pack("<II", 2, 12 + 8 + len(gj) + 8 + len(pos)) + struct.pack("<II", len(gj), 0x4E4F534A) + gj + struct.pack("<II", len(pos), 0x004E4942) + pos
open(os.path.join(d, "tri.glb"), "wb").write(glb)
open(os.path.join(d, "x.fbx"), "wb").write(b"fbx")
open(os.path.join(d, "ruim.obj"), "w").write("lixo")
p, msg = mt.ensure_thumb(d, "bola.obj")
check(p and os.path.getsize(p) > 500, "png da esfera: " + msg)
im = np.zeros(1)
from_png = open(p, "rb").read(8)
check(from_png == b"\x89PNG\r\n\x1a\n", "assinatura PNG")
img = mt.render_mesh(*mt.load_mesh(os.path.join(d, "bola.obj")))
cov = (img[:, :, 3] > 0).mean()
check(0.35 < cov < 0.75, "esfera cobre ~pi/4 do quadro: %.2f" % cov)
check(img[img.shape[0] // 2, img.shape[1] // 2, 3] == 255 and img[0, 0, 3] == 0, "centro opaco, canto transparente")
p2, msg2 = mt.ensure_thumb(d, "tri.glb")
check(p2 is not None, "glb: " + msg2)
vv, tt = mt.load_mesh(os.path.join(d, "tri.glb"))
check(abs(vv[:, 0].min() - 1) < 1e-6 and abs(vv[:, 2].max() - 3) < 1e-6, "matriz do nó aplicada")
check(mt.ensure_thumb(d, "x.fbx")[0] is None, "fbx sem miniatura")
check(mt.ensure_thumb(d, "ruim.obj")[0] is None, "arquivo ruim não levanta exceção")
check(mt.ensure_thumb(d, "bola.obj")[0] == p, "cache reaproveitado")
print("OK: %d verificações" % ok)
