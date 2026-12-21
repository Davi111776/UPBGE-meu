# SPDX-License-Identifier: GPL-2.0-or-later
"""Animações no runtime (Módulo 7, versão simples).

Tudo o que for animado no editor entra sozinho na lista "Animações (Runtime)" e é tocado no
Play/jogo exportado: ações de objeto/armature, Shape Keys, modificadores, constraints,
propriedades custom, nós de material, luz e câmera. Cada clip tem opções editáveis
(autoplay, modo, velocidade, intervalo, blend in) e a animação em si continua sendo a action
normal do .blend: editou a action, o runtime já usa a nova.

Como funciona: um timer leve (2,5 s) + save/load detectam mudanças, atualizam a lista,
gravam `fanatic_animations.json` (e um Text de mesmo nome) e mantêm o objeto
FN_AnimationRuntime com o Python Component `fanatic_anim.AnimRuntime`.
"""

import hashlib
import os

import bpy
from bpy.app.handlers import persistent
from bpy.props import (BoolProperty, CollectionProperty, EnumProperty, FloatProperty, IntProperty,
                       PointerProperty, StringProperty)

from . import runtime_anim_core as core

HELPER_NAME = "FN_AnimationRuntime"
GAME_TEXT = "fanatic_anim.py"
COMPONENT = "fanatic_anim.AnimRuntime"
GEN_PREFIX = "FN_"
TICK_SECONDS = 2.5

_dirty = False          # alguma opção de clip foi editada: regrave o manifesto no próximo tick
_last_sig = {}          # scene.name -> assinatura barata do que está animado
_status = {}            # scene.name -> texto do painel
_msgs = {}              # scene.name -> avisos do último scan
_all_msgs = {}          # scene.name -> avisos do scan + validação (o que o painel mostra)


def _touch(_self=None, _context=None):
    global _dirty
    _dirty = True


# ---------------------------------------------------------------- Dados
class FanaticAnimClip(bpy.types.PropertyGroup):
    clip_id: StringProperty()
    owner: StringProperty(name="Objeto")
    kind: StringProperty()
    action: StringProperty(name="Action tocada")
    source_action: StringProperty(name="Action original")
    display: StringProperty()
    channels: StringProperty()
    unsupported: StringProperty()
    range_start: FloatProperty()
    range_end: FloatProperty()

    enabled: BoolProperty(name="No runtime", default=True, update=_touch,
                          description="Inclui este clip no jogo")
    autoplay: BoolProperty(name="Tocar ao iniciar", default=True, update=_touch,
                           description="Começa sozinho quando a cena inicia")
    mode: EnumProperty(name="Modo", default='LOOP', update=_touch,
                       items=[('PLAY', "Uma vez", "Play Once"), ('LOOP', "Loop", ""),
                              ('PING_PONG', "Ping-pong", "")])
    speed: FloatProperty(name="Velocidade", default=1.0, min=0.01, max=20.0, update=_touch)
    use_range: BoolProperty(name="Intervalo próprio", default=False, update=_touch,
                            description="Toca só uma parte dos frames")
    frame_start: IntProperty(name="Início", default=1, min=0, update=_touch)
    frame_end: IntProperty(name="Fim", default=1, min=1, update=_touch)
    blendin: FloatProperty(name="Blend In", default=0.0, min=0.0, max=300.0, update=_touch,
                           description="Frames de mistura com a animação anterior")


class FanaticAnimSettings(bpy.types.PropertyGroup):
    clips: CollectionProperty(type=FanaticAnimClip)
    index: IntProperty()
    auto_sync: BoolProperty(name="Sincronizar sozinho", default=True,
                            description="Detecta animações novas/alteradas a cada poucos segundos")


_EDIT_FIELDS = core.EDITABLE


# ---------------------------------------------------------------- Scan
def _fcurves(action):
    return list(action.fcurves) if action else []


def _paths(action):
    return [f.data_path for f in _fcurves(action)]


def _range(action):
    r = action.frame_range
    return float(r[0]), float(r[1])


def _clip(kind, owner, action, src=None, display=None, unsupported=(), channels=""):
    a, b = _range(src or action)
    return {"id": core.clip_id(kind, owner, action.name), "kind": kind, "owner": owner,
            "action": action.name, "source_action": (src.name if src else action.name),
            "display": display or action.name, "range_start": a, "range_end": b,
            "channels": channels or core.summarize_channels(_paths(src or action)),
            "unsupported": list(unsupported)}


def _gen_name(src_name, kind, name):
    base = "%s%s__%s_%s" % (GEN_PREFIX, src_name, kind[:3], name)
    if len(base) <= 60:
        return base
    return base[:48] + hashlib.sha1(base.encode()).hexdigest()[:11]


def scan_scene(scene):
    """Varre a cena. Retorna (clips, splits, avisos).

    splits = [(nome_da_action_gerada, action_original, [índices dos fcurves])]: modificadores,
    constraints e propriedades custom precisam de action própria no UPBGE (ver core.split_group)."""
    clips, splits, warns, seen = [], [], [], set()

    def add(c):
        if c["id"] not in seen:
            seen.add(c["id"])
            clips.append(c)

    for ob in scene.objects:
        if ob.name == HELPER_NAME:
            continue
        ad = ob.animation_data
        if ad:
            if ad.action:
                act = ad.action
                if act.name.startswith(GEN_PREFIX) and act.get("fanatic_generated"):
                    continue
                groups = {}
                main_idx = 0
                for i, f in enumerate(act.fcurves):
                    g = core.split_group(f.data_path)
                    if g:
                        groups.setdefault(g, []).append(i)
                    else:
                        main_idx += 1
                if main_idx:
                    kind = "ARMATURE" if ob.type == 'ARMATURE' else "OBJECT"
                    paths = [f.data_path for f in act.fcurves if not core.split_group(f.data_path)]
                    c = _clip(kind, ob.name, act, channels=core.summarize_channels(paths))
                    if any(core.channel_class(p) == "OTHER" for p in paths):
                        c["unsupported"].append("há canais fora de transform/pose; o UPBGE pode ignorá-los.")
                    add(c)
                for (gk, gname), idxs in sorted(groups.items()):
                    gen = _gen_name(act.name, gk, gname)
                    splits.append((gen, act, idxs))
                    ga = bpy.data.actions.get(gen)
                    # o clip aponta para a action gerada (criada em generate_splits)
                    a0, a1 = _range(act)
                    add({"id": core.clip_id(gk, ob.name, gen), "kind": gk, "owner": ob.name, "action": gen,
                         "source_action": act.name, "display": "%s: %s" % (act.name, gname),
                         "range_start": a0, "range_end": a1,
                         "channels": core.summarize_channels([act.fcurves[i].data_path for i in idxs]),
                         "unsupported": []})
            elif ad.nla_tracks:
                warns.append(("WARNING", "%s: só tem faixas NLA (sem action ativa); o playAction não toca NLA. "
                                         "Atribua a action ao objeto." % ob.name))
            if ad.drivers:
                warns.append(("WARNING", "%s: %d driver(s); não há garantia de avaliação no runtime." % (ob.name, len(ad.drivers))))
        data = ob.data
        dad = getattr(data, "animation_data", None) if data and ob.type in ('LIGHT', 'CAMERA') else None
        if dad and dad.action:
            add(_clip(ob.type, ob.name, dad.action))
        if ob.type == 'MESH' and data.shape_keys:
            kad = data.shape_keys.animation_data
            if kad and kad.action:
                c = _clip("SHAPE_KEY", ob.name, kad.action)
                if not data.shape_keys.use_relative:
                    c["unsupported"].append("o UPBGE só toca Shape Keys no modo Relative.")
                add(c)
            if kad and kad.drivers:
                warns.append(("WARNING", "%s: %d driver(s) em Shape Keys; sem garantia no runtime." % (ob.name, len(kad.drivers))))
        for slot in ob.material_slots:
            mat = slot.material
            if not mat:
                continue
            nad = mat.node_tree.animation_data if mat.use_nodes and mat.node_tree else None
            if nad and nad.action:
                add(_clip("MATERIAL", ob.name, nad.action))
            if mat.animation_data and mat.animation_data.action:
                warns.append(("WARNING", "Material '%s': animação nas propriedades do material (não nos nós) "
                                         "não é tocada pelo UPBGE." % mat.name))
    return clips, splits, warns


def scene_signature(scene):
    """Assinatura barata (sem ler keyframes) para saber se vale rescanear."""
    sig = []
    for ob in scene.objects:
        ad = ob.animation_data
        a = ad.action if ad else None
        data = ob.data
        dad = getattr(data, "animation_data", None) if data else None
        key = getattr(data, "shape_keys", None) if ob.type == 'MESH' else None
        kad = key.animation_data if key else None
        mats = tuple((m.material.node_tree.animation_data.action.name
                      if (m.material and m.material.use_nodes and m.material.node_tree
                          and m.material.node_tree.animation_data and m.material.node_tree.animation_data.action)
                      else "") for m in ob.material_slots)
        if a or (dad and dad.action) or (kad and kad.action) or any(mats):
            sig.append((ob.name, a.name if a else "", len(a.fcurves) if a else 0,
                        tuple(a.frame_range) if a else (), dad.action.name if dad and dad.action else "",
                        kad.action.name if kad and kad.action else "", mats))
    return tuple(sig)


# ------------------------------------------------- Actions geradas (split)
def _fcurve_sig(fcus):
    h = hashlib.sha1()
    for f in fcus:
        h.update(("%s|%d|%d" % (f.data_path, f.array_index, len(f.keyframe_points))).encode())
        n = len(f.keyframe_points)
        if n:
            buf = [0.0] * (n * 2)
            f.keyframe_points.foreach_get("co", buf)
            h.update(repr([round(x, 5) for x in buf]).encode())
            h.update("".join(k.interpolation for k in f.keyframe_points).encode())
    return h.hexdigest()


def _copy_fcurve(src, dst_action):
    grp = src.group.name if src.group else ""
    new = dst_action.fcurves.new(src.data_path, index=src.array_index, action_group=grp)
    new.extrapolation = src.extrapolation
    n = len(src.keyframe_points)
    new.keyframe_points.add(n)
    for attr in ("co", "handle_left", "handle_right"):
        buf = [0.0] * (n * 2)
        src.keyframe_points.foreach_get(attr, buf)
        new.keyframe_points.foreach_set(attr, buf)
    for a, b in zip(src.keyframe_points, new.keyframe_points):
        b.interpolation = a.interpolation
        b.handle_left_type = a.handle_left_type
        b.handle_right_type = a.handle_right_type
        b.easing = a.easing
    for m in src.modifiers:
        if m.type == 'CYCLES':
            nm = new.modifiers.new('CYCLES')
            nm.mode_before, nm.mode_after = m.mode_before, m.mode_after
            nm.cycles_before, nm.cycles_after = m.cycles_before, m.cycles_after
    new.update()


def generate_splits(splits):
    """Cria/atualiza as actions geradas (FN_…) a partir da action original. Retorna nomes ativos."""
    active = set()
    for gen, src, idxs in splits:
        fcus = [src.fcurves[i] for i in idxs]
        sig = _fcurve_sig(fcus)
        act = bpy.data.actions.get(gen)
        active.add(gen)
        if act is not None and act.get("fanatic_sig") == sig:
            continue
        if act is None:
            act = bpy.data.actions.new(gen)
        else:
            for f in list(act.fcurves):
                act.fcurves.remove(f)
        for f in fcus:
            _copy_fcurve(f, act)
        act.use_fake_user = True
        act["fanatic_generated"] = True
        act["fanatic_source"] = src.name
        act["fanatic_sig"] = sig
    for a in list(bpy.data.actions):
        if a.get("fanatic_generated") and a.name not in active and a.users <= 1:
            bpy.data.actions.remove(a)
    return active


# --------------------------------------------------------------- Sync
def _saved_settings(st):
    return {c.clip_id: {k: getattr(c, k) for k in _EDIT_FIELDS} for c in st.clips}


def _struct_sig(clips):
    return [(c["id"], c["channels"], c["range_start"], c["range_end"], tuple(c["unsupported"])) for c in clips]


def _current_struct(st):
    return [(c.clip_id, c.channels, c.range_start, c.range_end,
             tuple(u for u in c.unsupported.split("\n") if u)) for c in st.clips]


def _rebuild(st, merged):
    keep = st.clips[st.index].clip_id if 0 <= st.index < len(st.clips) else None
    st.clips.clear()
    for c in merged:
        it = st.clips.add()
        it.clip_id, it.owner, it.kind, it.action = c["id"], c["owner"], c["kind"], c["action"]
        it.source_action, it.display, it.channels = c["source_action"], c["display"], c["channels"]
        it.unsupported = "\n".join(c["unsupported"])
        it.range_start, it.range_end = c["range_start"], c["range_end"]
        for k in _EDIT_FIELDS:
            setattr(it, k, c[k])
    st.index = next((i for i, c in enumerate(st.clips) if c.clip_id == keep), 0)


def _clips_from_props(st):
    out = []
    for it in st.clips:
        c = {"id": it.clip_id, "owner": it.owner, "kind": it.kind, "action": it.action,
             "source_action": it.source_action, "display": it.display, "channels": it.channels,
             "unsupported": [u for u in it.unsupported.split("\n") if u],
             "range_start": it.range_start, "range_end": it.range_end}
        for k in _EDIT_FIELDS:
            c[k] = getattr(it, k)
        out.append(c)
    return out


def _put_text(name, text):
    t = bpy.data.texts.get(name) or bpy.data.texts.new(name)
    if t.as_string() != text:
        t.clear()
        t.write(text)
        return True
    return False


def _game_source():
    with open(os.path.join(os.path.dirname(__file__), "runtime_anim_game.py"), "r", encoding="utf-8") as f:
        return f.read()


def _ensure_helper(scene):
    """Objeto FN_AnimationRuntime com o Python Component. Retorna mensagem de problema ou ''."""
    ob = bpy.data.objects.get(HELPER_NAME)
    if ob is None or HELPER_NAME not in scene.objects:
        if ob is None:
            ob = bpy.data.objects.new(HELPER_NAME, None)
            ob.empty_display_type = 'PLAIN_AXES'
            ob.empty_display_size = 0.1
            ob.hide_render = True
            ob.hide_select = True
        if HELPER_NAME not in scene.objects:
            scene.collection.objects.link(ob)
    try:
        has = any(getattr(c, "name", "") == COMPONENT or getattr(c, "module", "") + "." + getattr(c, "name", "") == COMPONENT
                  for c in ob.components)
    except Exception:
        has = False
    if has:
        return ""
    try:
        with bpy.context.temp_override(object=ob, active_object=ob):
            bpy.ops.logic.python_component_register(component_name=COMPONENT)
    except Exception as exc:
        return ("Não consegui registrar o Component automaticamente (%s). Em '%s', aba Logic, "
                "adicione o Python Component '%s'." % (exc, HELPER_NAME, COMPONENT))
    return ""


def sync(scene, force=False):
    """Atualiza lista, actions geradas, manifesto, Text, arquivo e objeto auxiliar."""
    global _dirty
    st = scene.fanatic_anim
    sig = scene_signature(scene)
    structural = force or sig != _last_sig.get(scene.name)
    problems = []
    if structural:
        scanned, splits, warns = scan_scene(scene)
        generate_splits(splits)
        merged = core.merge_clips(scanned, _saved_settings(st))
        if _struct_sig(merged) != _current_struct(st) or len(merged) != len(st.clips):
            _rebuild(st, merged)
        _last_sig[scene.name] = sig
        _msgs[scene.name] = warns
    clips = core.assign_layers(_clips_from_props(st))
    msgs = list(_msgs.get(scene.name, [])) + core.validate_clips(clips)
    manifest = core.build_manifest(clips, scene.name)
    text = core.manifest_text(manifest)
    changed = _put_text(core.MANIFEST_FILE, text)
    if bpy.data.filepath:
        path = os.path.join(os.path.dirname(bpy.data.filepath), core.MANIFEST_FILE)
        try:
            old = open(path, "r", encoding="utf-8").read() if os.path.isfile(path) else None
            if old != text:
                tmp = path + ".tmp"
                with open(tmp, "w", encoding="utf-8") as f:
                    f.write(text)
                os.replace(tmp, path)
        except OSError as exc:
            msgs.append(("WARNING", "Não gravou %s: %s" % (core.MANIFEST_FILE, exc)))
    if manifest["clips"]:
        _put_text(GAME_TEXT, _game_source())
        prob = _ensure_helper(scene)
        if prob:
            msgs.append(("ERROR", prob))
    _dirty = False
    nerr = sum(1 for s, _ in msgs if s == "ERROR")
    nwarn = sum(1 for s, _ in msgs if s == "WARNING")
    _status[scene.name] = "%d clips no runtime · %d aviso(s) · %d erro(s)" % (len(manifest["clips"]), nwarn, nerr)
    _all_msgs[scene.name] = msgs
    return changed, msgs


# ---------------------------------------------------------------- Timer / handlers
def _tick():
    try:
        scene = bpy.context.scene
        if scene is None or not hasattr(scene, "fanatic_anim"):
            return TICK_SECONDS
        st = scene.fanatic_anim
        if not st.auto_sync:
            return TICK_SECONDS
        if bpy.context.mode not in ('OBJECT', 'POSE'):
            return TICK_SECONDS          # não mexe em dados durante edit/sculpt
        if bpy.app.is_job_running('RENDER') or bpy.app.is_job_running('RENDER_PREVIEW'):
            return TICK_SECONDS
        if _dirty or scene_signature(scene) != _last_sig.get(scene.name):
            sync(scene)
    except Exception as exc:  # um erro aqui nunca pode derrubar o editor
        print("[Fanatic Anim] sync falhou:", exc)
    return TICK_SECONDS


@persistent
def _on_save_pre(_dummy):
    try:
        for sc in bpy.data.scenes:
            if hasattr(sc, "fanatic_anim") and sc.fanatic_anim.auto_sync:
                sync(sc, force=True)
    except Exception as exc:
        print("[Fanatic Anim] sync no save falhou:", exc)


@persistent
def _on_load_post(_dummy):
    _last_sig.clear()
    _msgs.clear()
    _all_msgs.clear()
    _status.clear()


# ---------------------------------------------------------------- Operadores
class FANATIC_OT_anim_sync(bpy.types.Operator):
    bl_idname = "fanatic.anim_sync"
    bl_label = "Sincronizar animações"
    bl_description = "Varre a cena, atualiza a lista e grava fanatic_animations.json"

    def execute(self, context):
        _, msgs = sync(context.scene, force=True)
        self.report({'WARNING' if any(s != "INFO" for s, _ in msgs) else 'INFO'},
                    _status.get(context.scene.name, "ok"))
        return {'FINISHED'}


class FANATIC_OT_anim_edit(bpy.types.Operator):
    bl_idname = "fanatic.anim_edit"
    bl_label = "Editar animação"
    bl_description = "Seleciona o objeto do clip para você editar a action no Dope Sheet / Graph Editor"

    def execute(self, context):
        st = context.scene.fanatic_anim
        if not (0 <= st.index < len(st.clips)):
            return {'CANCELLED'}
        clip = st.clips[st.index]
        ob = context.scene.objects.get(clip.owner)
        if ob is None:
            self.report({'ERROR'}, "Objeto '%s' não está nesta cena." % clip.owner)
            return {'CANCELLED'}
        if context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        for o in context.selected_objects:
            o.select_set(False)
        ob.select_set(True)
        context.view_layer.objects.active = ob
        extra = ""
        if clip.kind == "SHAPE_KEY" and ob.data.shape_keys:
            extra = " (Shape Keys: Dope Sheet > modo Shape Key Editor)"
        elif clip.source_action != clip.action:
            extra = " (edite a action original '%s'; '%s' é gerada e se atualiza sozinha)" % (clip.source_action, clip.action)
        elif clip.kind == "MATERIAL":
            extra = " (nós do material: Dope Sheet > Action Editor com o material)"
        self.report({'INFO'}, "Objeto '%s' selecionado%s." % (ob.name, extra))
        return {'FINISHED'}


class FANATIC_OT_anim_reset(bpy.types.Operator):
    bl_idname = "fanatic.anim_reset"
    bl_label = "Restaurar padrão do clip"

    def execute(self, context):
        st = context.scene.fanatic_anim
        if not (0 <= st.index < len(st.clips)):
            return {'CANCELLED'}
        c = st.clips[st.index]
        for k, v in core.DEFAULTS.items():
            setattr(c, k, v)
        c.frame_start, c.frame_end = int(round(c.range_start)), int(round(c.range_end))
        return {'FINISHED'}


# ---------------------------------------------------------------- UI
class FANATIC_UL_anim(bpy.types.UIList):
    def draw_item(self, _context, layout, _data, item, _icon, _active, _prop, _idx=0, _flt=0):
        icon = {"OBJECT": 'OBJECT_DATA', "ARMATURE": 'ARMATURE_DATA', "SHAPE_KEY": 'SHAPEKEY_DATA',
                "MODIFIER": 'MODIFIER', "CONSTRAINT": 'CONSTRAINT', "PROPERTY": 'PROPERTIES',
                "MATERIAL": 'MATERIAL', "LIGHT": 'LIGHT', "CAMERA": 'CAMERA_DATA'}.get(item.kind, 'ACTION')
        row = layout.row(align=True)
        row.prop(item, "enabled", text="")
        row.label(text="%s — %s" % (item.owner, item.display), icon=icon)
        if item.unsupported:
            row.label(text="", icon='ERROR')


class FANATIC_PT_anim(bpy.types.Panel):
    bl_label = "Animações (Runtime)"
    bl_idname = "FANATIC_PT_anim"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"

    def draw(self, context):
        sc = context.scene
        st = sc.fanatic_anim
        lay = self.layout
        row = lay.row(align=True)
        row.prop(st, "auto_sync", toggle=True)
        row.operator("fanatic.anim_sync", text="Sincronizar", icon='FILE_REFRESH')
        lay.label(text=_status.get(sc.name, "Ainda não sincronizado — use Sincronizar"))
        lay.template_list("FANATIC_UL_anim", "", st, "clips", st, "index", rows=5)
        if 0 <= st.index < len(st.clips):
            c = st.clips[st.index]
            box = lay.box()
            box.label(text="%s · frames %d–%d" % (core.KINDS.get(c.kind, c.kind), round(c.range_start), round(c.range_end)))
            box.label(text="Canais: " + c.channels)
            col = box.column()
            col.enabled = c.enabled
            col.prop(c, "autoplay")
            col.prop(c, "mode")
            col.prop(c, "speed")
            col.prop(c, "blendin")
            col.prop(c, "use_range")
            if c.use_range:
                r = col.row(align=True)
                r.prop(c, "frame_start")
                r.prop(c, "frame_end")
            for u in [u for u in c.unsupported.split("\n") if u]:
                box.label(text=u, icon='ERROR')
            r = box.row(align=True)
            r.operator("fanatic.anim_edit", icon='GREASEPENCIL')
            r.operator("fanatic.anim_reset", text="Padrão", icon='LOOP_BACK')
        for sev, msg in _all_msgs.get(sc.name, [])[:6]:
            lay.label(text=msg[:90], icon={'ERROR': 'CANCEL', 'WARNING': 'ERROR'}.get(sev, 'INFO'))


classes = (FanaticAnimClip, FanaticAnimSettings, FANATIC_OT_anim_sync, FANATIC_OT_anim_edit,
           FANATIC_OT_anim_reset, FANATIC_UL_anim, FANATIC_PT_anim)


def register():
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.Scene.fanatic_anim = PointerProperty(type=FanaticAnimSettings)
    if _on_save_pre not in bpy.app.handlers.save_pre:
        bpy.app.handlers.save_pre.append(_on_save_pre)
    if _on_load_post not in bpy.app.handlers.load_post:
        bpy.app.handlers.load_post.append(_on_load_post)
    if not bpy.app.timers.is_registered(_tick):
        bpy.app.timers.register(_tick, first_interval=TICK_SECONDS, persistent=True)


def unregister():
    if bpy.app.timers.is_registered(_tick):
        bpy.app.timers.unregister(_tick)
    for lst, fn in ((bpy.app.handlers.save_pre, _on_save_pre), (bpy.app.handlers.load_post, _on_load_post)):
        if fn in lst:
            lst.remove(fn)
    del bpy.types.Scene.fanatic_anim
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
