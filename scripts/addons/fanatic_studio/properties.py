# SPDX-License-Identifier: GPL-2.0-or-later
import bpy
from bpy.props import EnumProperty, PointerProperty, StringProperty


def _camera_poll(_self, obj):
    return obj.type == 'CAMERA'


class FanaticSceneSettings(bpy.types.PropertyGroup):
    """Configurações de autoria por cena, salvas dentro do .blend."""

    game_camera: PointerProperty(
        name="Game Camera",
        description="Câmera usada pelo jogo (Play/exportação). "
                    "Independente da vista livre do editor",
        type=bpy.types.Object,
        poll=_camera_poll,
    )
    quality_profile: EnumProperty(
        name="Quality Profile",
        description="Perfil de qualidade do projeto (aplicado pelos módulos "
                    "de renderer/otimização; neste módulo só é armazenado)",
        items=[
            ('LOW', "Low", ""),
            ('MEDIUM', "Medium", ""),
            ('HIGH', "High", ""),
            ('CUSTOM', "Custom", ""),
        ],
        default='MEDIUM',
    )
    project_name: StringProperty(
        name="Project Name",
        description="Nome do projeto (espelha fanatic_project.json)",
        default="",
    )


classes = (FanaticSceneSettings,)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.Scene.fanatic = PointerProperty(type=FanaticSceneSettings)


def unregister():
    del bpy.types.Scene.fanatic
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
