# SPDX-License-Identifier: GPL-2.0-or-later
"""Leitura/escrita do arquivo de projeto externo (fanatic_project.json).

Este módulo NÃO importa bpy: pode ser testado fora do Blender.

Divisão de dados (decisão do Módulo 1):
- Dentro do .blend (scene.fanatic): configurações de autoria da cena
  (câmera de jogo, perfil de qualidade etc.). Viajam com o arquivo.
- Fora do .blend (fanatic_project.json, ao lado do .blend): identidade e
  versão do projeto, plataformas-alvo e versão do esquema. Permite ler
  informações do projeto sem abrir o Blender (ex.: Mobile Player, export).
"""

import json
import os
import tempfile

from .version import FANATIC_VERSION_STR, PROJECT_FILE_NAME, PROJECT_SCHEMA_VERSION

VALID_PLATFORMS = ("WINDOWS", "ANDROID")


def project_file_path(blend_filepath: str) -> str:
    return os.path.join(os.path.dirname(os.path.abspath(blend_filepath)), PROJECT_FILE_NAME)


def default_config(name: str, platforms=("WINDOWS",)) -> dict:
    return {
        "schema_version": PROJECT_SCHEMA_VERSION,
        "created_with_fanatic": FANATIC_VERSION_STR,
        "last_saved_with_fanatic": FANATIC_VERSION_STR,
        "project_name": name,
        "platforms": [p for p in platforms if p in VALID_PLATFORMS],
    }


def write_config(path: str, data: dict) -> None:
    """Grava com arquivo temporário + substituição, para não corromper o
    arquivo válido anterior se a gravação for interrompida."""
    directory = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(prefix=".fanatic_", suffix=".tmp", dir=directory)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as fh:
            json.dump(data, fh, indent=2, ensure_ascii=False)
            fh.write("\n")
        os.replace(tmp, path)
    except Exception:
        if os.path.exists(tmp):
            os.remove(tmp)
        raise


def read_config(path: str) -> dict:
    """Lê e valida o arquivo. Levanta ValueError com mensagem clara."""
    try:
        with open(path, "r", encoding="utf-8") as fh:
            data = json.load(fh)
    except json.JSONDecodeError as exc:
        raise ValueError(f"JSON inválido em {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError("O arquivo de projeto deve conter um objeto JSON.")
    schema = data.get("schema_version")
    if not isinstance(schema, int):
        raise ValueError("schema_version ausente ou inválido.")
    if schema > PROJECT_SCHEMA_VERSION:
        raise ValueError(
            f"Projeto criado com esquema {schema}, mais novo que o suportado "
            f"({PROJECT_SCHEMA_VERSION}). Atualize a Fanatic Studio."
        )
    if not data.get("project_name"):
        raise ValueError("project_name ausente.")
    return migrate(data)


def migrate(data: dict) -> dict:
    """Ponto único de migração entre versões do esquema. Hoje só existe o
    esquema 1, então não há nada a converter."""
    return data
