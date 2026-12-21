# SPDX-License-Identifier: GPL-2.0-or-later
"""Animações no runtime (Módulo 7, versão simples) — lógica pura, sem bpy.

Regra do projeto: toda animação feita no editor vai para o runtime sozinha e continua
editável. Aqui ficam só as partes testáveis fora do Blender: classificar canais, mesclar o
que o usuário já editou, atribuir layers e montar o manifesto `fanatic_animations.json`.
"""

import json
import re

SCHEMA = 1
MANIFEST_FILE = "fanatic_animations.json"   # ao lado do .blend e no Text de mesmo nome
MAX_LAYERS = 8                               # limite de layers do playAction do UPBGE

MODES = ("PLAY", "LOOP", "PING_PONG")
DEFAULTS = {"enabled": True, "autoplay": True, "mode": "LOOP", "speed": 1.0,
            "use_range": False, "frame_start": 1, "frame_end": 1, "blendin": 0.0}
EDITABLE = tuple(DEFAULTS)

# Tipos de clip: o que o UPBGE 0.36.1 realmente toca via playAction (BL_Action.cpp)
KINDS = {
    "OBJECT": "Objeto (transform)",
    "ARMATURE": "Armature (pose)",
    "SHAPE_KEY": "Shape Keys",
    "MODIFIER": "Modificador",
    "CONSTRAINT": "Constraint",
    "PROPERTY": "Propriedade custom",
    "MATERIAL": "Material (nós)",
    "LIGHT": "Luz",
    "CAMERA": "Câmera",
}

_RE_SPLIT = re.compile(r'^(modifiers|constraints)\["((?:[^"\\]|\\.)*)"\]')
_RE_PROP = re.compile(r'^\["((?:[^"\\]|\\.)*)"\]')
_TRANSFORM = ("location", "rotation_euler", "rotation_quaternion", "rotation_axis_angle", "scale",
              "delta_location", "delta_rotation_euler", "delta_rotation_quaternion", "delta_scale", "color")


def split_group(data_path):
    """Se o canal precisa de uma action própria no UPBGE, devolve (tipo, nome); senão None.

    O UPBGE só compara o PRIMEIRO canal da action com o nome do modificador/constraint/
    propriedade (`ActionMatchesName`), então cada um deles precisa da sua action."""
    m = _RE_SPLIT.match(data_path)
    if m:
        return ("MODIFIER" if m.group(1) == "modifiers" else "CONSTRAINT", m.group(2))
    m = _RE_PROP.match(data_path)
    if m:
        return ("PROPERTY", m.group(1))
    return None


def channel_class(data_path):
    """Classe do canal, para o resumo e para os avisos."""
    if split_group(data_path):
        return split_group(data_path)[0]
    if data_path.startswith("pose.bones"):
        return "ARMATURE"
    if data_path.startswith("key_blocks") or data_path.startswith("eval_time"):
        return "SHAPE_KEY"
    if data_path.startswith("node_tree") or data_path.startswith("nodes["):
        return "MATERIAL"
    head = data_path.split("[", 1)[0].split(".", 1)[0]
    if head in _TRANSFORM or head.startswith(("hide_", "delta_")):
        return "OBJECT"
    return "OTHER"


def summarize_channels(paths):
    counts = {}
    for p in paths:
        c = channel_class(p)
        counts[c] = counts.get(c, 0) + 1
    return ", ".join("%s×%d" % (k, v) for k, v in sorted(counts.items()))


def clip_id(kind, owner, action):
    return "%s|%s|%s" % (kind, owner, action)


def merge_clips(scanned, saved):
    """Une o que o scan achou com o que o usuário já configurou (chave = id do clip).

    scanned: lista de dicts (sem campos editáveis ou com os padrões); saved: {id: {campo: valor}}.
    Clips novos recebem DEFAULTS (e o intervalo da action); os que sumiram do .blend somem."""
    out = []
    for c in scanned:
        c = dict(c)
        s = saved.get(c["id"], {})
        new_clip = c["id"] not in saved
        for k, v in DEFAULTS.items():
            c[k] = s.get(k, v)
        if new_clip:
            c["frame_start"], c["frame_end"] = int(round(c["range_start"])), int(round(c["range_end"]))
        out.append(c)
    return out


def assign_layers(clips):
    """Um layer por clip habilitado dentro de cada objeto (ações no mesmo layer se substituem)."""
    nxt = {}
    for c in clips:
        if not c.get("enabled", True):
            c["layer"] = 0
            continue
        n = nxt.get(c["owner"], 0)
        c["layer"] = min(n, MAX_LAYERS - 1)
        nxt[c["owner"]] = n + 1
    return clips


def resolved_range(c):
    if c.get("use_range"):
        a, b = int(c["frame_start"]), int(c["frame_end"])
    else:
        a, b = int(round(c["range_start"])), int(round(c["range_end"]))
    return a, max(b, a + 1) if b <= a else b


def validate_clips(clips):
    """Lista de (severidade, mensagem) — só o que realmente afeta o runtime."""
    out = []
    per_owner = {}
    for c in clips:
        if not c.get("enabled", True):
            continue
        tag = "%s / %s" % (c["owner"], c["action"])
        if c.get("speed", 1.0) <= 0:
            out.append(("ERROR", "%s: velocidade deve ser maior que 0." % tag))
        if c.get("use_range") and c["frame_end"] <= c["frame_start"]:
            out.append(("ERROR", "%s: intervalo de frames inválido (fim <= início)." % tag))
        if c["range_end"] <= c["range_start"]:
            out.append(("WARNING", "%s: action com 1 frame só (nada a animar)." % tag))
        for w in c.get("unsupported", []):
            out.append(("WARNING", "%s: %s" % (tag, w)))
        if c["kind"] in ("OBJECT", "ARMATURE") and c.get("autoplay"):
            per_owner[c["owner"]] = per_owner.get(c["owner"], 0) + 1
    for owner, n in per_owner.items():
        if n > 1:
            out.append(("WARNING", "%s: %d animações de transform tocam juntas; as mais novas sobrescrevem as anteriores." % (owner, n)))
    layers = {}
    for c in clips:
        if c.get("enabled", True):
            layers[c["owner"]] = layers.get(c["owner"], 0) + 1
    for owner, n in layers.items():
        if n > MAX_LAYERS:
            out.append(("WARNING", "%s: %d clips, mas o UPBGE só tem %d layers; os extras dividem o último." % (owner, n, MAX_LAYERS)))
    return out


def build_manifest(clips, scene_name=""):
    rows = []
    for c in clips:
        if not c.get("enabled", True):
            continue
        a, b = resolved_range(c)
        rows.append({"id": c["id"], "name": c.get("display") or c["action"], "object": c["owner"], "action": c["action"],
                     "kind": c["kind"], "autoplay": bool(c["autoplay"]), "mode": c["mode"],
                     "speed": float(c["speed"]), "start": a, "end": b, "blendin": float(c["blendin"]),
                     "layer": int(c["layer"]), "priority": 0})
    return {"schema": SCHEMA, "scene": scene_name, "clips": rows}


def manifest_text(manifest):
    return json.dumps(manifest, indent=1, sort_keys=True, ensure_ascii=False) + "\n"
