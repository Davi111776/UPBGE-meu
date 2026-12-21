# SPDX-License-Identifier: GPL-2.0-or-later
"""Dados de runtime (Módulo 4): cenas, spawns, triggers, câmeras e cutscenes em JSON.

Sem dependência de bpy. O arquivo `fanatic_runtime.json` fica ao lado do .blend e é
o contrato entre o editor e o Fanatic Runtime. A UI do editor para preencher isto
(menu "Add Trigger Volume", etc.) NÃO foi feita e não foi testada no Blender real.
"""

import json
import os

SCHEMA_VERSION = 1
RUNTIME_FILE = "fanatic_runtime.json"


def runtime_file_path(blend_filepath):
    return os.path.join(os.path.dirname(blend_filepath), RUNTIME_FILE)


DEFAULT_MENU_SCENE = "MainMenu"


def empty_data():
    """Projeto novo: já traz a cena MainMenu (editável/removível, é uma cena normal)."""
    return {"schema": SCHEMA_VERSION,
            "scenes": [{"name": DEFAULT_MENU_SCENE, "kind": "ui", "small_area": True, "spawns": []}],
            "cameras": [], "triggers": [], "cutscenes": [],
            "ui_screens": ["HUD", "MainMenu", "Pause", "Settings", "Controls", "Credits", "Loading"],
            "start_scene": DEFAULT_MENU_SCENE, "game_camera": ""}


def validate_runtime_data(d):
    """Retorna lista de (severidade, mensagem)."""
    out = []
    scenes = {s.get("name") for s in d.get("scenes", [])}
    cams = {c.get("name") for c in d.get("cameras", [])}
    cuts = {c.get("name") for c in d.get("cutscenes", [])}
    if d.get("schema") != SCHEMA_VERSION:
        out.append(("ERROR", f"Esquema {d.get('schema')!r} não suportado (esperado {SCHEMA_VERSION})."))
    if not cams:
        out.append(("ERROR", "Sem câmera de jogo válida: nenhuma câmera definida."))
    elif d.get("game_camera") not in cams:
        out.append(("ERROR", "A Game Camera não está entre as câmeras do projeto."))
    for c in d.get("cameras", []):
        fov = c.get("fov", 60)
        if not (1 < fov < 179):
            out.append(("ERROR", f"Câmera '{c.get('name')}': FOV fora de (1, 179)."))
        if not (0 < c.get("near", 0.1) < c.get("far", 1000)):
            out.append(("ERROR", f"Câmera '{c.get('name')}': clipping inválido."))
    if d.get("start_scene") and d["start_scene"] not in scenes:
        out.append(("ERROR", f"Cena inicial '{d['start_scene']}' não existe."))
    spawns = {s["name"]: {p.get("name") for p in s.get("spawns", [])} for s in d.get("scenes", [])}
    seen = set()
    for t in d.get("triggers", []):
        tid = t.get("id", "")
        if not tid or tid in seen:
            out.append(("ERROR", f"Trigger com id vazio ou duplicado: {tid!r}."))
        seen.add(tid)
        ts = t.get("target_scene", "")
        if ts and ts not in scenes:
            out.append(("ERROR", f"Trigger '{tid}': cena destino '{ts}' não existe."))
        elif ts and t.get("spawn_point") and t["spawn_point"] not in spawns.get(ts, set()):
            out.append(("WARNING", f"Trigger '{tid}': spawn '{t['spawn_point']}' não existe em '{ts}'."))
        if t.get("cutscene") and t["cutscene"] not in cuts:
            out.append(("ERROR", f"Trigger '{tid}': cutscene '{t['cutscene']}' não existe."))
        if t.get("scene") and t["scene"] not in scenes:
            out.append(("WARNING", f"Trigger '{tid}': pertence à cena inexistente '{t['scene']}'."))
    if not out:
        out.append(("INFO", "Dados de runtime válidos."))
    return out


def write_runtime_data(path, d):
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(d, f, indent=2, ensure_ascii=False)
    os.replace(tmp, path)


def read_runtime_data(path):
    with open(path, "r", encoding="utf-8") as f:
        d = json.load(f)
    if not isinstance(d, dict):
        raise ValueError("raiz do JSON não é um objeto")
    return d
