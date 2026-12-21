/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Configurações do jogo: resolução, qualidade, áudio, acessibilidade básica e
 * controles (os bindings ficam no InputManager). Persistência em texto simples.
 * Resolução/qualidade só NOTIFICAM (`on_graphics_changed`): aplicar no renderer
 * depende de integração futura com o Fanatic Renderer.
 */

#include <functional>
#include <string>
#include <vector>

#include "FRT_Audio.h"
#include "FUI_UI.h"

namespace fanatic::ui {

struct Resolution {
  int w, h;
};

struct SettingsData {
  int res_w = 1280, res_h = 720;
  bool fullscreen = false, vsync = true;
  int quality = 2; /* 0 Low, 1 Mobile, 2 Balanced, 3 High */
  float volume[6] = {1, 0.8f, 1, 1, 1, 1}; /* master, music, sfx, ambient, voice, ui */
  float ui_scale = 1.0f;     /* acessibilidade: tamanho da interface */
  float mouse_sens = 1.0f;
  bool invert_y = false, subtitles = true, high_contrast = false, reduce_motion = false;
};

extern const char *const kVolumeGroups[6];
extern const char *const kQualityNames[4];
const std::vector<Resolution> &standard_resolutions();

class SettingsStore {
 public:
  SettingsData data;
  std::function<void(const SettingsData &)> on_graphics_changed;

  std::string serialize() const;
  /** Só altera `data` se o texto inteiro for válido. */
  bool deserialize(const std::string &text, std::string *error = nullptr);
  bool save(const std::string &path) const; /* escrita atômica */
  bool load(const std::string &path, std::string *error = nullptr);

  /** Aplica áudio e acessibilidade; notifica gráficos se mudaram. */
  void apply(runtime::AudioSystem *audio, UIManager *ui);

 private:
  bool have_last_ = false;
  int last_w_ = 0, last_h_ = 0, last_q_ = -1;
  bool last_fs_ = false, last_vs_ = false;
};

}  // namespace fanatic::ui
