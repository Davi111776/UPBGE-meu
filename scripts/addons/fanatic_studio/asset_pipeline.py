# SPDX-License-Identifier: GPL-2.0-or-later
"""Pipeline de assets (Módulo 6) — lógica pura, sem bpy (testável fora do Blender).

Cobre: varredura/classificação, hash, duplicados, arquivos ausentes, assets não
usados, plano e estimativa de texturas (espelha source/fanatic/assets/FA_Assets.cc),
redução de resolução com numpy (normal map e alpha tratados) e relatório.

NÃO comprime para formatos de GPU (BC/ASTC/ETC2): apenas PLANEJA o formato e estima
o tamanho. Compressão real exige um encoder que ainda não foi integrado.
"""

import hashlib
import math
import os

TYPE_EXT = {
    "Model": {".fbx", ".obj", ".glb", ".gltf", ".dae", ".blend", ".stl", ".ply", ".abc", ".usd", ".usdc"},
    "Texture": {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".tif", ".tiff", ".exr", ".hdr", ".webp", ".dds"},
    "Audio": {".wav", ".ogg", ".mp3", ".flac"},
    "Script": {".py", ".cpp", ".h", ".lua"},
    "Scene": {".fscene"},
}
IGNORED_DIRS = {".git", "__pycache__", "fanatic_optimized", "fanatic_baked", "fanatic_thumbs", "node_modules"}
IMAGE_EXT = TYPE_EXT["Texture"]

PROFILES = ("PERFORMANCE", "BALANCED", "QUALITY")
PLATFORMS = ("DESKTOP", "ANDROID")
TARGET_RESOLUTIONS = (256, 512, 1024, 2048)


def classify(path):
    ext = os.path.splitext(path)[1].lower()
    for t, exts in TYPE_EXT.items():
        if ext in exts:
            return t
    return "Other"


def sha256_file(path, chunk=1 << 20):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(chunk)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def scan_assets(root, hash_files=True):
    """Lista os arquivos do projeto (sem seguir links) como dicts."""
    out = []
    for dirpath, dirs, files in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in IGNORED_DIRS)
        for fn in sorted(files):
            ab = os.path.join(dirpath, fn)
            if os.path.islink(ab):
                continue
            rel = os.path.relpath(ab, root).replace(os.sep, "/")
            try:
                size = os.path.getsize(ab)
                digest = sha256_file(ab) if hash_files else ""
            except OSError:
                continue
            out.append({"id": rel, "path": rel, "abs": ab, "type": classify(fn), "size": size,
                        "hash": digest, "exists": True})
    return out


def find_duplicates(assets):
    """Grupos de arquivos idênticos (tamanho + SHA-256). Canônico = menor id."""
    groups = {}
    for a in assets:
        if a.get("hash") and a.get("exists", True):
            groups.setdefault((a["size"], a["hash"]), []).append(a["id"])
    return [sorted(v) for v in groups.values() if len(v) > 1]


def analyze_references(assets, refs, root):
    """refs: {dono: [caminhos usados]} (relativos à raiz ou absolutos).

    Retorna dict com 'missing' [(dono, caminho)], 'unused' [id], 'used' {id}.
    """
    known = {a["id"] for a in assets}
    used, missing = set(), []
    for owner, paths in refs.items():
        for p in paths:
            ab = p if os.path.isabs(p) else os.path.join(root, p)
            rel = os.path.relpath(ab, root).replace(os.sep, "/")
            if rel in known:
                used.add(rel)
            elif not os.path.exists(ab):
                missing.append((owner, p))
    unused = sorted(a["id"] for a in assets if a["id"] not in used and a["type"] != "Scene")
    return {"missing": sorted(missing), "unused": unused, "used": used}


def manifest_text(assets, deps=(), roots=()):
    """Manifesto lido por AssetRegistry::load_manifest (C++)."""
    def enc(s):
        return s.replace(" ", "%20")
    lines = ["# fanatic assets v1"]
    for a in assets:
        lines.append("asset %s %s %d %d %s %s" % (enc(a["id"]), a["type"], 1 if a.get("exists", True) else 0,
                                                   a["size"], a.get("hash") or "-", a["path"]))
    lines += ["dep %s %s" % (enc(x), enc(y)) for x, y in deps]
    lines += ["root %s" % enc(r) for r in roots]
    return "\n".join(lines) + "\n"


# ------------------------------------------------------------------ Texturas
# (bw, bh, bytes por bloco) — igual ao FA_Assets.cc
BLOCKS = {
    "RGBA8": (1, 1, 4), "R8": (1, 1, 1), "BC1": (4, 4, 8), "BC3": (4, 4, 16), "BC4": (4, 4, 8),
    "BC5": (4, 4, 16), "BC7": (4, 4, 16), "ETC2_RGB": (4, 4, 8), "ETC2_RGBA": (4, 4, 16),
    "EAC_R11": (4, 4, 8), "EAC_RG11": (4, 4, 16), "ASTC_4x4": (4, 4, 16), "ASTC_6x6": (6, 6, 16),
    "ASTC_8x8": (8, 8, 16),
}


def estimate_bytes(w, h, fmt, mips=True):
    if w < 1 or h < 1:
        return 0
    bw, bh, by = BLOCKS[fmt]
    total = 0
    while True:
        total += ((w + bw - 1) // bw) * ((h + bh - 1) // bh) * by
        if not mips or (w == 1 and h == 1):
            break
        w, h = max(1, w // 2), max(1, h // 2)
    return total


def detect_role(name):
    n = os.path.splitext(name.lower())[0]
    full = name.lower()
    if "normal" in full or n.endswith(("_n", "_nrm", "_nor")):
        return "Normal"
    if "rough" in full or n.endswith("_r"):
        return "Roughness"
    if "metal" in full or n.endswith("_m"):
        return "Metallic"
    if "ambientocclusion" in full or "_ao" in full or n.endswith("ao"):
        return "AO"
    if "emi" in full or n.endswith("_e"):
        return "Emission"
    if "opacity" in full or "alpha" in full or n.endswith("_a"):
        return "Alpha"
    return "Albedo"


def choose_format(role, has_alpha, profile, platform):
    pi = PROFILES.index(profile)
    desk = platform == "DESKTOP"
    if role == "Normal":
        return "BC5" if desk else ("EAC_RG11" if pi == 0 else "ASTC_4x4")
    if role in ("Roughness", "Metallic", "AO", "Alpha"):
        return "BC4" if desk else ("ASTC_4x4" if pi == 2 else "EAC_R11")
    if role == "Emission":
        has_alpha = False
    if desk:
        if has_alpha:
            return "BC3" if pi == 0 else "BC7"
        return "BC7" if pi == 2 else "BC1"
    if pi == 0:
        return "ETC2_RGBA" if has_alpha else "ETC2_RGB"
    return "ASTC_6x6" if pi == 1 else "ASTC_4x4"


def _profile_cap(profile, role):
    primary = role in ("Albedo", "Normal")
    return {"PERFORMANCE": 512 if primary else 256, "BALANCED": 1024 if primary else 512}.get(profile, 2048)


def _round4(v):
    return int(math.floor(v / 4.0 + 0.5)) * 4


def plan_texture(name, w, h, has_alpha, profile="BALANCED", platform="DESKTOP", target_res=0, rules=None):
    """Plano de otimização de uma textura. `rules`: lista de dicts
    {"match": "substring", "max_res": 512, "skip": False} aplicados antes do perfil."""
    role = detect_role(name)
    cap = target_res if target_res > 0 else _profile_cap(profile, role)
    for r in rules or []:
        if r.get("match", "").lower() in name.lower() and r.get("match"):
            if r.get("skip"):
                cap = max(w, h)
            elif r.get("max_res"):
                cap = int(r["max_res"])
            break
    new_w, new_h, resized = w, h, False
    if max(w, h) > cap:
        s = cap / max(w, h)
        new_w = min(max(4, _round4(w * s)), w)
        new_h = min(max(4, _round4(h * s)), h)
        resized = True
    fmt = choose_format(role, has_alpha, profile, platform)
    return {"role": role, "new_w": new_w, "new_h": new_h, "resized": resized, "format": fmt,
            "bytes_before": estimate_bytes(w, h, "RGBA8"), "bytes_after": estimate_bytes(new_w, new_h, fmt)}


# ------------------------------------------------- Redução de resolução (numpy)
def _area_weights(old, new):
    import numpy as np
    m = np.zeros((new, old), dtype=np.float32)
    scale = old / new
    for i in range(new):
        a, b = i * scale, (i + 1) * scale
        for j in range(int(a), min(old, int(math.ceil(b)))):
            m[i, j] = max(0.0, min(b, j + 1) - max(a, j))
        m[i] /= m[i].sum()
    return m


def _resize(x, wy, wx):
    import numpy as np
    t = np.tensordot(wy, x, axes=([1], [0]))          # (nh, w, c)
    return np.transpose(np.tensordot(t, wx, axes=([1], [1])), (0, 2, 1))  # (nh, nw, c)


def downscale_rgba(arr, new_w, new_h, role="Albedo"):
    """arr: float32 (h, w, 4) em [0, 1]. Média por área.

    - Normal: decodifica, média, RENORMALIZA e recodifica (evita normais "achatadas").
    - Com alpha variável: média ponderada pelo alpha (sem franjas escuras).
    """
    import numpy as np
    h, w, _ = arr.shape
    if (w, h) == (new_w, new_h):
        return arr.copy()
    wy, wx = _area_weights(h, new_h), _area_weights(w, new_w)
    a = arr.astype(np.float32)
    if role == "Normal":
        v = a[..., :3] * 2.0 - 1.0
        o = _resize(np.concatenate([v, a[..., 3:4]], axis=2), wy, wx)
        n = o[..., :3]
        ln = np.linalg.norm(n, axis=2, keepdims=True)
        n = np.where(ln > 1e-6, n / np.maximum(ln, 1e-6), np.array([0.0, 0.0, 1.0], dtype=np.float32))
        return np.concatenate([n * 0.5 + 0.5, o[..., 3:4]], axis=2).astype(np.float32)
    alpha = a[..., 3:4]
    if float(alpha.min()) < 0.999:
        pm = np.concatenate([a[..., :3] * alpha, alpha], axis=2)
        o = _resize(pm, wy, wx)
        oa = o[..., 3:4]
        rgb = np.where(oa > 1e-6, o[..., :3] / np.maximum(oa, 1e-6), _resize(a[..., :3], wy, wx))
        return np.concatenate([rgb, oa], axis=2).astype(np.float32)
    return _resize(a, wy, wx).astype(np.float32)


# ------------------------------------------------------------------ Relatório
def _mb(n):
    return "%.2f MB" % (n / 1048576.0)


def format_report(title, converted=(), kept=(), issues=()):
    """converted: [(origem, destino, bytes_antes, bytes_depois, detalhe)]
    kept: [(origem, motivo)]; issues: [(severidade, mensagem)]."""
    lines = [title, "=" * len(title), ""]
    before = sum(c[2] for c in converted)
    after = sum(c[3] for c in converted)
    lines.append("Convertidos: %d   Mantidos: %d   Problemas: %d" % (len(converted), len(kept), len(issues)))
    if before > 0:
        lines.append("Memória estimada (GPU, com mipmaps): %s -> %s" % (_mb(before), _mb(after)))
    for src, dst, b, a, det in converted:
        lines.append("  [CONVERTIDO] %s -> %s  (%s -> %s) %s" % (src, dst, _mb(b), _mb(a), det))
    for src, why in kept:
        lines.append("  [MANTIDO]    %s — %s" % (src, why))
    for sev, msg in issues:
        lines.append("  [%s] %s" % (sev, msg))
    return "\n".join(lines) + "\n"
