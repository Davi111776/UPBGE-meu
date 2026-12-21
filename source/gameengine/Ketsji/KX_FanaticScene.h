/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Liga o Fanatic Runtime aos objetos da cena por Game Properties:
 * jogador, triggers, troca de cena, sons, checkpoints e save/load.
 */

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "FRT_Runtime.h"
#include "FS_Glue.h"
#include "FUI_UI.h"
#include "KX_FanaticGraphics.h"
#include "KX_FanaticPhysics.h"

class KX_Scene;
class KX_GameObject;

class KX_FanaticSceneLink {
 public:
  /** Criar depois da UIRuntimeGlue. */
  KX_FanaticSceneLink(fanatic::runtime::Runtime &rt, fanatic::ui::UIManager &ui);

  /** Antes do Runtime::tick. */
  void begin_frame(KX_Scene *scene);
  const std::vector<fanatic::runtime::Actor> &actors() const { return actors_; }
  /** Depois do Runtime::tick. */
  void end_frame(float dt);

 private:
  void bind_scene();
  void add_trigger(KX_GameObject *obj);
  void add_sound(KX_GameObject *obj, std::set<std::string> &autoplay);
  void capture();
  void restore();
  KX_GameObject *find(const std::string &name) const;
  KX_GameObject *player() const;

  fanatic::runtime::Runtime &rt_;
  std::unique_ptr<fanatic::save::GameSystems> game_;
  KX_Scene *scene_ = nullptr;
  KX_FanaticPhysics physics_;
  KX_FanaticGraphics graphics_;
  std::vector<fanatic::runtime::Actor> actors_;
  std::vector<std::string> triggers_;
  std::set<std::string> registered_triggers_;
  /* Portais só armam depois que o jogador esteve fora deles (evita ir e voltar). */
  std::map<std::string, bool> armed_;
  std::map<std::string, int> music_;
  fanatic::save::Value world_ = fanatic::save::Value::object();
  fanatic::save::Value stats_ = fanatic::save::Value::object();
  fanatic::save::Value load_player_;
  std::string spawn_;
  bool need_bind_ = false, area_changed_ = false, loaded_ = false;
};
