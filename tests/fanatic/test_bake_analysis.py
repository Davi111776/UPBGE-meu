import importlib.util, os
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "ba", os.path.join(HERE, "..", "..", "scripts", "addons", "fanatic_studio", "bake_analysis.py"))
ba = importlib.util.module_from_spec(spec); spec.loader.exec_module(ba)

a = ba.analyze_nodes([{"type": "TEX_NOISE"}, {"type": "FRESNEL"}, {"type": "FRESNEL"},
                      {"type": "TEX_COORD", "used_outputs": ["Camera", "UV"]}, {"type": "BSDF_GLASS"}], animated=True)
assert a["procedural"] and len(a["warnings"]) == 4 + 0 + 0 or len(a["warnings"]) == 4, a["warnings"]
assert any("Camera" in w for w in a["warnings"]) and any("animado" in w for w in a["warnings"])
bake, const = ba.plan_channels({"base_color": {"linked": True}, "roughness": {"linked": False, "constant": 0.4},
                                "normal": {"linked": True}, "alpha": {"linked": False, "constant": 1.0}})
assert bake == ["base_color", "normal"] and const == {"roughness": 0.4, "alpha": 1.0}
assert ba.plan_channels({}, has_ao_node=True)[0] == ["ao"]
assert ba.eligibility(a, True, bake)[0]
assert not ba.eligibility({"procedural": False, "warnings": []}, True, bake)[0]
assert not ba.eligibility(a, False, bake)[0]
assert not ba.eligibility(a, True, [])[0]
assert not ba.eligibility(a, True, bake, already_baked=True)[0]
print("bake_analysis: ok")
