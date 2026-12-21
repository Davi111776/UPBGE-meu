# SPDX-License-Identifier: GPL-2.0-or-later
"""Asset Manager, Texture Optimizer e One-Click Bake no editor (Módulo 6)."""

import json
import os

import bpy
from bpy.props import (BoolProperty, CollectionProperty, EnumProperty, IntProperty,
                       PointerProperty, StringProperty)

from . import asset_pipeline as ap
from . import material_bake as mb
from . import model_thumbs as mt

REPORT_ASSETS = "Fanatic Assets Report"
REPORT_TEX = "Fanatic Texture Report"
REPORT_BAKE = "Fanatic Bake Report"
TYPE_ICON = {"Model": 'MESH_DATA', "Texture": 'IMAGE_DATA', "Audio": 'SOUND', "Script": 'TEXT',
             "Scene": 'SCENE_DATA', "Other": 'FILE'}
_pcoll = None
_thumb_png = {}   # caminho relativo do modelo -> PNG da miniatura (só o que já existe em disco)


# ---------------------------------------------------------------- Dados
class FanaticAssetItem(bpy.types.PropertyGroup):
    name: StringProperty()
    path: StringProperty()
    asset_type: StringProperty()
    size: IntProperty()
    used: BoolProperty(default=True)
    missing: BoolProperty()
    duplicate_of: StringProperty()


def _type_items(_s, _c):
    return [('ALL', "Todos", ""), ('Model', "Modelos", ""), ('Texture', "Texturas", ""),
            ('Audio', "Áudio", ""), ('Script', "Scripts", ""), ('Other', "Outros", "")]


class FanaticAssetSettings(bpy.types.PropertyGroup):
    items: CollectionProperty(type=FanaticAssetItem)
    index: IntProperty()
    search: StringProperty(name="Buscar", description="Texto no caminho/nome (inclui a pasta = categoria)")
    type_filter: EnumProperty(name="Tipo", items=_type_items)
    only_unused: BoolProperty(name="Só não usados", default=False)

    tex_profile: EnumProperty(name="Perfil", default='BALANCED', items=[
        ('PERFORMANCE', "Desempenho", "512 (cor/normal), 256 (demais)"),
        ('BALANCED', "Equilibrado", "1K (cor/normal), 512 (demais)"),
        ('QUALITY', "Qualidade", "até 2K")])
    tex_platform: EnumProperty(name="Plataforma", default='DESKTOP', items=[
        ('DESKTOP', "Desktop (BC)", "BC1/BC3/BC4/BC5/BC7"),
        ('ANDROID', "Android (ASTC/ETC2)", "ASTC / ETC2 / EAC")])
    tex_target: EnumProperty(name="Resolução", default='AUTO', items=[
        ('AUTO', "Pelo perfil", ""), ('256', "256", ""), ('512', "512", ""), ('1024', "1K", ""), ('2048', "2K", "")])
    tex_scope: EnumProperty(name="Escopo", default='ALL', items=[
        ('ALL', "Todas as texturas", ""), ('SELECTED', "Dos objetos selecionados", "")])

    bake_resolution: EnumProperty(name="Resolução", default='1024', items=[
        ('256', "256", ""), ('512', "512", ""), ('1024', "1K", ""), ('2048', "2K", "")])
    bake_scope: EnumProperty(name="Escopo", default='SELECTED', items=[
        ('SELECTED', "Objetos selecionados", ""), ('SCENE', "Cena toda", "")])
    bake_ao: BoolProperty(name="Incluir AO", description="Assar Ambient Occlusion (multiplica a cor base)", default=False)
    bake_samples: IntProperty(name="Amostras", default=16, min=1, max=256)
    bake_force_unwrap: BoolProperty(name="Forçar novo UV", default=False,
                                    description="Cria um UV novo (smart project) mesmo que o objeto já tenha")


# ------------------------------------------------------------ Utilidades
def _root():
    return os.path.dirname(bpy.data.filepath) if bpy.data.filepath else ""


def _write_text(name, text):
    t = bpy.data.texts.get(name) or bpy.data.texts.new(name)
    t.clear()
    t.write(text)
    return t


def collect_refs():
    """Arquivos externos referenciados pelo .blend: {dono: [caminhos absolutos]}."""
    refs = {}
    for img in bpy.data.images:
        if img.source in {'FILE', 'SEQUENCE', 'MOVIE'} and img.filepath and not img.packed_file:
            refs["Imagem " + img.name] = [os.path.normpath(bpy.path.abspath(img.filepath, library=img.library))]
    for snd in bpy.data.sounds:
        if snd.filepath and not snd.packed_file:
            refs["Som " + snd.name] = [os.path.normpath(bpy.path.abspath(snd.filepath))]
    for clip in bpy.data.movieclips:
        if clip.filepath:
            refs["Clipe " + clip.name] = [os.path.normpath(bpy.path.abspath(clip.filepath))]
    for lib in bpy.data.libraries:
        refs["Biblioteca " + lib.name] = [os.path.normpath(bpy.path.abspath(lib.filepath))]
    return refs


def _objects(context, scope):
    return list(context.selected_objects) if scope == 'SELECTED' else list(context.scene.objects)


def _images_of_objects(objs):
    out = set()
    for o in objs:
        for s in getattr(o, "material_slots", []):
            m = s.material
            if m and m.use_nodes:
                for n in m.node_tree.nodes:
                    if n.type == 'TEX_IMAGE' and n.image:
                        out.add(n.image)
    return out


# ------------------------------------------------------------- Operadores
class FANATIC_OT_scan_assets(bpy.types.Operator):
    bl_idname = "fanatic.scan_assets"
    bl_label = "Escanear e validar assets"
    bl_description = ("Lista os arquivos da pasta do projeto, encontra duplicados, arquivos ausentes "
                      "e assets não usados, e grava fanatic_assets.manifest ao lado do .blend")

    def execute(self, context):
        root = _root()
        if not root:
            self.report({'ERROR'}, "Salve o .blend primeiro: a pasta do projeto é a do arquivo.")
            return {'CANCELLED'}
        st = context.scene.fanatic_assets
        assets = ap.scan_assets(root)
        refs = collect_refs()
        res = ap.analyze_references(assets, refs, root)
        dups = ap.find_duplicates(assets)
        dup_of = {d: g[0] for g in dups for d in g[1:]}
        st.items.clear()
        for a in assets:
            it = st.items.add()
            it.name, it.path, it.asset_type, it.size = os.path.basename(a["path"]), a["path"], a["type"], min(a["size"], 2**31 - 1)
            it.used = a["id"] in res["used"] or a["type"] == "Scene" or a["path"] == os.path.basename(bpy.data.filepath)
            it.duplicate_of = dup_of.get(a["id"], "")
        issues = []
        for owner, p in res["missing"]:
            issues.append(("ERROR", "Arquivo ausente: %s (usado por %s)" % (p, owner)))
        for g in dups:
            issues.append(("WARNING", "Duplicados: %s (mantenha '%s')" % (", ".join(g[1:]), g[0])))
        n_unused = sum(1 for i in st.items if not i.used and i.asset_type in ("Texture", "Model", "Audio"))
        if n_unused:
            issues.append(("INFO", "%d assets (texturas/modelos/áudio) não são usados por este .blend." % n_unused))
        try:
            with open(os.path.join(root, "fanatic_assets.manifest"), "w", encoding="utf-8") as f:
                f.write(ap.manifest_text(assets))
        except OSError as exc:
            issues.append(("WARNING", "Não gravou o manifesto: %s" % exc))
        _thumb_png.clear()
        t_made, t_failed, t_left = _generate_thumbs(root, st.items, 6.0)
        if t_left:
            issues.append(("INFO", "%d modelos ainda sem miniatura: use 'Gerar miniaturas'." % t_left))
        _write_text(REPORT_ASSETS, ap.format_report("Relatório de assets", issues=issues or [("INFO", "Nenhum problema encontrado.")]))
        errs = sum(1 for s, _ in issues if s == "ERROR")
        self.report({'WARNING' if errs else 'INFO'},
                    "%d assets; %d ausentes, %d grupos duplicados. Relatório: texto '%s'."
                    % (len(assets), len(res["missing"]), len(dups), REPORT_ASSETS))
        return {'FINISHED'}


def _has_alpha(img, arr):
    return img.channels == 4 and img.alpha_mode != 'NONE' and float(arr[..., 3].min()) < 0.999


class FANATIC_OT_optimize_textures(bpy.types.Operator):
    bl_idname = "fanatic.optimize_textures"
    bl_label = "Otimizar texturas"
    bl_description = ("Gera versões menores em fanatic_optimized/ (originais intactos) e planeja o formato "
                      "de GPU. NÃO comprime para BC/ASTC/ETC2 ainda")

    def execute(self, context):
        import numpy as np
        root = _root()
        if not root:
            self.report({'ERROR'}, "Salve o .blend primeiro (as cópias vão para a pasta do projeto).")
            return {'CANCELLED'}
        st = context.scene.fanatic_assets
        target = 0 if st.tex_target == 'AUTO' else int(st.tex_target)
        imgs = (_images_of_objects(context.selected_objects) if st.tex_scope == 'SELECTED'
                else {i for i in bpy.data.images if i.type == 'IMAGE'})
        out_dir = os.path.join(root, "fanatic_optimized", "%s_%s_%s" % (st.tex_profile.lower(), st.tex_platform.lower(), st.tex_target.lower()))
        converted, kept, issues, mapping = [], [], [], {}
        for img in sorted(imgs, key=lambda i: i.name):
            w, h = img.size
            if w == 0 or h == 0:
                kept.append((img.name, "sem dados de pixel (não carregada?)"))
                continue
            if img.is_float:
                kept.append((img.name, "imagem HDR/float: não otimizada"))
                continue
            arr = np.empty(w * h * 4, dtype=np.float32)
            img.pixels.foreach_get(arr)
            arr = arr.reshape(h, w, 4)
            alpha = _has_alpha(img, arr)
            plan = ap.plan_texture(img.name, w, h, alpha, st.tex_profile, st.tex_platform, target)
            detail = "%s %s, %dx%d%s" % (plan["role"], plan["format"], plan["new_w"], plan["new_h"], " (reduzida)" if plan["resized"] else "")
            if not plan["resized"]:
                kept.append((img.name, "já dentro do limite (%dx%d); formato GPU planejado: %s, ~%.2f MB"
                             % (w, h, plan["format"], plan["bytes_after"] / 1048576)))
                mapping[img.name] = {"size": [w, h], "format": plan["format"], "file": None}
                continue
            try:
                small = ap.downscale_rgba(arr, plan["new_w"], plan["new_h"], plan["role"])
                os.makedirs(out_dir, exist_ok=True)
                dst = os.path.join(out_dir, bpy.path.clean_name(os.path.splitext(img.name)[0]) + ".png")
                n = bpy.data.images.new("fanatic_tmp_opt", plan["new_w"], plan["new_h"], alpha=True)
                try:
                    n.colorspace_settings.name = img.colorspace_settings.name
                    n.pixels.foreach_set(small.ravel())
                    n.filepath_raw = dst
                    n.file_format = 'PNG'
                    n.save()
                finally:
                    bpy.data.images.remove(n)
                converted.append((img.name, os.path.relpath(dst, root).replace(os.sep, "/"),
                                  plan["bytes_before"], plan["bytes_after"], detail))
                mapping[img.name] = {"size": [plan["new_w"], plan["new_h"]], "format": plan["format"],
                                     "file": os.path.relpath(dst, root).replace(os.sep, "/")}
            except Exception as exc:
                issues.append(("ERROR", "%s: %s" % (img.name, exc)))
        if mapping:
            os.makedirs(out_dir, exist_ok=True)
            with open(os.path.join(out_dir, "optimization.json"), "w", encoding="utf-8") as f:
                json.dump({"profile": st.tex_profile, "platform": st.tex_platform, "target": st.tex_target,
                           "images": mapping}, f, indent=2, ensure_ascii=False)
        issues.append(("INFO", "Mipmaps são gerados pelo runtime/GPU. Compressão BC/ASTC/ETC2: apenas planejada."))
        _write_text(REPORT_TEX, ap.format_report("Relatório do Texture Optimizer", converted, kept, issues))
        self.report({'INFO'}, "%d convertidas, %d mantidas. Relatório: texto '%s'." % (len(converted), len(kept), REPORT_TEX))
        return {'FINISHED'}


class FANATIC_OT_bake_materials(bpy.types.Operator):
    bl_idname = "fanatic.bake_materials"
    bl_label = "Assar materiais (One-Click)"
    bl_description = ("Assa os materiais procedurais elegíveis e troca o material ativo pela versão com texturas. "
                      "O original fica salvo no .blend e pode ser restaurado")
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        st = context.scene.fanatic_assets
        objs = [o for o in _objects(context, st.bake_scope) if o.type == 'MESH']
        if not objs:
            self.report({'ERROR'}, "Nenhum objeto de malha no escopo escolhido.")
            return {'CANCELLED'}
        if context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        try:
            res = mb.bake_objects(context, objs, int(st.bake_resolution), st.bake_ao, st.bake_samples, st.bake_force_unwrap)
        except Exception as exc:
            self.report({'ERROR'}, "Bake falhou: %s" % exc)
            return {'CANCELLED'}
        conv = [(i["material"] + " @ " + i["object"], i.get("baked", ""), 0, 0, i["detail"]) for i in res["items"] if i["status"] == "baked"]
        kept = [(i["material"] + " @ " + i["object"], i["detail"]) for i in res["items"] if i["status"] != "baked"]
        _write_text(REPORT_BAKE, ap.format_report("Relatório do One-Click Bake", conv, kept, [tuple(x) for x in res["issues"]]
                    + [("INFO", "Shaders dependentes de câmera, posição, tempo ou geometria não são reproduzidos com fidelidade perfeita.")]))
        n = sum(1 for i in res["items"] if i["status"] == "baked")
        self.report({'INFO'}, "%d material(is) assado(s). Relatório: texto '%s'. Use 'Restaurar' para voltar ao original." % (n, REPORT_BAKE))
        return {'FINISHED'}


class FANATIC_OT_restore_materials(bpy.types.Operator):
    bl_idname = "fanatic.restore_materials"
    bl_label = "Restaurar materiais originais"
    bl_description = "Devolve aos slots os materiais originais (preservados dentro do .blend)"
    bl_options = {'REGISTER', 'UNDO'}

    delete_baked: BoolProperty(name="Apagar versões baked", default=False)

    def execute(self, context):
        st = context.scene.fanatic_assets
        objs = _objects(context, st.bake_scope)
        done = mb.restore_originals(objs, self.delete_baked)
        self.report({'INFO'}, "%d material(is) restaurado(s)." % len(done))
        return {'FINISHED'}



def _model_icon(rel):
    """Ícone da miniatura JÁ gerada (nunca gera dentro do draw). 0 = sem miniatura."""
    root = _root()
    if not root or os.path.splitext(rel)[1].lower() not in mt.SUPPORTED:
        return 0
    png = _thumb_png.get(rel)
    if png is None:
        try:
            cand = mt.thumb_path(root, rel, os.path.join(root, rel))
        except OSError:
            return 0
        png = cand if os.path.isfile(cand) else ""
        if png:
            _thumb_png[rel] = png
    return _preview_icon(png) if png else 0


def _generate_thumbs(root, items, budget_s):
    """Gera miniaturas dos modelos que ainda não têm, dentro de um orçamento de tempo."""
    import time
    t0, made, failed, left = time.time(), 0, [], 0
    for it in items:
        if it.asset_type != "Model" or os.path.splitext(it.path)[1].lower() not in mt.SUPPORTED:
            continue
        if _model_icon(it.path):
            continue
        if time.time() - t0 > budget_s:
            left += 1
            continue
        png, msg = mt.ensure_thumb(root, it.path)
        if png:
            _thumb_png[it.path] = png
            made += 1
        else:
            failed.append((it.path, msg))
    return made, failed, left


class FANATIC_OT_model_thumbs(bpy.types.Operator):
    bl_idname = "fanatic.model_thumbs"
    bl_label = "Gerar miniaturas dos modelos"
    bl_description = ("Gera miniaturas (.obj .stl .ply .gltf .glb) em fanatic_thumbs/, sem usar render do "
                      "Blender. Outros formatos ficam com ícone")

    def execute(self, context):
        root = _root()
        if not root:
            self.report({'ERROR'}, "Salve o .blend primeiro.")
            return {'CANCELLED'}
        made, failed, left = _generate_thumbs(root, context.scene.fanatic_assets.items, 25.0)
        msg = "%d miniaturas geradas" % made
        if left:
            msg += "; %d faltam (rode de novo)" % left
        if failed:
            msg += "; %d sem miniatura (veja o console)" % len(failed)
            for p, m in failed:
                print("[Fanatic] miniatura de %s: %s" % (p, m))
        self.report({'INFO'}, msg)
        return {'FINISHED'}


# ------------------------------------------------------------------- UI
class FANATIC_UL_assets(bpy.types.UIList):
    def draw_item(self, _context, layout, _data, item, _icon, _active, _prop, _idx=0, _flt=0):
        row = layout.row(align=True)
        ico = _model_icon(item.path) if item.asset_type == "Model" else 0
        if ico:
            row.label(text=item.path, icon_value=ico)
        else:
            row.label(text=item.path, icon=TYPE_ICON.get(item.asset_type, 'FILE'))
        if item.duplicate_of:
            row.label(text="", icon='DUPLICATE')
        if not item.used and item.asset_type in ("Texture", "Model", "Audio"):
            row.label(text="", icon='GHOST_DISABLED')

    def filter_items(self, context, data, propname):
        st = context.scene.fanatic_assets
        items = getattr(data, propname)
        flags = [self.bitflag_filter_item] * len(items)
        q = st.search.lower()
        for i, it in enumerate(items):
            ok = (not q or q in it.path.lower()) and (st.type_filter == 'ALL' or it.asset_type == st.type_filter) \
                and (not st.only_unused or not it.used)
            if not ok:
                flags[i] = 0
        return flags, []


def _preview_icon(path):
    global _pcoll
    if _pcoll is None:
        return 0
    key = path
    if key not in _pcoll:
        try:
            if os.path.getsize(path) > 32 * 1024 * 1024:
                return 0
            _pcoll.load(key, path, 'IMAGE')
        except Exception:
            return 0
    return _pcoll[key].icon_id


class FANATIC_PT_assets(bpy.types.Panel):
    bl_label = "Assets"
    bl_idname = "FANATIC_PT_assets"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"

    def draw(self, context):
        st = context.scene.fanatic_assets
        lay = self.layout
        lay.operator("fanatic.scan_assets", icon='FILE_REFRESH')
        row = lay.row(align=True)
        row.prop(st, "search", text="", icon='VIEWZOOM')
        row.prop(st, "type_filter", text="")
        lay.prop(st, "only_unused")
        lay.template_list("FANATIC_UL_assets", "", st, "items", st, "index", rows=6)
        if 0 <= st.index < len(st.items):
            it = st.items[st.index]
            box = lay.box()
            box.label(text="%s — %.1f KB" % (it.asset_type, it.size / 1024.0))
            if it.duplicate_of:
                box.label(text="Duplicado de: " + it.duplicate_of, icon='DUPLICATE')
            if not it.used:
                box.label(text="Não usado por este .blend", icon='GHOST_DISABLED')
            if it.asset_type == "Texture":
                ico = _preview_icon(os.path.join(_root(), it.path))
                if ico:
                    box.template_icon(icon_value=ico, scale=6)
            elif it.asset_type == "Model":
                ico = _model_icon(it.path)
                if ico:
                    box.template_icon(icon_value=ico, scale=6)
                elif os.path.splitext(it.path)[1].lower() in mt.SUPPORTED:
                    box.operator("fanatic.model_thumbs", icon='IMAGE_DATA')
                else:
                    box.label(text="Sem miniatura para este formato", icon='INFO')
        lay.label(text="Relatório: editor de texto '%s'" % REPORT_ASSETS)


class FANATIC_PT_textures(bpy.types.Panel):
    bl_label = "Texture Optimizer"
    bl_idname = "FANATIC_PT_textures"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"
    bl_parent_id = "FANATIC_PT_assets"
    bl_options = {'DEFAULT_CLOSED'}

    def draw(self, context):
        st = context.scene.fanatic_assets
        col = self.layout.column(align=True)
        for p in ("tex_profile", "tex_platform", "tex_target", "tex_scope"):
            col.prop(st, p)
        self.layout.operator("fanatic.optimize_textures", icon='TEXTURE')
        self.layout.label(text="Originais preservados (fanatic_optimized/)")


class FANATIC_PT_bake(bpy.types.Panel):
    bl_label = "One-Click Bake"
    bl_idname = "FANATIC_PT_bake"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Fanatic"

    def draw(self, context):
        st = context.scene.fanatic_assets
        col = self.layout.column(align=True)
        for p in ("bake_resolution", "bake_scope", "bake_samples", "bake_ao", "bake_force_unwrap"):
            col.prop(st, p)
        self.layout.operator("fanatic.bake_materials", icon='RENDER_STILL')
        self.layout.operator("fanatic.restore_materials", icon='LOOP_BACK')
        mat = context.object.active_material if context.object else None
        if mat:
            self.layout.template_preview(mat)


classes = (FanaticAssetItem, FanaticAssetSettings, FANATIC_OT_scan_assets, FANATIC_OT_model_thumbs, FANATIC_OT_optimize_textures,
           FANATIC_OT_bake_materials, FANATIC_OT_restore_materials, FANATIC_UL_assets,
           FANATIC_PT_assets, FANATIC_PT_textures, FANATIC_PT_bake)


def register():
    global _pcoll
    import bpy.utils.previews
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.Scene.fanatic_assets = PointerProperty(type=FanaticAssetSettings)
    _pcoll = bpy.utils.previews.new()


def unregister():
    global _pcoll
    import bpy.utils.previews
    if _pcoll:
        bpy.utils.previews.remove(_pcoll)
        _pcoll = None
    del bpy.types.Scene.fanatic_assets
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
