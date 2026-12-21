import importlib.util, os, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "ap", os.path.join(HERE, "..", "..", "scripts", "addons", "fanatic_studio", "asset_pipeline.py"))
ap = importlib.util.module_from_spec(spec); spec.loader.exec_module(ap)

# Valores iguais aos do teste C++ (FA_Assets).
assert ap.estimate_bytes(1024, 1024, "BC7") == 1398128
assert ap.estimate_bytes(1000, 600, "ASTC_6x6") == 357248
assert ap.estimate_bytes(2048, 2048, "RGBA8") == 22369620
assert ap.estimate_bytes(512, 512, "BC1", False) == 131072
p = ap.plan_texture("rock_albedo.png", 2048, 1024, False, "BALANCED", "DESKTOP")
assert (p["new_w"], p["new_h"], p["format"], p["resized"]) == (1024, 512, "BC1", True)
q = ap.plan_texture("rock_n.png", 512, 512, False, "QUALITY", "ANDROID")
assert q["role"] == "Normal" and q["format"] == "ASTC_4x4" and not q["resized"]
s = ap.plan_texture("x.png", 300, 100, True, "QUALITY", "DESKTOP", 256)
assert (s["new_w"], s["new_h"], s["format"]) == (256, 84, "BC7")
assert not ap.plan_texture("x.png", 128, 128, True, "PERFORMANCE", "DESKTOP", 2048)["resized"]
r = ap.plan_texture("ui_logo.png", 2048, 2048, True, "PERFORMANCE", "DESKTOP", rules=[{"match": "ui_", "skip": True}])
assert not r["resized"]  # regra de exceção

# Varredura, duplicados, referências, manifesto.
d = tempfile.mkdtemp()
for name, data in {"a/rock.png": b"X" * 10, "b/rock_copy.png": b"X" * 10, "c/old.png": b"Y",
                   "m/tree.fbx": b"Z", "fanatic_optimized/skip.png": b"W"}.items():
    os.makedirs(os.path.dirname(os.path.join(d, name)), exist_ok=True)
    open(os.path.join(d, name), "wb").write(data)
assets = ap.scan_assets(d)
assert sorted(a["id"] for a in assets) == ["a/rock.png", "b/rock_copy.png", "c/old.png", "m/tree.fbx"]
assert ap.find_duplicates(assets) == [["a/rock.png", "b/rock_copy.png"]]
res = ap.analyze_references(assets, {"Mat.001": ["a/rock.png"], "Mat.002": ["texturas/sumiu.png"]}, d)
assert res["missing"] == [("Mat.002", "texturas/sumiu.png")] and "c/old.png" in res["unused"] and "a/rock.png" not in res["unused"]
m = ap.manifest_text(assets, deps=[("m/tree.fbx", "a/rock.png")], roots=["m/tree.fbx"])
assert "dep m/tree.fbx a/rock.png" in m and m.count("asset ") == 4

# Redução de resolução.
c = np.full((8, 8, 4), 0.5, np.float32); c[..., 3] = 1
assert np.allclose(ap.downscale_rgba(c, 4, 4), c[:4, :4])
chk = np.zeros((8, 8, 4), np.float32); chk[..., 3] = 1
chk[::2, ::2, :3] = 1; chk[1::2, 1::2, :3] = 1
assert np.allclose(ap.downscale_rgba(chk, 4, 4)[..., :3], 0.5, atol=1e-5)
n = np.zeros((8, 8, 4), np.float32); n[..., 3] = 1
n[:, :4, :3] = np.array([1.0, 0.5, 0.5]) * 0.0 + np.array([0.5 + 0.35, 0.5, 0.5 + 0.35])  # inclinadas p/ +X
n[:, 4:, :3] = np.array([0.5 - 0.35, 0.5, 0.5 + 0.35])                                     # inclinadas p/ -X
out = ap.downscale_rgba(n, 1, 1, "Normal")[0, 0, :3] * 2 - 1
assert abs(np.linalg.norm(out) - 1) < 1e-4  # renormalizado
e = np.zeros((2, 1, 4), np.float32); e[0] = [1, 0, 0, 1]; e[1] = [0, 0, 0, 0]
o = ap.downscale_rgba(e, 1, 1)[0, 0]
assert np.allclose(o, [1, 0, 0, 0.5], atol=1e-5)  # sem franja escura: vermelho puro, alpha 0.5
rep = ap.format_report("T", [("a.png", "b.png", 100, 50, "")], [("c.png", "ok")], [("ERROR", "x")])
assert "CONVERTIDO" in rep and "MANTIDO" in rep
print("asset_pipeline: ok")
