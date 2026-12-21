/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Fanatic Runtime: junta câmeras, cenas, triggers, input, áudio e cutscenes com
 * um barramento de eventos. É a camada que o jogo exportado carrega; não inclui
 * nada do editor (ver docs/ARCHITECTURE.md, seção 4).
 */

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "FRT_Audio.h"
#include "FRT_Camera.h"
#include "FRT_Cutscene.h"
#include "FRT_Input.h"
#include "FRT_Scene.h"

namespace fanatic::runtime {

enum class RuntimeState : unsigned char { Stopped, Running, Paused };

class Runtime : public CutsceneHost {
 public:
  Runtime();

  CameraManager cameras;
  SceneManager scenes;
  TriggerSystem triggers;
  InputManager input;
  AudioSystem audio;
  CutsceneSystem cutscenes;

  /** Inicia o jogo. Falha (com aviso) se não houver Game Camera válida. */
  bool start(std::string *warning = nullptr);
  void stop();
  void pause();
  void resume();
  RuntimeState state() const { return state_; }

  /** Nomes das ações usadas pelo runtime (definidas em `Runtime()`). */
  static constexpr const char *kActionPause = "Pause";
  static constexpr const char *kActionSkip = "SkipCutscene";

  /**
   * Um quadro. `actors` = posições para triggers (jogador etc.); `listener` = ouvinte de áudio.
   * Em Pause só o input e a UI (loading) avançam.
   */
  void tick(float dt, const std::vector<Actor> &actors, const Listener &listener);

  /* Barramento de eventos (string → handlers). Emissões durante um handler vão para a fila. */
  using Handler = std::function<void(const std::string &event, const Vec3 *pos)>;
  int subscribe(const std::string &event, Handler h);
  void unsubscribe(int token);
  void emit(const std::string &event, const Vec3 *pos = nullptr);

  bool player_control() const { return player_control_; }
  std::function<void(const SpawnPoint &)> on_spawn; /* o jogo move o jogador */
  std::function<void(bool)> on_player_control;

  /* CutsceneHost */
  void cs_camera_cut(const std::string &cam) override;
  void cs_camera_blend(const std::string &cam, float dur, Ease e) override;
  void cs_camera_anim(const std::string &cam, const CameraAnimation &a) override;
  void cs_sound(const std::string &sound, const Vec3 *pos) override;
  void cs_event(const std::string &name) override;
  void cs_player_control(bool enabled) override;
  std::string cs_active_camera() override { return cameras.game_camera_name(); }

 private:
  void handle_trigger(const TriggerDesc &d, const TriggerContext &c);
  void flush_events();

  struct Sub {
    int token;
    std::string event;
    Handler h;
  };
  struct Pending {
    std::string event;
    Vec3 pos;
    bool has_pos;
  };
  std::vector<Sub> subs_;
  std::vector<Pending> queue_;
  bool dispatching_ = false;
  int next_token_ = 1;
  RuntimeState state_ = RuntimeState::Stopped;
  bool player_control_ = true;
};

}  // namespace fanatic::runtime
