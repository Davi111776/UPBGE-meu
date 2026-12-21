# SPDX-License-Identifier: GPL-2.0-or-later
"""Miniaturas de modelos 3D (Asset Manager) — sem bpy, só numpy.

Lê .obj, .stl, .ply (ASCII/binário LE) e .gltf/.glb, rasteriza em software
(flat shading + z-buffer) e grava um PNG em `fanatic_thumbs/`. Não usa nenhum render do
Blender (nem Cycles, nem Eevee), então não trava o editor.

Não gera para .fbx/.dae/.blend/.abc/.usd (viram ícone); glTF com compressão Draco também não.
"""

import hashlib
import json
import math
import os
import struct
import zlib

import numpy as np

THUMB_DIR = "fanatic_thumbs"
THUMB_SIZE = 192
MAX_TRIS = 30000
MAX_FILE_BYTES = 64 * 1024 * 1024
SUPPORTED = {".obj", ".stl", ".ply", ".gltf", ".glb"}
Z_UP = {".stl", ".ply"}


# ------------------------------------------------------------------ Leitores
def _load_obj(path):
    verts, tris = [], []
    with open(path, "r", errors="ignore") as f:
        for line in f:
            if line.startswith("v "):
                p = line.split()
                verts.append((float(p[1]), float(p[2]), float(p[3])))
            elif line.startswith("f "):
                idx = []
                for tok in line.split()[1:]:
                    i = int(tok.split("/")[0])
                    idx.append(i - 1 if i > 0 else len(verts) + i)
                for k in range(1, len(idx) - 1):
                    tris.append((idx[0], idx[k], idx[k + 1]))
    return np.array(verts, np.float32), np.array(tris, np.int64)


def _load_stl(path):
    with open(path, "rb") as f:
        data = f.read()
    if len(data) >= 84:
        n = struct.unpack_from("<I", data, 80)[0]
        if 84 + n * 50 == len(data):
            dt = np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")])
            arr = np.frombuffer(data, dt, count=n, offset=84)
            v = arr["v"].reshape(-1, 3).astype(np.float32)
            return v, np.arange(len(v), dtype=np.int64).reshape(-1, 3)
    verts = []
    for line in data.decode("ascii", "ignore").splitlines():
        p = line.split()
        if len(p) == 4 and p[0] == "vertex":
            verts.append((float(p[1]), float(p[2]), float(p[3])))
    v = np.array(verts, np.float32)
    return v, np.arange(len(v) - len(v) % 3, dtype=np.int64).reshape(-1, 3)


_PLY_T = {"char": "i1", "uchar": "u1", "short": "i2", "ushort": "u2", "int": "i4", "uint": "u4",
          "float": "f4", "double": "f8", "int8": "i1", "uint8": "u1", "int16": "i2", "uint16": "u2",
          "int32": "i4", "uint32": "u4", "float32": "f4", "float64": "f8"}


def _load_ply(path):
    with open(path, "rb") as f:
        data = f.read()
    end = data.index(b"end_header")
    end = data.index(b"\n", end) + 1
    head = data[:end].decode("ascii", "ignore").splitlines()
    fmt, elems = "ascii", []
    for line in head:
        p = line.split()
        if not p:
            continue
        if p[0] == "format":
            fmt = p[1]
        elif p[0] == "element":
            elems.append([p[1], int(p[2]), []])
        elif p[0] == "property" and elems:
            elems[-1][2].append(p[1:])
    body = data[end:]
    verts, tris = None, []
    if fmt == "ascii":
        lines = body.decode("ascii", "ignore").splitlines()
        pos = 0
        for name, count, props in elems:
            rows = lines[pos:pos + count]
            pos += count
            if name == "vertex":
                names = [p[-1] for p in props]
                ix = [names.index(c) for c in "xyz"]
                verts = np.array([[float(r.split()[i]) for i in ix] for r in rows], np.float32)
            elif name == "face":
                for r in rows:
                    t = r.split()
                    n = int(t[0])
                    idx = [int(x) for x in t[1:1 + n]]
                    for k in range(1, n - 1):
                        tris.append((idx[0], idx[k], idx[k + 1]))
    elif fmt == "binary_little_endian":
        off = 0
        for name, count, props in elems:
            if name == "vertex" and all(p[0] != "list" for p in props):
                dt = np.dtype([(p[-1], "<" + _PLY_T[p[0]]) for p in props])
                arr = np.frombuffer(body, dt, count=count, offset=off)
                verts = np.stack([arr["x"], arr["y"], arr["z"]], 1).astype(np.float32)
                off += dt.itemsize * count
            elif name == "face" and len(props) == 1 and props[0][0] == "list":
                ct, it = "<" + _PLY_T[props[0][1]], "<" + _PLY_T[props[0][2]]
                csz, isz = np.dtype(ct).itemsize, np.dtype(it).itemsize
                for _ in range(count):
                    n = int(np.frombuffer(body, ct, 1, off)[0])
                    idx = np.frombuffer(body, it, n, off + csz).tolist()
                    off += csz + n * isz
                    for k in range(1, n - 1):
                        tris.append((idx[0], idx[k], idx[k + 1]))
            else:
                raise ValueError("PLY binário com layout não suportado")
    else:
        raise ValueError("formato PLY não suportado: " + fmt)
    if verts is None:
        raise ValueError("PLY sem vértices")
    return verts, np.array(tris, np.int64)


_GLTF_CT = {5120: "i1", 5121: "u1", 5122: "i2", 5123: "u2", 5125: "u4", 5126: "f4"}
_GLTF_N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def _quat_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0],
                     [0, 0, 0, 1]], np.float64)


def _node_matrix(n):
    if "matrix" in n:
        return np.array(n["matrix"], np.float64).reshape(4, 4).T
    t = np.eye(4)
    t[:3, 3] = n.get("translation", (0, 0, 0))
    r = _quat_mat(n.get("rotation", (0, 0, 0, 1)))
    s = np.diag(list(n.get("scale", (1, 1, 1))) + [1])
    return t @ r @ s


def _load_gltf(path):
    base = os.path.dirname(path)
    with open(path, "rb") as f:
        raw = f.read()
    glb_bin = None
    if raw[:4] == b"glTF":
        off, doc = 12, None
        while off + 8 <= len(raw):
            ln, ty = struct.unpack_from("<II", raw, off)
            chunk = raw[off + 8:off + 8 + ln]
            if ty == 0x4E4F534A:
                doc = json.loads(chunk.decode("utf-8"))
            elif ty == 0x004E4942 and glb_bin is None:
                glb_bin = chunk
            off += 8 + ln
    else:
        doc = json.loads(raw.decode("utf-8"))
    buffers = []
    for b in doc.get("buffers", []):
        uri = b.get("uri")
        if uri is None:
            buffers.append(glb_bin or b"")
        elif uri.startswith("data:"):
            import base64
            buffers.append(base64.b64decode(uri.split(",", 1)[1]))
        else:
            from urllib.parse import unquote
            with open(os.path.join(base, unquote(uri)), "rb") as bf:
                buffers.append(bf.read())

    def accessor(i):
        a = doc["accessors"][i]
        if "bufferView" not in a:
            raise ValueError("accessor sem bufferView (sparse/Draco não suportado)")
        bv = doc["bufferViews"][a["bufferView"]]
        buf = buffers[bv["buffer"]]
        nc, dt = _GLTF_N[a["type"]], np.dtype("<" + _GLTF_CT[a["componentType"]])
        start = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = bv.get("byteStride", 0) or nc * dt.itemsize
        count = a["count"]
        if stride == nc * dt.itemsize:
            return np.frombuffer(buf, dt, count * nc, start).reshape(count, nc)
        out = np.empty((count, nc), dt)
        for k in range(count):
            out[k] = np.frombuffer(buf, dt, nc, start + k * stride)
        return out

    all_v, all_t, base_idx = [], [], 0
    nodes = doc.get("nodes", [])
    scene = doc.get("scenes", [{}])[doc.get("scene", 0)] if doc.get("scenes") else {}
    roots = scene.get("nodes", list(range(len(nodes))))

    def walk(ni, parent, depth=0):
        nonlocal base_idx
        if depth > 64:
            return
        n = nodes[ni]
        m = parent @ _node_matrix(n)
        if "mesh" in n:
            for prim in doc["meshes"][n["mesh"]].get("primitives", []):
                if prim.get("mode", 4) != 4 or "POSITION" not in prim.get("attributes", {}):
                    continue
                p = accessor(prim["attributes"]["POSITION"]).astype(np.float64)
                p = (np.c_[p, np.ones(len(p))] @ m.T)[:, :3]
                if "indices" in prim:
                    idx = accessor(prim["indices"]).reshape(-1).astype(np.int64)
                else:
                    idx = np.arange(len(p), dtype=np.int64)
                idx = idx[:len(idx) - len(idx) % 3].reshape(-1, 3)
                all_v.append(p.astype(np.float32))
                all_t.append(idx + base_idx)
                base_idx += len(p)
        for c in n.get("children", []):
            walk(c, m, depth + 1)

    for r in roots:
        walk(r, np.eye(4))
    if not all_v:
        raise ValueError("glTF sem malhas de triângulos legíveis")
    return np.concatenate(all_v), np.concatenate(all_t)


def load_mesh(path):
    ext = os.path.splitext(path)[1].lower()
    fn = {".obj": _load_obj, ".stl": _load_stl, ".ply": _load_ply, ".gltf": _load_gltf, ".glb": _load_gltf}[ext]
    v, t = fn(path)
    if len(v) == 0 or len(t) == 0:
        raise ValueError("modelo sem triângulos")
    if t.max() >= len(v) or t.min() < 0:
        raise ValueError("índices fora do intervalo")
    if ext in Z_UP:
        v = v[:, [0, 2, 1]] * np.array([1, 1, -1], np.float32)  # Z-up -> Y-up
    return v.astype(np.float32), t


# ----------------------------------------------------------------- Rasterizador
def render_mesh(verts, tris, size=THUMB_SIZE, yaw=35.0, pitch=22.0):
    """Retorna array uint8 (size, size, 4) RGBA (fundo transparente)."""
    if len(tris) > MAX_TRIS:
        tris = tris[:: int(math.ceil(len(tris) / MAX_TRIS))]
    v = verts.astype(np.float64)
    v = v - (v.min(0) + v.max(0)) / 2
    ext = float(np.abs(v).max()) or 1.0
    v /= ext
    cy, sy, cp, sp = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), \
        math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    v = v @ ry.T @ rx.T
    tri_v = v[tris]                                    # (M,3,3)
    n = np.cross(tri_v[:, 1] - tri_v[:, 0], tri_v[:, 2] - tri_v[:, 0])
    ln = np.linalg.norm(n, axis=1)
    good = ln > 1e-12
    tri_v, n, ln = tri_v[good], n[good], ln[good]
    n = n / ln[:, None]
    n[n[:, 2] < 0] *= -1                               # duas faces: vira para a câmera (+z)
    light = np.array([-0.4, 0.6, 0.7])
    light /= np.linalg.norm(light)
    shade = np.clip(0.25 + 0.75 * np.clip(n @ light, 0, 1), 0, 1)
    col = (shade * 215 + 25).astype(np.uint8)
    pad = 0.08 * size
    scale = (size - 2 * pad) / 2 * 0.98
    sx = tri_v[:, :, 0] * scale + size / 2
    sy_ = size / 2 - tri_v[:, :, 1] * scale
    sz = tri_v[:, :, 2]
    zbuf = np.full((size, size), -1e9)
    img = np.zeros((size, size, 4), np.uint8)
    for i in range(len(tri_v)):
        x, y, z = sx[i], sy_[i], sz[i]
        x0, x1 = int(max(0, math.floor(x.min()))), int(min(size - 1, math.ceil(x.max())))
        y0, y1 = int(max(0, math.floor(y.min()))), int(min(size - 1, math.ceil(y.max())))
        if x1 < x0 or y1 < y0:
            continue
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-12:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        w2 = 1 - w0 - w1
        eps = -1e-4
        inside = (w0 >= eps) & (w1 >= eps) & (w2 >= eps)
        if not inside.any():
            continue
        depth = w0 * z[0] + w1 * z[1] + w2 * z[2]
        zs = zbuf[y0:y1 + 1, x0:x1 + 1]
        upd = inside & (depth > zs)
        if upd.any():
            zs[upd] = depth[upd]
            sub = img[y0:y1 + 1, x0:x1 + 1]
            sub[upd] = (col[i], col[i], int(min(255, int(col[i]) * 1.06)), 255)
    return img


def write_png(path, rgba):
    h, w = rgba.shape[:2]
    raw = b"".join(b"\x00" + rgba[y].tobytes() for y in range(h))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) \
        + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(png)
    os.replace(tmp, path)


# -------------------------------------------------------------------- Cache
def thumb_path(root, rel_path, abs_path):
    """Caminho do PNG; o nome inclui tamanho+mtime para invalidar quando o modelo muda."""
    st = os.stat(abs_path)
    key = hashlib.sha1(("%s|%d|%d" % (rel_path, st.st_size, int(st.st_mtime))).encode()).hexdigest()[:16]
    return os.path.join(root, THUMB_DIR, key + ".png")


def ensure_thumb(root, rel_path, size=THUMB_SIZE):
    """Retorna (caminho_png | None, mensagem). Gera se ainda não existe."""
    ab = os.path.join(root, rel_path)
    ext = os.path.splitext(rel_path)[1].lower()
    if ext not in SUPPORTED:
        return None, "formato %s sem miniatura (só %s)" % (ext, ", ".join(sorted(SUPPORTED)))
    try:
        if os.path.getsize(ab) > MAX_FILE_BYTES:
            return None, "arquivo grande demais (> 64 MB)"
        out = thumb_path(root, rel_path, ab)
        if os.path.isfile(out):
            return out, ""
        os.makedirs(os.path.dirname(out), exist_ok=True)
        v, t = load_mesh(ab)
        write_png(out, render_mesh(v, t, size))
        return out, ""
    except Exception as e:  # arquivo ruim não pode derrubar o editor
        return None, "%s: %s" % (type(e).__name__, e)
