import importlib.util, os, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
# carrega só runtime_data.py (não depende de bpy), sem importar o pacote do addon
spec = importlib.util.spec_from_file_location(
    "runtime_data", os.path.join(HERE, "..", "..", "scripts", "addons", "fanatic_studio", "runtime_data.py"))
rd = importlib.util.module_from_spec(spec); spec.loader.exec_module(rd)

d = rd.empty_data()
assert d["start_scene"] == "MainMenu" and d["scenes"][0]["name"] == "MainMenu"
assert any(s == "ERROR" for s, _ in rd.validate_runtime_data(d))  # sem câmera
d["cameras"] = [{"name": "Jogo", "fov": 60, "near": 0.1, "far": 500}]
d["game_camera"] = "Jogo"
d["scenes"] = [{"name": "Vila", "spawns": []}, {"name": "Caverna", "spawns": [{"name": "entrada"}]}]
d["start_scene"] = "Vila"
d["cutscenes"] = [{"name": "intro"}]
d["triggers"] = [{"id": "t1", "scene": "Vila", "target_scene": "Caverna", "spawn_point": "entrada", "cutscene": "intro"}]
assert rd.validate_runtime_data(d) == [("INFO", "Dados de runtime válidos.")]
d["triggers"].append({"id": "t1", "target_scene": "Nada"})
msgs = [m for _, m in rd.validate_runtime_data(d)]
assert any("duplicado" in m for m in msgs) and any("não existe" in m for m in msgs)
d["triggers"] = []
d["cameras"][0]["fov"] = 200
assert any("FOV" in m for _, m in rd.validate_runtime_data(d))
p = os.path.join(tempfile.mkdtemp(), "fanatic_runtime.json")
rd.write_runtime_data(p, d)
assert rd.read_runtime_data(p)["start_scene"] == "Vila"
print("runtime_data: ok")
