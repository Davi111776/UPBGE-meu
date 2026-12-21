# SPDX-License-Identifier: GPL-2.0-or-later
import os

import bpy
from bpy.props import StringProperty

from . import project_config, runtime_data, validation
from .version import FANATIC_VERSION_STR


class FANATIC_OT_create_project_file(bpy.types.Operator):
    """Cria fanatic_project.json ao lado do .blend e registra o nome do projeto"""
    bl_idname = "fanatic.create_project_file"
    bl_label = "Create Project File"
    bl_options = {'REGISTER'}

    project_name: StringProperty(name="Project Name", default="")

    @classmethod
    def poll(cls, context):
        return bool(bpy.data.filepath)

    def invoke(self, context, _event):
        if not self.project_name:
            self.project_name = (context.scene.fanatic.project_name
                                 or bpy.path.display_name_from_filepath(bpy.data.filepath))
        return context.window_manager.invoke_props_dialog(self)

    def execute(self, context):
        name = self.project_name.strip()
        if not name:
            self.report({'ERROR'}, "Informe um nome de projeto.")
            return {'CANCELLED'}
        path = project_config.project_file_path(bpy.data.filepath)
        try:
            data = project_config.default_config(name)
            project_config.write_config(path, data)
        except OSError as exc:
            self.report({'ERROR'}, f"Não foi possível gravar {path}: {exc}")
            return {'CANCELLED'}
        # Cena MainMenu padrão (cena normal; pode ser editada ou excluída) + dados de runtime.
        try:
            if runtime_data.DEFAULT_MENU_SCENE not in bpy.data.scenes:
                bpy.data.scenes.new(runtime_data.DEFAULT_MENU_SCENE)
            rt_path = runtime_data.runtime_file_path(bpy.data.filepath)
            if not os.path.exists(rt_path):
                runtime_data.write_runtime_data(rt_path, runtime_data.empty_data())
        except OSError as exc:
            self.report({'WARNING'}, f"MainMenu criada, mas fanatic_runtime.json falhou: {exc}")
        context.scene.fanatic.project_name = name
        self.report({'INFO'}, f"Projeto '{name}' criado (Fanatic {FANATIC_VERSION_STR}).")
        return {'FINISHED'}


class FANATIC_OT_set_game_camera(bpy.types.Operator):
    """Usa o objeto ativo (uma câmera) como Game Camera da cena"""
    bl_idname = "fanatic.set_game_camera"
    bl_label = "Use Active Camera as Game Camera"
    bl_options = {'REGISTER', 'UNDO'}

    @classmethod
    def poll(cls, context):
        obj = context.active_object
        return obj is not None and obj.type == 'CAMERA'

    def execute(self, context):
        context.scene.fanatic.game_camera = context.active_object
        self.report({'INFO'}, f"Game Camera: {context.active_object.name}")
        return {'FINISHED'}


class FANATIC_OT_validate_project(bpy.types.Operator):
    """Verifica a fundação do projeto (arquivo de projeto e Game Camera)"""
    bl_idname = "fanatic.validate_project"
    bl_label = "Validate Project"

    def execute(self, context):
        scene = context.scene
        cam = scene.fanatic.game_camera
        issues = validation.validate(
            bpy.data.filepath,
            cam.name if cam else "",
            cam.type if cam else "",
            scene.camera.name if scene.camera else "",
        )
        level = {validation.ERROR: 'ERROR', validation.WARNING: 'WARNING', validation.INFO: 'INFO'}
        worst = 'INFO'
        for sev, msg in issues:
            self.report({level[sev]}, msg)
            if sev == validation.ERROR:
                worst = 'ERROR'
        return {'CANCELLED'} if worst == 'ERROR' else {'FINISHED'}


classes = (
    FANATIC_OT_create_project_file,
    FANATIC_OT_set_game_camera,
    FANATIC_OT_validate_project,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)


def unregister():
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
