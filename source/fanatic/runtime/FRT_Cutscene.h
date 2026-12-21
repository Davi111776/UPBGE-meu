/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Cutscenes de primeira versão: linha do tempo de "ações" (corte/transição de
 * câmera, animação de câmera, som, evento, bloqueio de controle). Sem editor
 * cinematográfico (fora de escopo desta versão). Quem executa cada ação é o
 * `Runtime` (ou qualquer `CutsceneHost`).
 */

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "FRT_Camera.h"

namespace fanatic::runtime {

enum class CutsceneAction : unsigned char { CameraCut, CameraBlend, CameraAnim, Sound, Event };

struct CutsceneKey {
  float time = 0.0f;
  CutsceneAction action = CutsceneAction::Event;
  std::string target;  /* câmera / som / nome do evento */
  float duration = 0.0f; /* CameraBlend: duração da transição */
  Ease ease = Ease::SmoothStep;
  CameraAnimation anim; /* CameraAnim */
  Vec3 position;        /* Sound 3D */
  bool has_position = false;
};

struct CutsceneDesc {
  std::string name;
  float duration = 0.0f;
  bool skippable = true;
  bool lock_player = true;
  std::string end_camera; /* "" = volta à câmera que estava ativa no início */
  std::vector<CutsceneKey> keys;
};

class CutsceneHost {
 public:
  virtual ~CutsceneHost() = default;
  virtual void cs_camera_cut(const std::string &cam) = 0;
  virtual void cs_camera_blend(const std::string &cam, float dur, Ease e) = 0;
  virtual void cs_camera_anim(const std::string &cam, const CameraAnimation &a) = 0;
  virtual void cs_sound(const std::string &sound, const Vec3 *pos) = 0;
  virtual void cs_event(const std::string &name) = 0;
  virtual void cs_player_control(bool enabled) = 0;
  virtual std::string cs_active_camera() = 0;
};

class CutsceneSystem {
 public:
  explicit CutsceneSystem(CutsceneHost *host) : host_(host) {}
  bool define(const CutsceneDesc &c);
  bool has(const std::string &n) const { return defs_.count(n) != 0; }

  bool start(const std::string &name);  /* false: desconhecida ou já tocando */
  void pause() { if (playing_) paused_ = true; }
  void resume() { paused_ = false; }
  bool skip();                          /* respeita `skippable`; executa o que falta */
  void stop();                          /* encerra sem executar o restante */
  bool playing() const { return playing_; }
  bool paused() const { return paused_; }
  float time() const { return t_; }
  void update(float dt);

  std::function<void(const std::string &)> on_started, on_finished;

 private:
  void run_key(const CutsceneKey &k);
  void finish();
  CutsceneHost *host_;
  std::unordered_map<std::string, CutsceneDesc> defs_;
  CutsceneDesc cur_;
  std::string prev_camera_;
  size_t next_ = 0;
  float t_ = 0.0f;
  bool playing_ = false, paused_ = false;
};

}  // namespace fanatic::runtime
