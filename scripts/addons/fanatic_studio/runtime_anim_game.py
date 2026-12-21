# SPDX-License-Identifier: GPL-2.0-or-later
# Fanatic Studio — animações no runtime (Módulo 7). Este arquivo é copiado pelo addon para o
# Text "fanatic_anim.py" do .blend e usado como Python Component do objeto FN_AnimationRuntime.
# Não edite o Text dentro do .blend: o addon o regrava. Edite este arquivo no addon.
#
# API (de qualquer script do jogo):
#   from bge import logic
#   a = logic.fanatic_anim
#   a.play("Porta")                 # toca um clip pelo nome (ou id)
#   a.play("Porta", obj)            # no objeto dado (ex.: um objeto criado com addObject)
#   a.stop("Porta"); a.set_speed("Porta", 2.0); a.is_playing("Porta")
#   a.play_object(obj)              # toca os clips marcados "autoplay" daquele objeto

import json
from collections import OrderedDict

import bge

TEXT_NAME = "fanatic_animations.json"
FILE_NAME = "//fanatic_animations.json"


def _mode(name):
    return {"PLAY": bge.logic.KX_ACTION_MODE_PLAY, "LOOP": bge.logic.KX_ACTION_MODE_LOOP,
            "PING_PONG": bge.logic.KX_ACTION_MODE_PING_PONG}.get(name, bge.logic.KX_ACTION_MODE_LOOP)


def load_manifest():
    """Text do .blend primeiro (vale também com o .blend não salvo); depois o arquivo."""
    try:
        import bpy
        t = bpy.data.texts.get(TEXT_NAME)
        if t is not None:
            return json.loads(t.as_string())
    except Exception:
        pass
    try:
        with open(bge.logic.expandPath(FILE_NAME), "r", encoding="utf-8") as f:
            return json.load(f)
    except Exception as exc:
        print("[Fanatic Anim] sem manifesto de animações:", exc)
        return {"schema": 1, "clips": []}


class AnimationManager:
    def __init__(self, scene, manifest):
        self.scene = scene
        self.clips = list(manifest.get("clips", []))
        self.speed_override = {}

    # -- busca
    def _find(self, key):
        for c in self.clips:
            if c["id"] == key:
                return c
        for c in self.clips:
            if c["name"] == key or c["action"] == key:
                return c
        return None

    def _object(self, name):
        try:
            return self.scene.objects[name]
        except (KeyError, ValueError):
            pass
        try:
            return self.scene.objectsInactive[name]
        except (KeyError, ValueError):
            return None

    # -- controle
    def play(self, key, obj=None, speed=None):
        c = self._find(key)
        if c is None:
            print("[Fanatic Anim] clip não encontrado:", key)
            return False
        obj = obj or self._object(c["object"])
        if obj is None:
            return False
        spd = speed if speed is not None else self.speed_override.get(c["id"], c["speed"])
        obj.playAction(c["action"], c["start"], c["end"], c["layer"], c.get("priority", 0), c["blendin"],
                       _mode(c["mode"]), 0.0, 0, spd)
        return True

    def stop(self, key, obj=None):
        c = self._find(key)
        obj = obj or (c and self._object(c["object"]))
        if c is None or obj is None:
            return False
        obj.stopAction(c["layer"])
        return True

    def is_playing(self, key, obj=None):
        c = self._find(key)
        obj = obj or (c and self._object(c["object"]))
        return bool(c and obj and obj.isPlayingAction(c["layer"]))

    def set_speed(self, key, speed, obj=None):
        """Troca a velocidade continuando do frame atual."""
        c = self._find(key)
        obj = obj or (c and self._object(c["object"]))
        if c is None or obj is None:
            return False
        self.speed_override[c["id"]] = float(speed)
        if obj.isPlayingAction(c["layer"]):
            frame = obj.getActionFrame(c["layer"])
            obj.playAction(c["action"], frame, c["end"], c["layer"], c.get("priority", 0), 0.0,
                           _mode(c["mode"]), 0.0, 0, float(speed))
        return True

    def play_object(self, obj):
        n = 0
        for c in self.clips:
            if c["object"] == obj.name and c["autoplay"]:
                n += int(self.play(c["id"], obj))
        return n

    def autoplay_all(self):
        n = 0
        for c in self.clips:
            if c["autoplay"]:
                n += int(self.play(c["id"]))
        return n


class AnimRuntime(bge.types.KX_PythonComponent):
    """Component do objeto FN_AnimationRuntime: lê o manifesto e toca os clips 'autoplay'."""

    args = OrderedDict([("Autoplay", True)])

    def start(self, args):
        mgr = AnimationManager(self.object.scene, load_manifest())
        bge.logic.fanatic_anim = mgr
        if args.get("Autoplay", True):
            n = mgr.autoplay_all()
            print("[Fanatic Anim] %d/%d clips tocando" % (n, len(mgr.clips)))

    def update(self):
        pass
