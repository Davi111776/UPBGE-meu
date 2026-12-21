# SPDX-License-Identifier: GPL-2.0-or-later
"""Identificação de versão da Fanatic Studio (Módulo 1)."""

FANATIC_VERSION = (0, 2, 0)
FANATIC_VERSION_STR = ".".join(str(v) for v in FANATIC_VERSION)

# Versão do formato de dados do projeto (fanatic_project.json + scene.fanatic).
# Aumentar quando o formato mudar de forma incompatível; migrar em project_config.
PROJECT_SCHEMA_VERSION = 1

PROJECT_FILE_NAME = "fanatic_project.json"
