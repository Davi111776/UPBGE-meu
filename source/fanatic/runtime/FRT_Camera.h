/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Câmeras do runtime: Game Camera, Editor View e Preview Camera independentes,
 * múltiplas câmeras, troca por código, FOV/clipping/aspect, animação e
 * transições suaves. Play/exportação usam SEMPRE `resolve_play_view()`, que
 * nunca devolve a perspectiva livre do viewport.
 */

#include <functional>
#include <string>
#include <vector>

#include "FRT_Math.h"

namespace fanatic::runtime {

struct CameraView {
  Vec3 position;
  Vec3 forward{0.0f, 1.0f, 0.0f};
  float fov_deg = 60.0f;
  float near_clip = 0.1f;
  float far_clip = 1000.0f;
  float aspect = 0.0f; /* 0 = usar o aspect da janela/viewport */
};

/** Retorna "" se válida; senão o motivo. */
std::string validate_camera_view(const CameraView &v);

struct CameraKey {
  float time = 0.0f;
  CameraView view;
};

/** Animação simples por keyframes (posição, direção, FOV, clipping), interpolada. */
class CameraAnimation {
 public:
  void add_key(const CameraKey &k);
  float duration() const;
  bool empty() const { return keys_.empty(); }
  CameraView sample(float t) const;

 private:
  std::vector<CameraKey> keys_; /* ordenadas por time */
};

CameraView blend_views(const CameraView &a, const CameraView &b, float t);

class CameraManager {
 public:
  /** false se o nome já existe ou a câmera é inválida. */
  bool add_camera(const std::string &name, const CameraView &view);
  bool remove_camera(const std::string &name);
  bool has_camera(const std::string &name) const;
  bool update_camera(const std::string &name, const CameraView &view);
  bool get_camera(const std::string &name, CameraView &out) const;
  size_t camera_count() const { return cams_.size(); }

  /* Game Camera ativa */
  bool set_game_camera(const std::string &name);  /* troca instantânea */
  bool transition_to(const std::string &name, float duration, Ease ease = Ease::SmoothStep);
  const std::string &game_camera_name() const { return active_; }
  bool in_transition() const { return trans_active_; }

  /** Anima a câmera ativa por keyframes (cutscenes). Cancelada por set/transition. */
  bool play_animation(const std::string &name, const CameraAnimation &anim, bool loop = false);
  void stop_animation();
  bool animating() const { return anim_active_; }

  /* Editor View e Preview Camera: independentes da Game Camera. */
  void set_editor_view(const CameraView &v) { editor_ = v; }
  const CameraView &editor_view() const { return editor_; }
  bool set_preview_camera(const std::string &name); /* "" desliga */
  const std::string &preview_camera() const { return preview_; }
  bool preview_view(CameraView &out) const;

  /** Vista atual da Game Camera (com transição/animação aplicadas). */
  bool game_view(CameraView &out) const;

  /**
   * Vista a usar em Play/exportação. Se não houver Game Camera válida devolve
   * false e `warning` explica; NUNCA cai para a vista do editor.
   */
  bool resolve_play_view(CameraView &out, std::string *warning = nullptr) const;

  void update(float dt);

  std::function<void(const std::string &from, const std::string &to)> on_camera_changed;

 private:
  struct Cam {
    std::string name;
    CameraView view;
  };
  const Cam *find(const std::string &n) const;
  Cam *find(const std::string &n);
  CameraView current_base() const;

  std::vector<Cam> cams_;
  std::string active_, preview_;
  CameraView editor_;

  bool trans_active_ = false;
  CameraView trans_from_;
  std::string trans_to_;
  float trans_t_ = 0.0f, trans_dur_ = 0.0f;
  Ease trans_ease_ = Ease::SmoothStep;

  bool anim_active_ = false, anim_loop_ = false;
  CameraAnimation anim_;
  float anim_t_ = 0.0f;
  CameraView anim_last_;
};

}  // namespace fanatic::runtime
