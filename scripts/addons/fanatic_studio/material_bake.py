# SPDX-License-Identifier: GPL-2.0-or-later
"""One-Click Material Bake com backup e restauração (Módulo 6).

Fluxo: o material original NUNCA é alterado nem apagado: ele recebe "fake user" e
continua dentro do .blend; o slot passa a usar um material novo baseado em texturas
assadas. `restore_originals` devolve o original. Requer Cycles (o bake usa o Cycles
temporariamente; o motor de render do usuário é restaurado).
"""

import json
import os

import bpy

from . import bake_analysis

BACKUP_PROP = "fanatic_bake_backup"
TARGET_NODE = "FANATIC_BAKE_TARGET"
SUFFIX = "_FanBaked"
DATA_CHANNELS = {"roughness", "metallic", "normal", "alpha", "ao"}  # imagens Non-Color


# ---------------------------------------------------------------- Inspeção
def _output_node(mat):
    nt = mat.node_tree
    for target in ('CYCLES', 'ALL'):
        try:
            n = nt.get_output_node(target)
        except Exception:
            n = None
        if n:
            return n
    return None


def principled_of(mat):
    """Principled BSDF ligado direto à saída de superfície, ou None."""
    if not (mat and mat.use_nodes and mat.node_tree):
        return None
    out = _output_node(mat)
    if not out:
        return None
    sock = out.inputs.get("Surface")
    if sock and sock.is_linked and sock.links[0].from_node.type == 'BSDF_PRINCIPLED':
        return sock.links[0].from_node
    return None


def _socket(node, logical):
    for name in bake_analysis.SOCKETS[logical]:
        s = node.inputs.get(name)
        if s is not None:
            return s
    return None


def _constant(sock):
    dv = getattr(sock, "default_value", None)
    if dv is None:
        return None
    try:
        return tuple(dv)
    except TypeError:
        return float(dv)


def describe(mat, want_ao=False):
    """Resumo do material para análise/plano."""
    nodes = []
    for n in mat.node_tree.nodes:
        info = {"type": n.type}
        if n.type == 'TEX_COORD':
            info["used_outputs"] = [o.name for o in n.outputs if o.is_linked]
        nodes.append(info)
    animated = bool(mat.node_tree.animation_data and
                    (mat.node_tree.animation_data.action or mat.node_tree.animation_data.drivers))
    analysis = bake_analysis.analyze_nodes(nodes, animated)
    pr = principled_of(mat)
    inputs = {}
    if pr:
        for ch in bake_analysis.SOCKETS:
            s = _socket(pr, ch)
            if s is not None:
                inputs[ch] = {"linked": s.is_linked, "constant": None if s.is_linked else _constant(s)}
    bake, constants = bake_analysis.plan_channels(inputs, analysis["has_ao_node"], want_ao)
    ok, why = bake_analysis.eligibility(analysis, pr is not None, bake, bool(mat.get("fanatic_baked_from")))
    return {"eligible": ok, "reason": why, "warnings": analysis["warnings"], "bake": bake, "constants": constants}


# ---------------------------------------------------------------- Bake
class _State:
    """Guarda e restaura configurações da cena alteradas pelo bake."""

    def __init__(self, scene):
        self.scene = scene
        self.engine = scene.render.engine
        c = scene.cycles
        self.vals = {k: getattr(c, k) for k in ("samples", "device", "use_denoising") if hasattr(c, k)}

    def setup(self, samples):
        s = self.scene
        s.render.engine = 'CYCLES'
        s.cycles.samples = samples
        s.cycles.device = 'CPU'
        if hasattr(s.cycles, "use_denoising"):
            s.cycles.use_denoising = False

    def restore(self):
        self.scene.render.engine = self.engine
        for k, v in self.vals.items():
            try:
                setattr(self.scene.cycles, k, v)
            except Exception:
                pass


def _ensure_uv(obj, force_unwrap, report):
    me = obj.data
    if not force_unwrap and me.uv_layers:
        layer = me.uv_layers.active or me.uv_layers[0]
        try:
            import numpy as np
            a = np.empty(len(layer.data) * 2, dtype=np.float32)
            layer.data.foreach_get("uv", a)
            if a.size and (a.min() < -0.001 or a.max() > 1.001):
                report.append(("WARNING", "%s: UVs fora de 0–1 (tiles); o bake pode ficar incorreto." % obj.name))
        except Exception:
            pass
        return layer.name
    layer = me.uv_layers.new(name="FanaticBake")
    me.uv_layers.active = layer
    prev_active = bpy.context.view_layer.objects.active
    bpy.context.view_layer.objects.active = obj
    try:
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.smart_project(angle_limit=1.15192, island_margin=0.02)
    finally:
        if bpy.context.object and bpy.context.object.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        bpy.context.view_layer.objects.active = prev_active
    report.append(("INFO", "%s: UV gerada automaticamente (smart project)." % obj.name))
    return layer.name


def _bake_image(name, size, channel):
    img = bpy.data.images.new(name, size, size, alpha=(channel in ("alpha", "base_color")), float_buffer=False)
    img.colorspace_settings.name = 'Non-Color' if channel in DATA_CHANNELS else 'sRGB'
    return img


def _target_node(mat, image):
    nt = mat.node_tree
    n = nt.nodes.get(TARGET_NODE)
    if n is None:
        n = nt.nodes.new("ShaderNodeTexImage")
        n.name = n.label = TARGET_NODE
    n.image = image
    for o in nt.nodes:
        o.select = False
    n.select = True
    nt.nodes.active = n
    return n


def _bake_via_emission(mat, pr, source_sock, size_image, margin):
    """Liga a origem do canal a um Emission temporário e assa 'EMIT' (cor exata, sem iluminação)."""
    nt = mat.node_tree
    out = _output_node(mat)
    surf = out.inputs["Surface"]
    original_from = surf.links[0].from_socket
    emit = nt.nodes.new("ShaderNodeEmission")
    try:
        nt.links.new(source_sock, emit.inputs["Color"])
        nt.links.new(emit.outputs[0], surf)
        bpy.ops.object.bake(type='EMIT', margin=margin, use_clear=True)
    finally:
        nt.links.new(original_from, surf)
        nt.nodes.remove(emit)


def _bake_constant_color(mat, color, margin):
    """Canal ligado só a um valor constante dentro de Emission (usado raramente)."""
    nt = mat.node_tree
    out = _output_node(mat)
    surf = out.inputs["Surface"]
    original_from = surf.links[0].from_socket
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.inputs["Color"].default_value = color
    try:
        nt.links.new(emit.outputs[0], surf)
        bpy.ops.object.bake(type='EMIT', margin=margin, use_clear=True)
    finally:
        nt.links.new(original_from, surf)
        nt.nodes.remove(emit)


def _save_image(img, subdir_name, report):
    if bpy.data.filepath:
        folder = os.path.join(os.path.dirname(bpy.data.filepath), "fanatic_baked")
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, bpy.path.clean_name(img.name) + ".png")
        img.filepath_raw = path
        img.file_format = 'PNG'
        img.save()
    else:
        img.pack()
        report.append(("INFO", "Arquivo .blend ainda não salvo: imagens baked empacotadas no .blend."))


def _copy_unlinked_inputs(src, dst, skip):
    for s in src.inputs:
        if s.is_linked or s.name in skip or s.type == 'SHADER':
            continue
        d = dst.inputs.get(s.name)
        if d is None or d.type != s.type or not hasattr(s, "default_value"):
            continue
        try:
            dv = s.default_value
            d.default_value = tuple(dv) if hasattr(dv, "__len__") else dv
        except Exception:
            pass


def _build_baked_material(orig, pr, name, images, uv_name, constants):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    out.location, bsdf.location = (600, 0), (300, 0)
    skip = set()
    for ch in bake_analysis.SOCKETS:
        for nm in bake_analysis.SOCKETS[ch]:
            if ch in images or (ch in ("normal",) and ch in images):
                skip.add(nm)
    _copy_unlinked_inputs(pr, bsdf, skip)
    uvn = nt.nodes.new("ShaderNodeUVMap")
    uvn.uv_map = uv_name
    uvn.location = (-700, 0)
    y = 300
    for ch, img in images.items():
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.location = (-450, y)
        y -= 280
        nt.links.new(uvn.outputs["UV"], tex.inputs["Vector"])
        if ch == "normal":
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nm.uv_map = uv_name
            nm.location = (-150, y + 280)
            nt.links.new(tex.outputs["Color"], nm.inputs["Color"])
            nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
        elif ch == "ao":
            mix = nt.nodes.new("ShaderNodeMix") if hasattr(bpy.types, "ShaderNodeMix") else nt.nodes.new("ShaderNodeMixRGB")
            mix.location = (-150, y + 280)
            # AO multiplica a cor base (aproximação comum; AO assado não é um canal do Principled)
            try:
                mix.data_type = 'RGBA'
                mix.blend_type = 'MULTIPLY'
                mix.inputs[0].default_value = 1.0
                a, b = mix.inputs[6], mix.inputs[7]
                res = mix.outputs[2]
            except Exception:
                mix.blend_type = 'MULTIPLY'
                mix.inputs[0].default_value = 1.0
                a, b, res = mix.inputs[1], mix.inputs[2], mix.outputs[0]
            nt.links.new(tex.outputs["Color"], b)
            images["ao"] = (mix, a, res)  # ligado depois, quando a cor base estiver pronta
        else:
            sock = _socket(bsdf, ch)
            if sock is None:
                continue
            if ch in ("roughness", "metallic", "alpha"):
                nt.links.new(tex.outputs["Color"], sock)
            else:
                nt.links.new(tex.outputs["Color"], sock)
            if ch == "emission":
                st = bsdf.inputs.get("Emission Strength")
                if st is not None:
                    st.default_value = 1.0
    ao = images.get("ao")
    if isinstance(ao, tuple):
        mix, a, res = ao
        base_sock = _socket(bsdf, "base_color")
        if "base_color" in images:
            tex_bc = [n for n in nt.nodes if n.type == 'TEX_IMAGE' and n.image == images["base_color"]][0]
            nt.links.new(tex_bc.outputs["Color"], a)
        else:
            a.default_value = base_sock.default_value
        nt.links.new(res, base_sock)
        del images["ao"]
        images["ao"] = None
    # Aparência: copia modos de transparência quando houver alpha assado
    for attr in ("blend_method", "shadow_method", "alpha_threshold", "use_backface_culling",
                 "show_transparent_back", "surface_render_method"):
        try:
            setattr(mat, attr, getattr(orig, attr))
        except Exception:
            pass
    if "alpha" in images:
        for attr, val in (("surface_render_method", 'DITHERED'), ("blend_method", 'HASHED')):
            try:
                setattr(mat, attr, val)
            except Exception:
                pass
    return mat


def bake_objects(context, objects, resolution, include_ao=False, samples=16, force_unwrap=False, margin=8):
    """Assa todos os materiais elegíveis dos objetos. Retorna dict com 'items' e 'issues'."""
    if resolution not in (256, 512, 1024, 2048):
        raise ValueError("resolução deve ser 256, 512, 1024 ou 2048")
    scene = context.scene
    issues, items = [], []
    st = _State(scene)
    view_layer = context.view_layer
    prev_active = view_layer.objects.active
    prev_sel = [(o, o.select_get()) for o in view_layer.objects]
    done_pairs = set()
    try:
        st.setup(samples)
        for obj in objects:
            if obj.type != 'MESH' or not obj.material_slots:
                continue
            slots = [(i, s.material) for i, s in enumerate(obj.material_slots) if s.material]
            elig = []
            for i, m in slots:
                d = describe(m, include_ao)
                if d["eligible"]:
                    elig.append((i, m, d))
                else:
                    items.append({"object": obj.name, "material": m.name, "status": "mantido", "detail": d["reason"]})
            if not elig:
                continue
            for o in view_layer.objects:
                o.select_set(False)
            obj.select_set(True)
            view_layer.objects.active = obj
            uv_name = _ensure_uv(obj, force_unwrap, issues)
            backup = json.loads(obj.get(BACKUP_PROP, "[]"))
            dummy = bpy.data.images.new("FanaticBakeDummy", 4, 4)
            temp_imgs = [dummy]
            all_mats = [m for _, m in slots]
            try:
                for i, m, d in elig:
                    if (obj.name, m.name) in done_pairs:
                        continue
                    done_pairs.add((obj.name, m.name))
                    pr = principled_of(m)
                    images = {}
                    try:
                        for ch in d["bake"]:
                            img = _bake_image("%s_%s_%s" % (obj.name, m.name, ch), resolution, ch)
                            temp_imgs.append(img)
                            for mm in all_mats:  # todo material do objeto precisa de um alvo ativo
                                _target_node(mm, img if mm == m else dummy)
                            margin_px = margin
                            if ch == "normal":
                                bpy.ops.object.bake(type='NORMAL', normal_space='TANGENT', margin=margin_px, use_clear=True)
                            elif ch == "ao":
                                bpy.ops.object.bake(type='AO', margin=margin_px, use_clear=True)
                            elif ch == "emission":
                                bpy.ops.object.bake(type='EMIT', margin=margin_px, use_clear=True)
                            else:
                                src = _socket(pr, ch).links[0].from_socket
                                _bake_via_emission(m, pr, src, img, margin_px)
                            _save_image(img, "", issues)
                            images[ch] = img
                        baked = _build_baked_material(m, pr, m.name + "_" + obj.name + SUFFIX, images, uv_name, d["constants"])
                        baked["fanatic_baked_from"] = m.name
                        baked.use_fake_user = True
                        m.use_fake_user = True            # original fica salvo dentro do .blend
                        m["fanatic_original"] = True
                        backup.append({"slot": i, "original": m.name, "baked": baked.name})
                        obj.material_slots[i].material = baked
                        items.append({"object": obj.name, "material": m.name, "status": "baked",
                                      "detail": "canais: " + ", ".join(sorted(k for k in images if images[k] is not None or k == "ao")),
                                      "baked": baked.name})
                        for w in d["warnings"]:
                            issues.append(("WARNING", "%s / %s: %s" % (obj.name, m.name, w)))
                    except Exception as exc:  # um material com erro não derruba os outros
                        items.append({"object": obj.name, "material": m.name, "status": "erro", "detail": str(exc)})
                        issues.append(("ERROR", "%s / %s: %s" % (obj.name, m.name, exc)))
                obj[BACKUP_PROP] = json.dumps(backup)
            finally:
                for mm in all_mats:
                    n = mm.node_tree.nodes.get(TARGET_NODE) if mm.node_tree else None
                    if n:
                        mm.node_tree.nodes.remove(n)
                for im in temp_imgs:
                    if im.users == 0 or im is dummy:
                        if im is dummy:
                            bpy.data.images.remove(im)
    finally:
        st.restore()
        for o, s in prev_sel:
            try:
                o.select_set(s)
            except Exception:
                pass
        view_layer.objects.active = prev_active
    return {"items": items, "issues": issues}


def restore_originals(objects, delete_baked=False):
    """Devolve os materiais originais aos slots. Retorna lista de (objeto, material)."""
    restored = []
    for obj in objects:
        raw = obj.get(BACKUP_PROP)
        if not raw:
            continue
        keep = []
        for e in json.loads(raw):
            orig = bpy.data.materials.get(e["original"])
            if orig is None:
                keep.append(e)  # original sumiu (foi purgado?): não inventa; mantém o registro
                continue
            if e["slot"] < len(obj.material_slots):
                obj.material_slots[e["slot"]].material = orig
                restored.append((obj.name, orig.name))
            if delete_baked:
                b = bpy.data.materials.get(e["baked"])
                if b:
                    b.use_fake_user = False
                    if b.users == 0:
                        bpy.data.materials.remove(b)
        if keep:
            obj[BACKUP_PROP] = json.dumps(keep)
        else:
            del obj[BACKUP_PROP]
    return restored
