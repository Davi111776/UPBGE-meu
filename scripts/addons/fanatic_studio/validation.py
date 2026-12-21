# SPDX-License-Identifier: GPL-2.0-or-later
"""Validação básica da fundação do projeto.

Nível de severidade segue o plano (Módulo 8): INFO, WARNING, ERROR.
Este é só o embrião; o Scene Checker completo é trabalho do Módulo 8 e o
Runtime Compatibility Checker, do Módulo 7.
Sem dependência de bpy: recebe valores simples.
"""

import os

from . import project_config

INFO, WARNING, ERROR = "INFO", "WARNING", "ERROR"


def validate(blend_filepath, game_camera_name, game_camera_type, scene_camera_name):
    """Retorna lista de (severidade, mensagem)."""
    issues = []

    if not blend_filepath:
        issues.append((ERROR, "O .blend ainda não foi salvo; salve-o para criar o projeto."))
    else:
        cfg_path = project_config.project_file_path(blend_filepath)
        if not os.path.isfile(cfg_path):
            issues.append((ERROR, "fanatic_project.json não encontrado. Use 'Create Project File'."))
        else:
            try:
                project_config.read_config(cfg_path)
            except ValueError as exc:
                issues.append((ERROR, f"Arquivo de projeto inválido: {exc}"))

    if not game_camera_name:
        if scene_camera_name:
            issues.append((WARNING, "Nenhuma Game Camera definida (a cena tem a câmera "
                                    f"'{scene_camera_name}', mas ela não é a Game Camera)."))
        else:
            issues.append((ERROR, "Sem câmera de jogo válida: defina uma Game Camera."))
    elif game_camera_type != 'CAMERA':
        issues.append((ERROR, f"'{game_camera_name}' não é uma câmera."))

    if not issues:
        issues.append((INFO, "Fundação do projeto válida."))
    return issues
