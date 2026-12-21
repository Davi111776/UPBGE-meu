import importlib
import json
import os
import re
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts", "addons"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import _fake_bpy  # noqa: E402

# Carrega só os módulos sem bpy diretamente (o pacote __init__ importa bpy).
bpy_fake = _fake_bpy.install()
fs = importlib.import_module("fanatic_studio")
project_config = fs.project_config
validation = fs.validation
version = fs.version


class ProjectConfigTests(unittest.TestCase):
    def test_roundtrip_and_atomic_write(self):
        with tempfile.TemporaryDirectory() as d:
            blend = os.path.join(d, "jogo.blend")
            path = project_config.project_file_path(blend)
            self.assertEqual(os.path.basename(path), "fanatic_project.json")
            project_config.write_config(path, project_config.default_config("Jogo", ("WINDOWS", "ANDROID", "XBOX")))
            data = project_config.read_config(path)
            self.assertEqual(data["project_name"], "Jogo")
            self.assertEqual(data["platforms"], ["WINDOWS", "ANDROID"])  # plataforma inválida descartada
            self.assertEqual([f for f in os.listdir(d) if f.endswith(".tmp")], [])

    def test_failed_write_keeps_previous_file(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "fanatic_project.json")
            project_config.write_config(path, project_config.default_config("Bom"))
            with self.assertRaises(TypeError):
                project_config.write_config(path, {"x": object()})
            self.assertEqual(project_config.read_config(path)["project_name"], "Bom")
            self.assertEqual([f for f in os.listdir(d) if f.endswith(".tmp")], [])

    def test_invalid_files(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "p.json")
            for content, frag in [("{nao json", "JSON inválido"),
                                  ("[]", "objeto JSON"),
                                  ('{"project_name":"a"}', "schema_version"),
                                  ('{"schema_version":99,"project_name":"a"}', "mais novo"),
                                  ('{"schema_version":1}', "project_name")]:
                with open(path, "w", encoding="utf-8") as fh:
                    fh.write(content)
                with self.assertRaises(ValueError) as cm:
                    project_config.read_config(path)
                self.assertIn(frag, str(cm.exception))


class ValidationTests(unittest.TestCase):
    def sev(self, issues):
        return [s for s, _ in issues]

    def test_unsaved_blend(self):
        self.assertIn(validation.ERROR, self.sev(validation.validate("", "", "", "")))

    def test_missing_project_file_and_camera(self):
        with tempfile.TemporaryDirectory() as d:
            issues = validation.validate(os.path.join(d, "a.blend"), "", "", "")
            self.assertEqual(self.sev(issues).count(validation.ERROR), 2)

    def test_scene_camera_only_is_warning(self):
        with tempfile.TemporaryDirectory() as d:
            blend = os.path.join(d, "a.blend")
            project_config.write_config(project_config.project_file_path(blend),
                                        project_config.default_config("A"))
            issues = validation.validate(blend, "", "", "Camera")
            self.assertEqual(self.sev(issues), [validation.WARNING])

    def test_all_good(self):
        with tempfile.TemporaryDirectory() as d:
            blend = os.path.join(d, "a.blend")
            project_config.write_config(project_config.project_file_path(blend),
                                        project_config.default_config("A"))
            self.assertEqual(self.sev(validation.validate(blend, "Cam", "CAMERA", "Cam")),
                             [validation.INFO])

    def test_non_camera_game_camera(self):
        with tempfile.TemporaryDirectory() as d:
            blend = os.path.join(d, "a.blend")
            project_config.write_config(project_config.project_file_path(blend),
                                        project_config.default_config("A"))
            self.assertIn(validation.ERROR, self.sev(validation.validate(blend, "Cubo", "MESH", "")))


class VersionSyncTests(unittest.TestCase):
    def test_cpp_header_matches_python(self):
        with open(os.path.join(ROOT, "source/fanatic/core/FN_version.h"), encoding="utf-8") as fh:
            text = fh.read()
        got = tuple(int(re.search(rf"FANATIC_VERSION_{n} (\d+)", text).group(1))
                    for n in ("MAJOR", "MINOR", "PATCH"))
        self.assertEqual(got, version.FANATIC_VERSION)
        schema = int(re.search(r"FANATIC_PROJECT_SCHEMA_VERSION (\d+)", text).group(1))
        self.assertEqual(schema, version.PROJECT_SCHEMA_VERSION)

    def test_bl_info_matches_version(self):
        self.assertEqual(fs.bl_info["version"], version.FANATIC_VERSION)
        self.assertEqual(fs.bl_info["blender"], (3, 6, 0))


class RegistrationFlowTests(unittest.TestCase):
    def test_register_unregister_roundtrip(self):
        fs.register()
        names = {c.__name__ for c in bpy_fake.registered}
        for expected in ("FanaticSceneSettings", "FANATIC_OT_create_project_file",
                         "FANATIC_OT_set_game_camera", "FANATIC_OT_validate_project",
                         "FANATIC_PT_project_sidebar", "FANATIC_PT_project_scene", "FANATIC_MT_menu"):
            self.assertIn(expected, names)
        self.assertTrue(hasattr(bpy_fake.types.Scene, "fanatic"))
        self.assertEqual(len(bpy_fake.types.VIEW3D_MT_editor_menus._items), 1)
        fs.unregister()
        self.assertEqual(bpy_fake.registered, [])
        self.assertFalse(hasattr(bpy_fake.types.Scene, "fanatic"))
        self.assertEqual(bpy_fake.types.VIEW3D_MT_editor_menus._items, [])
        self.assertEqual(bpy_fake._km.items, [])

    def test_operator_idnames_unique_and_prefixed(self):
        ops = importlib.import_module("fanatic_studio.operators")
        ids = [c.bl_idname for c in ops.classes]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertTrue(all(i.startswith("fanatic.") for i in ids))


if __name__ == "__main__":
    unittest.main(verbosity=2)
