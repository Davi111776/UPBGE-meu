# SPDX-License-Identifier: GPL-2.0-or-later
"""Análise de materiais para o One-Click Bake — lógica pura (sem bpy).

Decide se um material é "procedural elegível", quais canais assar e quais nós não
são representáveis em textura (para avisar o usuário, sem prometer fidelidade).
"""

PROCEDURAL = {"TEX_NOISE", "TEX_VORONOI", "TEX_MUSGRAVE", "TEX_WAVE", "TEX_MAGIC", "TEX_GRADIENT",
              "TEX_CHECKER", "TEX_BRICK", "TEX_WHITE_NOISE", "TEX_GABOR"}

# Dependem de câmera/vista/tempo/geometria em tempo de render: o bake congela UM resultado.
LIMITS = {
    "FRESNEL": "depende do ângulo de visão",
    "LAYER_WEIGHT": "depende do ângulo de visão",
    "LIGHT_PATH": "depende do caminho da luz/câmera",
    "CAMERA": "depende da câmera",
    "OBJECT_INFO": "depende de dados do objeto (cor/aleatório)",
    "PARTICLE_INFO": "depende de partículas",
    "HAIR_INFO": "depende de cabelo/fios",
    "NEW_GEOMETRY": "depende de posição/normal/direção de incidência",
    "WIREFRAME": "depende da geometria",
    "BEVEL": "depende da geometria (bevel de shader)",
    "TANGENT": "depende da geometria",
    "VOLUME_ABSORPTION": "volume não é representável em textura",
    "VOLUME_SCATTER": "volume não é representável em textura",
    "PRINCIPLED_VOLUME": "volume não é representável em textura",
    "BSDF_GLASS": "vidro/refração não é representável em textura",
    "BSDF_REFRACTION": "refração não é representável em textura",
    "BSDF_TRANSLUCENT": "translucidez não é representável em textura",
    "SUBSURFACE_SCATTERING": "subsurface não é representável em textura",
    "BSDF_HAIR": "shader de cabelo não é representável em textura",
    "BSDF_HAIR_PRINCIPLED": "shader de cabelo não é representável em textura",
    "BSDF_TOON": "toon não é representável em textura",
    "DISPLACEMENT": "deslocamento (displacement) não é assado",
    "VECTOR_DISPLACEMENT": "deslocamento (displacement) não é assado",
}
BAD_TEXCOORD_OUTPUTS = {"Camera": "coordenada de câmera", "Window": "coordenada de janela",
                        "Reflection": "coordenada de reflexo"}

# Canais do Principled: nome lógico -> nomes de socket possíveis (3.x / 4.x+)
SOCKETS = {
    "base_color": ("Base Color",),
    "metallic": ("Metallic",),
    "roughness": ("Roughness",),
    "normal": ("Normal",),
    "emission": ("Emission Color", "Emission"),
    "alpha": ("Alpha",),
}


def analyze_nodes(nodes, animated=False):
    """nodes: [{"type": "TEX_NOISE", "used_outputs": [...]}]  → dict com
    procedural(bool), has_ao_node(bool), warnings[list[str]]."""
    warnings, procedural, has_ao = [], False, False
    seen = set()
    for n in nodes:
        t = n.get("type", "")
        if t in PROCEDURAL:
            procedural = True
        if t == "AMBIENT_OCCLUSION":
            has_ao = True
        if t in LIMITS and t not in seen:
            seen.add(t)
            warnings.append("Nó %s: %s; o resultado do bake pode diferir." % (t, LIMITS[t]))
        if t == "TEX_COORD":
            for o in n.get("used_outputs", []):
                if o in BAD_TEXCOORD_OUTPUTS and ("TEX_COORD", o) not in seen:
                    seen.add(("TEX_COORD", o))
                    warnings.append("Texture Coordinate (%s): %s; o bake congela um único resultado."
                                    % (o, BAD_TEXCOORD_OUTPUTS[o]))
    if animated:
        warnings.append("Material animado (keyframes/drivers): o bake captura só o quadro atual.")
    return {"procedural": procedural, "has_ao_node": has_ao, "warnings": warnings}


def plan_channels(inputs, has_ao_node=False, want_ao=False):
    """inputs: {canal: {"linked": bool, "constant": valor|None}} (canais de SOCKETS).

    Retorna (assar[list], constantes{canal: valor}). Só assa o que está ligado a nós;
    o resto vira constante no material novo (menos memória).
    """
    bake = []
    constants = {}
    for ch in ("base_color", "roughness", "metallic", "normal", "emission", "alpha"):
        info = inputs.get(ch)
        if info is None:
            continue
        if info.get("linked"):
            bake.append(ch)
        elif info.get("constant") is not None:
            constants[ch] = info["constant"]
    if want_ao or has_ao_node:
        bake.append("ao")
    return bake, constants


def eligibility(analysis, principled_found, channels_to_bake, already_baked=False):
    """(bool, motivo)."""
    if already_baked:
        return False, "já é uma versão baked"
    if not principled_found:
        return False, "sem Principled BSDF ligado direto à saída (shader não suportado pelo bake automático)"
    if not analysis["procedural"]:
        return False, "sem nós procedurais para assar"
    if not [c for c in channels_to_bake if c != "ao"]:
        return False, "nenhum canal do Principled está ligado a nós"
    return True, ""
