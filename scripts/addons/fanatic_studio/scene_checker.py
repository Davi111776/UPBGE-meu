# SPDX-License-Identifier: GPL-2.0-or-later
"""Scene Checker e Real-time Scene Statistics (Módulo 8) no editor.

- Estatísticas ao vivo (timer adaptativo): objetos, vértices, triângulos, materiais, texturas,
  luzes, partículas, draw calls estimadas e memória estimada.
- Scene Checker (botão): problemas classificados em Erro/Aviso/Info, com o item afetado e botão
  Selecionar. NÃO corrige nada sozinho (otimização automática ficou para um addon futuro).

Contagens usam a malha base (sem modificadores) a menos que "Usar modificadores" esteja ligado.
Ainda não foi executado no Blender/UPBGE real (ver doc/fanatic/MODULE8_CHECKER.md).
"""

import hashlib
import os
import textwrap
import time

import bpy
from bpy.props import (BoolProperty, CollectionProperty, EnumProperty, IntProperty, PointerProperty,
                       StringProperty)

from . import scene_checker_core as core

REPORT_NAME = "Fanatic Scene Report"
_live = {}          # scene.name -> stats dict
_tri_cache = {}     # (mesh, nv, np, nl) -> (tris)
_next_interval = 2.0


# ---------------------------------------------------------------- Dados
class FanaticCheckIssue(bpy.types.PropertyGroup):
    sev: StringProperty()
    code: StringProperty()
    msg: StringProperty()
    items: StringProperty()        # nomes separados por \n


class FanaticCheckSettings(bpy.types.PropertyGroup):
    target: EnumProperty(name="Perfil de hardware", default='PC_MID', items=[
        ('ANDROID', "Android", "Metas para celulares intermediários"),
        ('PC_WEAK', "PC fraco", ""), ('PC_MID', "PC intermediário", ""), ('PC_HIGH', "PC potente", "")])
    use_evaluated: BoolProperty(name="Usar modificadores", default=False,
                                description="Conta triângulos depois dos modificadores (mais lento)")
    live: BoolProperty(name="Estatísticas ao vivo", default=True)
    issues: CollectionProperty(type=FanaticCheckIssue)
    index: IntProperty()
    last_check: StringProperty()


# ---------------------------------------------------------------- Coleta
def _mesh_counts(ob, evaluated):
    me = ob.data
    if evaluated and ob.modifiers:
        try:
            dg = bpy.context.evaluated_depsgraph_get()
            me = ob.evaluated_get(dg).data
        except Exception:
            me = ob.data
    key = (me.name_full if hasattr(me, "name_full") else me.name, len(me.vertices), len(me.polygons), len(me.loops), evaluated)
    hit = _tri_cache.get(key) if not (evaluated and ob.modifiers) else None
    if hit is not None:
        return len(me.vertices), hit
    tris = 0
    try:
        import numpy as np
        arr = np.empty(len(me.polygons), dtype=np.int32)
        me.polygons.foreach_get("loop_total", arr)
        tris = int(np.maximum(arr - 2, 0).sum())
    except Exception:
        try:
            me.calc_loop_triangles()
            tris = len(me.loop_triangles)
        except Exception:
            tris = len(me.polygons)
    if not (evaluated and ob.modifiers):
        if len(_tri_cache) > 20000:
            _tri_cache.clear()
        _tri_cache[key] = tris
    return len(me.vertices), tris


def _geom_hash(me):
    try:
        import numpy as np
        n = len(me.vertices)
        if n == 0 or n > 2_000_000:
            return ""
        co = np.empty(n * 3, dtype=np.float32)
        me.vertices.foreach_get("co", co)
        co = co.astype(np.float64)
        return "%d|%d|%.3f|%.3f" % (n, len(me.polygons), co.sum(), (co * co).sum())
    except Exception:
        return ""


def _collider(ob):
    try:
        g = ob.game
        pt = g.physics_type
        if pt in ('NO_COLLISION', 'OCCLUDER'):
            return None
        dynamic = pt in ('DYNAMIC', 'RIGID_BODY', 'SOFT_BODY')
        if g.use_collision_bounds:
            kind = g.collision_bounds_type
        else:
            kind = "CONVEX_HULL" if dynamic else "TRIANGLE_MESH"
        return {"kind": kind, "dynamic": dynamic}
    except Exception:
        return None


def _node_value(sock):
    v = getattr(sock, "default_value", None)
    if v is None:
        return None
    try:
        return tuple(round(float(x), 4) for x in v)
    except TypeError:
        try:
            return round(float(v), 4)
        except (TypeError, ValueError):
            return str(v)


def material_signature(mat):
    """Hash do conteúdo do material (nós, valores, imagens, ligações), ignorando o nome."""
    h = hashlib.sha1()
    if mat.use_nodes and mat.node_tree:
        nt = mat.node_tree
        for n in sorted(nt.nodes, key=lambda n: n.name):
            h.update(n.bl_idname.encode())
            if getattr(n, "image", None) is not None:
                h.update(n.image.name.encode())
            for s in n.inputs:
                if not s.is_linked:
                    h.update(repr(_node_value(s)).encode())
        for l in sorted(nt.links, key=lambda l: (l.from_node.name, l.from_socket.identifier, l.to_node.name, l.to_socket.identifier)):
            h.update(("%s.%s>%s.%s" % (l.from_node.name, l.from_socket.identifier, l.to_node.name, l.to_socket.identifier)).encode())
    else:
        h.update(repr((tuple(round(x, 4) for x in mat.diffuse_color), round(mat.metallic, 4), round(mat.roughness, 4))).encode())
    h.update(repr((mat.blend_method, mat.use_backface_culling)).encode())
    return h.hexdigest()


def collect_snapshot(scene, deep=False, evaluated=False):
    """deep=True calcula assinaturas de material e hash de geometria (usado só no Check)."""
    objs, lights, parts = [], [], []
    used_mats, seen_mesh_hash = {}, {}
    for ob in scene.objects:
        try:
            visible = not ob.hide_viewport and not ob.hide_get()
        except Exception:
            visible = not ob.hide_viewport
        d = {"name": ob.name, "type": ob.type, "visible": visible, "tris": 0, "verts": 0, "slots": 0,
             "mesh": "", "geom_hash": "", "has_lod": False, "collider": None}
        if ob.type == 'MESH' and ob.data:
            d["verts"], d["tris"] = _mesh_counts(ob, evaluated)
            d["mesh"] = ob.data.name
            d["slots"] = sum(1 for s in ob.material_slots if s.material)
            low = ob.name.lower()
            d["has_lod"] = "_lod" in low or bool(ob.get("fanatic_lod"))
            d["collider"] = _collider(ob)
            if deep:
                if ob.data.name not in seen_mesh_hash:
                    seen_mesh_hash[ob.data.name] = _geom_hash(ob.data)
                d["geom_hash"] = seen_mesh_hash[ob.data.name]
            for s in ob.material_slots:
                if s.material:
                    used_mats[s.material.name] = s.material
        elif ob.type == 'LIGHT' and visible:
            lights.append({"name": ob.name, "type": ob.data.type, "shadow": bool(getattr(ob.data, "use_shadow", False))})
        for ps in getattr(ob, "particle_systems", []):
            if visible:
                parts.append({"object": ob.name, "count": int(ps.settings.count)})
        objs.append(d)

    mats, used_imgs = [], {}
    for m in used_mats.values():
        mats.append({"name": m.name, "sig": material_signature(m) if deep else m.name, "users": m.users})
        if m.use_nodes and m.node_tree:
            for n in m.node_tree.nodes:
                img = getattr(n, "image", None)
                if img is not None and n.bl_idname == 'ShaderNodeTexImage':
                    used_imgs[img.name] = img
    imgs = []
    for img in bpy.data.images:
        if img.users == 0 or img.type in ('RENDER_RESULT', 'COMPOSITING'):
            continue
        path = bpy.path.abspath(img.filepath) if img.filepath else ""
        missing = img.source == 'FILE' and not img.packed_file and bool(path) and not os.path.isfile(path)
        w, h = (0, 0) if missing else tuple(img.size)
        imgs.append({"name": img.name, "w": w, "h": h, "path": path, "missing": missing, "used": img.name in used_imgs})
    sounds = []
    for s in bpy.data.sounds:
        path = bpy.path.abspath(s.filepath) if s.filepath else ""
        if s.packed_file:
            size, missing = s.packed_file.size, False
        else:
            missing = not os.path.isfile(path)
            size = 0 if missing else os.path.getsize(path)
        sounds.append({"name": s.name, "size": size, "missing": missing, "path": path})
    libs = [{"path": bpy.path.abspath(l.filepath), "missing": not os.path.isfile(bpy.path.abspath(l.filepath))}
            for l in bpy.data.libraries]
    gc = getattr(getattr(scene, "fanatic", None), "game_camera", None)
    cam_ob = gc or scene.camera
    cam = None
    if cam_ob is not None and cam_ob.type == 'CAMERA':
        cam = {"name": cam_ob.name, "clip_start": cam_ob.data.clip_start, "clip_end": cam_ob.data.clip_end}
    return {"objects": objs, "materials": mats, "images": imgs, "lights": lights, "particles": parts,
            "sounds": sounds, "libraries": libs, "camera": cam, "has_game_camera": gc is not None}


# ---------------------------------------------------------------- Live
def _tick():
    global _next_interval
    try:
        sc = bpy.context.scene
        if sc is not None and hasattr(sc, "fanatic_check") and sc.fanatic_check.live \
                and bpy.context.mode in ('OBJECT', 'POSE'):
            t0 = time.perf_counter()
            snap = collect_snapshot(sc, deep=False, evaluated=sc.fanatic_check.use_evaluated)
            _live[sc.name] = core.compute_stats(snap)
            dur = time.perf_counter() - t0
            _next_interval = min(10.0, max(2.0, dur * 25))     # nunca passa de ~4% do tempo
            for win in bpy.context.window_manager.windows:
                for area in win.screen.areas:
                    if area.type == 'VIEW_3D':
                        area.tag_redraw()
    except Exception as exc:
        print("[Fanatic Checker] estatísticas falharam:", exc)
    return _next_interval


# ---------------------------------------------------------------- Operadores
def _write_text(name, text):
    t = bpy.data.texts.get(name) or bpy.data.texts.new(name)
    t.clear()
    t.write(text)


class FANATIC_OT_scene_check(bpy.types.Operator):
    bl_idname = "fanatic.scene_check"
    bl_label = "Verificar cena"
    bl_description = "Analisa a cena para o perfil escolhido. Só informa: não altera nada"

    def execute(self, context):
        sc = context.scene
        cs = sc.fanatic_check
        t0 = time.perf_counter()
        snap = collect_snapshot(sc, deep=True, evaluated=cs.use_evaluated)
        stats, issues = core.check(snap, cs.target)
        _live[sc.name] = stats
        cs.issues.clear()
        for i in issues:
            it = cs.issues.add()
            it.sev, it.code, it.msg, it.items = i["sev"], i["code"], i["msg"], "\n".join(i["items"])
        cs.index = 0
        cs.last_check = "%s · %.2f s" % (time.strftime("%H:%M:%S"), time.perf_counter() - t0)
        _write_text(REPORT_NAME, core.format_report(cs.target, stats, issues))
        ne = sum(1 for i in issues if i["sev"] == core.ERROR)
        nw = sum(1 for i in issues if i["sev"] == core.WARNING)
        self.report({'WARNING' if (ne or nw) else 'INFO'}, "%d erro(s), %d aviso(s). Relatório: texto '%s'." % (ne, nw, REPORT_NAME))
        return {'FINISHED'}


class FANATIC_OT_scene_check_select(bpy.types.Operator):
    bl_idname = "fanatic.scene_check_select"
    bl_label = "Selecionar itens"
    bl_description = "Seleciona na cena os objetos citados no problema (materiais/texturas: seleciona quem os usa)"

    def execute(self, context):
        cs = context.scene.fanatic_check
        if not (0 <= cs.index < len(cs.issues)):
            return {'CANCELLED'}
        names = {n for n in cs.issues[cs.index].items.split("\n") if n}
        if not names:
            self.report({'INFO'}, "Este problema não cita objetos.")
            return {'CANCELLED'}
        if context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        for o in context.selected_objects:
            o.select_set(False)
        picked, first = 0, None
        for ob in context.scene.objects:
            hit = ob.name in names or any(s.material and s.material.name in names for s in ob.material_slots)
            if not hit and ob.type == 'MESH':
                for s in ob.material_slots:
                    if s.material and s.material.use_nodes and s.material.node_tree:
                        if any(getattr(n, "image", None) and n.image.name in names for n in s.material.node_tree.nodes):
                            hit = True
                            break
            if hit:
                try:
                    ob.select_set(True)
                    picked += 1
                    first = first or ob
                except RuntimeError:
                    pass
        if first:
            context.view_layer.objects.active = first
        self.report({'INFO'}, "%d objeto(s) selecionado(s)." % picked)
        return {'FINISHED'}


# ---------------------------------------------------------------- UI
_SEV_ICON = {core.ERROR: 'CANCEL', core.WARNING: 'ERROR', core.INFO: 'INFO'}


class FANATIC_UL_issues(bpy.types.UIList):
    def draw_item(self, _context, layout, _data, item, _icon, _active, _prop, _idx=0, _flt=0):
        layout.label(text="%s — %s" % (item.code, item.msg[:60]), icon=_SEV_ICON.get(item.sev, 'INFO'))


class FANATIC_PT_scene_checker(bpy.types.Panel):
    bl_label = "Scene Checker"
    bl_idname = "FANATIC_PT_scene_checker"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"

    def draw(self, context):
        sc = context.scene
        cs = sc.fanatic_check
        lay = self.layout
        st = _live.get(sc.name)
        box = lay.box()
        row = box.row()
        row.label(text="Estatísticas", icon='GRAPH')
        row.prop(cs, "live", text="Ao vivo")
        if st:
            col = box.column(align=True)
            col.label(text="Objetos %d · Malhas %d · Luzes %d (%d c/ sombra)" % (st["objects"], st["meshes"], st["lights"], st["lights_shadow"]))
            col.label(text="Vértices %d · Triângulos %d" % (st["vertices"], st["triangles"]))
            col.label(text="Materiais %d · Texturas %d · Partículas %d" % (st["materials"], st["textures"], st["particles"]))
            col.label(text="Draw calls ~%d (sem instancing)" % st["draw_calls"])
            col.label(text="Memória ~%s (tex %s, sem compressão)" % (core.mb(st["memory_bytes"]), core.mb(st["tex_bytes"])))
        else:
            box.label(text="Aguardando a primeira leitura…" if cs.live else "Ligue 'Ao vivo' ou rode a verificação")
        box.prop(cs, "use_evaluated")
        lay.prop(cs, "target")
        lay.operator("fanatic.scene_check", icon='VIEWZOOM')
        if cs.last_check:
            lay.label(text="Última verificação: " + cs.last_check)
        if len(cs.issues):
            lay.template_list("FANATIC_UL_issues", "", cs, "issues", cs, "index", rows=5)
            if 0 <= cs.index < len(cs.issues):
                it = cs.issues[cs.index]
                b = lay.box()
                for line in textwrap.wrap(it.msg, 52):
                    b.label(text=line)
                if it.items:
                    b.operator("fanatic.scene_check_select", icon='RESTRICT_SELECT_OFF')
            lay.label(text="Relatório completo: texto '%s'" % REPORT_NAME)


classes = (FanaticCheckIssue, FanaticCheckSettings, FANATIC_OT_scene_check, FANATIC_OT_scene_check_select,
           FANATIC_UL_issues, FANATIC_PT_scene_checker)


def register():
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.Scene.fanatic_check = PointerProperty(type=FanaticCheckSettings)
    if not bpy.app.timers.is_registered(_tick):
        bpy.app.timers.register(_tick, first_interval=3.0, persistent=True)


def unregister():
    if bpy.app.timers.is_registered(_tick):
        bpy.app.timers.unregister(_tick)
    del bpy.types.Scene.fanatic_check
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
