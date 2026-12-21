# SPDX-License-Identifier: GPL-2.0-or-later
"""Scene Checker e estatísticas (Módulo 8) — lógica pura, sem bpy.

Recebe um "snapshot" (dicts simples coletados pelo addon) e devolve estatísticas e problemas
classificados em ERROR / WARNING / INFO. Os limites por perfil de hardware são VALORES INICIAIS
razoáveis, NÃO medidos em hardware real: ajuste conforme seus testes (Profiler vem depois).
"""

ERROR, WARNING, INFO = "ERROR", "WARNING", "INFO"
ORDER = {ERROR: 0, WARNING: 1, INFO: 2}

TARGETS = ("ANDROID", "PC_WEAK", "PC_MID", "PC_HIGH")
BUDGETS = {
    #            tris cena, tris/objeto, textura px, luzes dinâmicas, luzes c/ sombra, partículas, draw calls, MB texturas
    "ANDROID": dict(scene_tris=300_000, obj_tris=20_000, tex=1024, lights=4, shadow_lights=1, particles=500, draw_calls=300, tex_mb=300),
    "PC_WEAK": dict(scene_tris=800_000, obj_tris=40_000, tex=2048, lights=8, shadow_lights=2, particles=2_000, draw_calls=800, tex_mb=800),
    "PC_MID": dict(scene_tris=2_000_000, obj_tris=80_000, tex=2048, lights=16, shadow_lights=4, particles=10_000, draw_calls=2_000, tex_mb=2_000),
    "PC_HIGH": dict(scene_tris=6_000_000, obj_tris=200_000, tex=4096, lights=32, shadow_lights=8, particles=50_000, draw_calls=5_000, tex_mb=6_000),
}
NO_LOD_TRIS = 5_000          # só sugere LOD acima disso
BIG_AUDIO_BYTES = 5 * 1024 * 1024
MAX_ITEMS = 12               # itens citados por problema (o resto vira "+N")


def image_bytes(w, h):
    """RGBA8 com mipmaps, sem compressão (a compressão real ainda não existe — Módulo 6)."""
    return int(w * h * 4 * 4 / 3)


def mb(n):
    return "%.1f MB" % (n / (1024 * 1024))


def _issue(sev, code, msg, items=()):
    items = list(items)
    return {"sev": sev, "code": code, "msg": msg, "items": items}


def _names(items):
    s = ", ".join(items[:MAX_ITEMS])
    return s + (" (+%d)" % (len(items) - MAX_ITEMS) if len(items) > MAX_ITEMS else "")


def compute_stats(snap):
    objs = [o for o in snap["objects"] if o["type"] == "MESH" and o["visible"]]
    tris = sum(o["tris"] for o in objs)
    verts = sum(o["verts"] for o in objs)
    draw = sum(max(1, o["slots"]) for o in objs)
    tex_bytes = sum(image_bytes(i["w"], i["h"]) for i in snap["images"] if i["used"])
    mesh_bytes = verts * 32
    return {
        "objects": len(snap["objects"]), "meshes": len(objs), "vertices": verts, "triangles": tris,
        "materials": len(snap["materials"]), "textures": sum(1 for i in snap["images"] if i["used"]),
        "lights": len(snap["lights"]),
        "lights_shadow": sum(1 for l in snap["lights"] if l["shadow"]),
        "particles": sum(p["count"] for p in snap["particles"]),
        "draw_calls": draw, "tex_bytes": tex_bytes, "mesh_bytes": mesh_bytes,
        "memory_bytes": tex_bytes + mesh_bytes,
    }


def check(snap, target="PC_MID"):
    """Retorna (stats, issues). Cada issue: {sev, code, msg, items}."""
    b = BUDGETS[target]
    st = compute_stats(snap)
    out = []
    meshes = [o for o in snap["objects"] if o["type"] == "MESH"]

    # --- câmera
    cam = snap.get("camera")
    if cam is None:
        out.append(_issue(ERROR, "CAMERA_MISSING", "Não há câmera ativa nem Game Camera definida."))
    else:
        if not snap.get("has_game_camera"):
            out.append(_issue(INFO, "CAMERA_NO_GAME", "Sem Game Camera do Fanatic; usando a câmera da cena '%s'." % cam["name"], [cam["name"]]))
        if cam["clip_start"] >= cam["clip_end"]:
            out.append(_issue(ERROR, "CAMERA_CLIP", "Câmera '%s': clip início >= clip fim." % cam["name"], [cam["name"]]))
        elif cam["clip_end"] / max(cam["clip_start"], 1e-6) > 100_000:
            out.append(_issue(WARNING, "CAMERA_RATIO", "Câmera '%s': razão far/near muito alta (%.0f); pode causar z-fighting."
                              % (cam["name"], cam["clip_end"] / max(cam["clip_start"], 1e-6)), [cam["name"]]))

    # --- geometria
    heavy = [o["name"] for o in meshes if o["tris"] > b["obj_tris"]]
    if heavy:
        out.append(_issue(WARNING, "MESH_DENSE", "Malhas acima de %d triângulos (perfil %s): %s" % (b["obj_tris"], target, _names(heavy)), heavy))
    if st["triangles"] > b["scene_tris"]:
        out.append(_issue(WARNING, "SCENE_TRIS", "Cena com %d triângulos; meta do perfil %s: %d." % (st["triangles"], target, b["scene_tris"])))
    no_lod = [o["name"] for o in meshes if o["tris"] > NO_LOD_TRIS and not o["has_lod"] and o["visible"]]
    if no_lod:
        out.append(_issue(INFO, "NO_LOD", "Sem LOD (acima de %d tris; só uma sugestão, depende da cena): %s" % (NO_LOD_TRIS, _names(no_lod)), no_lod))
    if st["draw_calls"] > b["draw_calls"]:
        out.append(_issue(WARNING, "DRAW_CALLS", "~%d draw calls (estimativa sem instancing/batching; meta %d)." % (st["draw_calls"], b["draw_calls"])))

    # --- duplicados
    groups = {}
    for o in meshes:
        if o["geom_hash"]:
            groups.setdefault(o["geom_hash"], {}).setdefault(o["mesh"], []).append(o["name"])
    dup_objs = []
    for g in groups.values():
        if len(g) > 1:                       # mesma geometria em datablocks de malha diferentes
            for names in g.values():
                dup_objs += names
    if dup_objs:
        out.append(_issue(INFO, "DUP_MESH", "Malhas idênticas em datablocks separados (use Alt+D / dados compartilhados para economizar memória): %s"
                          % _names(dup_objs), dup_objs))
    msig = {}
    for m in snap["materials"]:
        msig.setdefault(m["sig"], []).append(m["name"])
    dup_mats = [n for names in msig.values() if len(names) > 1 for n in names]
    if dup_mats:
        out.append(_issue(WARNING, "DUP_MATERIAL", "Materiais com configuração idêntica (candidatos a compartilhar): %s" % _names(dup_mats), dup_mats))

    # --- texturas
    big = [i for i in snap["images"] if i["used"] and max(i["w"], i["h"]) > b["tex"]]
    if big:
        extra = sum(image_bytes(i["w"], i["h"]) for i in big)
        out.append(_issue(WARNING, "TEX_BIG", "Texturas acima de %d px (perfil %s; ocupam %s sem compressão): %s"
                          % (b["tex"], target, mb(extra), _names([i["name"] for i in big])), [i["name"] for i in big]))
    if st["tex_bytes"] > b["tex_mb"] * 1024 * 1024:
        out.append(_issue(WARNING, "TEX_MEM", "Texturas usam ~%s sem compressão; meta do perfil %s: %d MB." % (mb(st["tex_bytes"]), target, b["tex_mb"])))
    npot = [i["name"] for i in snap["images"] if i["used"] and i["w"] > 4 and ((i["w"] & (i["w"] - 1)) or (i["h"] & (i["h"] - 1)))]
    if npot and target == "ANDROID":
        out.append(_issue(INFO, "TEX_NPOT", "Texturas com tamanho não-potência de 2 (pior para compressão/mipmaps em mobile): %s" % _names(npot), npot))

    # --- luzes e partículas
    dyn = snap["lights"]
    if len(dyn) > b["lights"]:
        out.append(_issue(WARNING, "LIGHTS", "%d luzes (meta do perfil %s: %d dinâmicas); considere baked." % (len(dyn), target, b["lights"]), [l["name"] for l in dyn]))
    sh = [l["name"] for l in snap["lights"] if l["shadow"]]
    if len(sh) > b["shadow_lights"]:
        out.append(_issue(WARNING, "SHADOWS", "%d luzes com sombra (meta %d no perfil %s): %s" % (len(sh), b["shadow_lights"], target, _names(sh)), sh))
    if st["particles"] > b["particles"]:
        out.append(_issue(WARNING, "PARTICLES", "%d partículas no total (meta %d no perfil %s)." % (st["particles"], b["particles"], target),
                          [p["object"] for p in snap["particles"]]))

    # --- colisores
    cx = [o["name"] for o in meshes if o.get("collider") and (
        (o["collider"]["kind"] == "TRIANGLE_MESH" and o["collider"]["dynamic"]) or
        (o["collider"]["kind"] in ("TRIANGLE_MESH", "CONVEX_HULL") and o["tris"] > 2_000))]
    if cx:
        out.append(_issue(WARNING, "COLLIDER", "Colisores de malha complexos (use caixa/cápsula/convexo simples quando bastar): %s" % _names(cx), cx))

    # --- arquivos e áudio
    miss = [("Imagem '%s'" % i["name"], i["name"], i["path"]) for i in snap["images"] if i["missing"]] + \
           [("Áudio '%s'" % x["name"], x["name"], x["path"]) for x in snap["sounds"] if x["missing"]] + \
           [("Biblioteca", "", l["path"]) for l in snap["libraries"] if l["missing"]]
    for what, name, path in miss:
        out.append(_issue(ERROR, "FILE_MISSING", "%s: arquivo ausente (%s)." % (what, path), [name] if name else []))
    bigs = [s for s in snap["sounds"] if s["size"] > BIG_AUDIO_BYTES]
    if bigs:
        out.append(_issue(WARNING, "AUDIO_BIG", "Áudios acima de %s (considere .ogg/streaming): %s"
                          % (mb(BIG_AUDIO_BYTES), _names(["%s (%s)" % (s["name"], mb(s["size"])) for s in bigs])), [s["name"] for s in bigs]))

    out.sort(key=lambda i: (ORDER[i["sev"]], i["code"]))
    if not out:
        out.append(_issue(INFO, "ALL_OK", "Nenhum problema encontrado para o perfil %s." % target))
    return st, out


def format_report(target, stats, issues):
    lines = ["Fanatic Scene Checker — perfil %s" % target, "=" * 40, "",
             "Objetos: %(objects)d  Malhas: %(meshes)d  Vértices: %(vertices)d  Triângulos: %(triangles)d" % stats,
             "Materiais: %(materials)d  Texturas: %(textures)d  Luzes: %(lights)d (%(lights_shadow)d c/ sombra)  Partículas: %(particles)d" % stats,
             "Draw calls (estimativa, sem instancing): %d" % stats["draw_calls"],
             "Memória estimada: texturas %s + malhas %s = %s (sem compressão GPU)" % (mb(stats["tex_bytes"]), mb(stats["mesh_bytes"]), mb(stats["memory_bytes"])),
             "", "Limites do perfil são valores iniciais, não medidos em hardware.", ""]
    for i in issues:
        lines.append("[%s] %s" % (i["sev"], i["msg"]))
    return "\n".join(lines) + "\n"
