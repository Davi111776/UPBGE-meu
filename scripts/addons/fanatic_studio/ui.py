# SPDX-License-Identifier: GPL-2.0-or-later
import bpy

from .version import FANATIC_VERSION_STR


def _draw_project(layout, context):
    fan = context.scene.fanatic
    col = layout.column(align=True)
    col.prop(fan, "project_name")
    col.prop(fan, "quality_profile")
    col.operator("fanatic.create_project_file", icon='FILE_NEW')
    layout.separator()
    col = layout.column(align=True)
    col.prop(fan, "game_camera")
    col.operator("fanatic.set_game_camera", icon='CAMERA_DATA')
    layout.separator()
    layout.operator("fanatic.validate_project", icon='CHECKMARK')


class FANATIC_PT_project_sidebar(bpy.types.Panel):
    bl_label = "Project"
    bl_idname = "FANATIC_PT_project_sidebar"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"

    def draw(self, context):
        self.layout.label(text=f"Fanatic Studio {FANATIC_VERSION_STR}")
        _draw_project(self.layout, context)


class FANATIC_PT_project_scene(bpy.types.Panel):
    bl_label = "Fanatic Project"
    bl_idname = "FANATIC_PT_project_scene"
    bl_space_type = 'PROPERTIES'
    bl_region_type = 'WINDOW'
    bl_context = "scene"

    def draw(self, context):
        _draw_project(self.layout, context)


class FANATIC_MT_menu(bpy.types.Menu):
    bl_label = "Fanatic"
    bl_idname = "FANATIC_MT_menu"

    def draw(self, _context):
        layout = self.layout
        layout.operator("fanatic.create_project_file", icon='FILE_NEW')
        layout.operator("fanatic.set_game_camera", icon='CAMERA_DATA')
        layout.separator()
        layout.operator("fanatic.validate_project", icon='CHECKMARK')


def _draw_header_menu(self, _context):
    self.layout.menu(FANATIC_MT_menu.bl_idname)


classes = (FANATIC_PT_project_sidebar, FANATIC_PT_project_scene, FANATIC_MT_menu)
_keymaps = []


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.VIEW3D_MT_editor_menus.append(_draw_header_menu)

    wm = bpy.context.window_manager
    kc = wm.keyconfigs.addon
    if kc:
        km = kc.keymaps.new(name="3D View", space_type='VIEW_3D')
        kmi = km.keymap_items.new("fanatic.validate_project", 'F', 'PRESS',
                                  ctrl=True, shift=True, alt=True)
        _keymaps.append((km, kmi))


def unregister():
    for km, kmi in _keymaps:
        km.keymap_items.remove(kmi)
    _keymaps.clear()
    bpy.types.VIEW3D_MT_editor_menus.remove(_draw_header_menu)
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
