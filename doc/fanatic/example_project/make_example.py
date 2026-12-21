# SPDX-License-Identifier: GPL-2.0-or-later
"""Gera um projeto de exemplo da Fanatic Studio.

Como usar (dentro do Blender/UPBGE, com o addon 'Fanatic Studio' ativado):
    blender --background --python example_project/make_example.py -- SAIDA/exemplo.blend

Cria: um chão, um cubo, uma câmera definida como Game Camera e o
fanatic_project.json ao lado do .blend. STATUS: escrito, mas NÃO executado
no Blender real durante o Módulo 1.
"""
import os
import sys

import bpy

from fanatic_studio import project_config


def main():
    argv = sys.argv
    out = argv[argv.index("--") + 1] if "--" in argv else os.path.abspath("exemplo.blend")

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.mesh.primitive_plane_add(size=20)
    bpy.ops.mesh.primitive_cube_add(location=(0, 0, 1))
    bpy.ops.object.camera_add(location=(8, -8, 6), rotation=(1.1, 0, 0.78))
    cam = bpy.context.active_object
    cam.name = "GameCamera"

    scene = bpy.context.scene
    scene.camera = cam
    scene.fanatic.game_camera = cam
    scene.fanatic.project_name = "Exemplo Fanatic"

    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=out)
    project_config.write_config(project_config.project_file_path(out),
                                project_config.default_config("Exemplo Fanatic"))
    print("Exemplo criado em", out)


main()
