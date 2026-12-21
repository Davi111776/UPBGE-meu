"""bpy falso, só para testar o fluxo de registro do addon fora do Blender.
NÃO substitui um teste dentro do UPBGE/Blender real."""
import sys
import types


def install():
    bpy = types.ModuleType("bpy")
    bpy.registered = []

    class _Base:
        pass

    t = types.SimpleNamespace(
        PropertyGroup=type("PropertyGroup", (_Base,), {}),
        Operator=type("Operator", (_Base,), {}),
        Panel=type("Panel", (_Base,), {}),
        Menu=type("Menu", (_Base,), {}),
        UIList=type("UIList", (_Base,), {}),
        Object=type("Object", (_Base,), {}),
        Scene=type("Scene", (_Base,), {}),
        VIEW3D_MT_editor_menus=types.SimpleNamespace(
            _items=[], append=lambda f: bpy.types.VIEW3D_MT_editor_menus._items.append(f),
            remove=lambda f: bpy.types.VIEW3D_MT_editor_menus._items.remove(f)),
    )
    bpy.types = t
    props = types.ModuleType("bpy.props")
    for n in ("BoolProperty", "CollectionProperty", "EnumProperty", "FloatProperty",
              "IntProperty", "PointerProperty", "StringProperty"):
        setattr(props, n, lambda *a, _n=n, **k: (_n, a, k))
    bpy.props = props

    def reg(c):
        bpy.registered.append(c)

    def unreg(c):
        bpy.registered.remove(c)

    utils = types.ModuleType("bpy.utils")
    utils.__path__ = []
    utils.register_class = reg
    utils.unregister_class = unreg
    previews = types.ModuleType("bpy.utils.previews")
    class _PreviewCollection(dict):
        pass
    previews.new = lambda: _PreviewCollection()
    previews.remove = lambda collection: collection.clear()
    utils.previews = previews
    bpy.utils = utils
    sys.modules["bpy.utils"] = utils
    sys.modules["bpy.utils.previews"] = previews

    class KMI:
        pass

    class KM:
        def __init__(self):
            self.items = []
            self.keymap_items = types.SimpleNamespace(
                new=lambda *a, **k: (self.items.append(a), a)[1],
                remove=lambda kmi: self.items.remove(kmi))

    km = KM()
    kc = types.SimpleNamespace(keymaps=types.SimpleNamespace(new=lambda **k: km))
    bpy.context = types.SimpleNamespace(
        window_manager=types.SimpleNamespace(keyconfigs=types.SimpleNamespace(addon=kc)))
    bpy.data = types.SimpleNamespace(filepath="")
    bpy.path = types.SimpleNamespace(display_name_from_filepath=lambda p: "x")
    # Subconjunto de bpy.app usado durante importação/registro dos Add-ons.
    app = types.ModuleType("bpy.app")
    handlers = types.ModuleType("bpy.app.handlers")
    handlers.persistent = lambda fn: fn
    handlers.save_pre = []
    handlers.load_post = []
    timers = types.SimpleNamespace(is_registered=lambda fn: False,
                                   register=lambda fn, **kw: None,
                                   unregister=lambda fn: None)
    app.handlers = handlers
    app.timers = timers
    app.is_job_running = lambda name: False
    bpy.app = app
    sys.modules["bpy.app"] = app
    sys.modules["bpy.app.handlers"] = handlers
    bpy._km = km
    sys.modules["bpy"] = bpy
    sys.modules["bpy.props"] = props
    return bpy
