/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FUI_Settings.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace fanatic::ui {

const char *const kVolumeGroups[6] = {"master", "music", "sfx", "ambient", "voice", "ui"};
const char *const kQualityNames[4] = {"Low", "Mobile", "Balanced", "High"};

const std::vector<Resolution> &standard_resolutions()
{
  static const std::vector<Resolution> r = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}};
  return r;
}

std::string SettingsStore::serialize() const
{
  std::ostringstream o;
  o << "# fanatic settings v1\nres=" << data.res_w << 'x' << data.res_h << "\nfullscreen=" << data.fullscreen
    << "\nvsync=" << data.vsync << "\nquality=" << data.quality << '\n';
  for (int i = 0; i < 6; i++) {
    o << "vol_" << kVolumeGroups[i] << '=' << data.volume[i] << '\n';
  }
  o << "ui_scale=" << data.ui_scale << "\nmouse_sens=" << data.mouse_sens << "\ninvert_y=" << data.invert_y
    << "\nsubtitles=" << data.subtitles << "\nhigh_contrast=" << data.high_contrast
    << "\nreduce_motion=" << data.reduce_motion << '\n';
  return o.str();
}

bool SettingsStore::deserialize(const std::string &text, std::string *error)
{
  SettingsData d = data;
  std::istringstream in(text);
  std::string line;
  int ln = 0;
  auto fail = [&](const std::string &m) {
    if (error) *error = "linha " + std::to_string(ln) + ": " + m;
    return false;
  };
  auto num = [](const std::string &v, float &o) {
    char *e = nullptr;
    o = std::strtof(v.c_str(), &e);
    return e && *e == 0 && !v.empty();
  };
  while (std::getline(in, line)) {
    ln++;
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) return fail("esperado chave=valor");
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    float f = 0;
    if (k == "res") {
      int w = 0, h = 0;
      if (std::sscanf(v.c_str(), "%dx%d", &w, &h) != 2 || w < 320 || h < 240 || w > 16384 || h > 16384) return fail("resolução inválida");
      d.res_w = w; d.res_h = h;
    }
    else if (k == "quality") { if (!num(v, f) || f < 0 || f > 3) return fail("qualidade inválida"); d.quality = (int)f; }
    else if (k == "ui_scale") { if (!num(v, f) || f < 0.5f || f > 2.0f) return fail("ui_scale fora de 0.5..2"); d.ui_scale = f; }
    else if (k == "mouse_sens") { if (!num(v, f) || f < 0.05f || f > 10.0f) return fail("mouse_sens inválido"); d.mouse_sens = f; }
    else if (k == "fullscreen") d.fullscreen = v == "1";
    else if (k == "vsync") d.vsync = v == "1";
    else if (k == "invert_y") d.invert_y = v == "1";
    else if (k == "subtitles") d.subtitles = v == "1";
    else if (k == "high_contrast") d.high_contrast = v == "1";
    else if (k == "reduce_motion") d.reduce_motion = v == "1";
    else if (k.rfind("vol_", 0) == 0) {
      bool found = false;
      for (int i = 0; i < 6; i++) {
        if (k.substr(4) == kVolumeGroups[i]) {
          if (!num(v, f) || f < 0 || f > 1) return fail("volume fora de 0..1");
          d.volume[i] = f;
          found = true;
        }
      }
      if (!found) return fail("grupo de volume desconhecido");
    }
    /* chaves desconhecidas são ignoradas (compatibilidade futura) */
  }
  data = d;
  return true;
}

bool SettingsStore::save(const std::string &path) const
{
  const std::string tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    if (!f) return false;
    f << serialize();
    if (!f.good()) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

bool SettingsStore::load(const std::string &path, std::string *error)
{
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    if (error) *error = "arquivo não encontrado";
    return false;
  }
  std::ostringstream ss;
  ss << f.rdbuf();
  return deserialize(ss.str(), error);
}

void SettingsStore::apply(runtime::AudioSystem *audio, UIManager *ui)
{
  if (audio) {
    for (int i = 0; i < 6; i++) audio->set_group_volume(kVolumeGroups[i], data.volume[i]);
  }
  if (ui) {
    ui->set_user_scale(data.ui_scale);
    ui->set_reduce_motion(data.reduce_motion);
    ui->set_high_contrast(data.high_contrast);
  }
  const bool changed = !have_last_ || last_w_ != data.res_w || last_h_ != data.res_h || last_q_ != data.quality ||
                       last_fs_ != data.fullscreen || last_vs_ != data.vsync;
  if (changed) {
    have_last_ = true;
    last_w_ = data.res_w; last_h_ = data.res_h; last_q_ = data.quality;
    last_fs_ = data.fullscreen; last_vs_ = data.vsync;
    if (on_graphics_changed) on_graphics_changed(data);
  }
}

}  // namespace fanatic::ui
