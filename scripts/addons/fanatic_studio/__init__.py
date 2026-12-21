# SPDX-License-Identifier: GPL-2.0-or-later
# Fanatic Studio - fundação do editor (Módulo 1)
# Autor: Davi O.

bl_info = {
    "name": "Fanatic Studio",
    "author": "Davi O.",
    "version": (0, 2, 0),
    "blender": (3, 6, 0),
    "location": "3D Viewport > Sidebar > Fanatic / Properties > Scene",
    "description": "Fundação do editor Fanatic Studio: projeto, Game Camera, validação",
    "category": "Game Engine",
}

if "bpy" in locals():
    import importlib
    for _m in (version, project_config, validation, runtime_data, asset_pipeline, bake_analysis, material_bake, properties, operators, ui, assets_ui, model_thumbs, runtime_anim_core, runtime_anim, scene_checker_core, scene_checker):
        importlib.reload(_m)
else:
    from . import version, project_config, validation, runtime_data, asset_pipeline, bake_analysis, material_bake, properties, operators, ui, assets_ui, model_thumbs, runtime_anim_core, runtime_anim, scene_checker_core, scene_checker  # noqa: F401
    import bpy  # noqa: F401


def register():
    properties.register()
    operators.register()
    ui.register()
    assets_ui.register()
    runtime_anim.register()
    scene_checker.register()


def unregister():
    scene_checker.unregister()
    runtime_anim.unregister()
    assets_ui.unregister()
    ui.unregister()
    operators.unregister()
    properties.unregister()
