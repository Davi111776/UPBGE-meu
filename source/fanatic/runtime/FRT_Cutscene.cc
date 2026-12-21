/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Cutscene.h"

namespace fanatic::runtime {

bool CutsceneSystem::define(const CutsceneDesc &c)
{
  if (c.name.empty() || c.duration < 0.0f) {
    return false;
  }
  CutsceneDesc d = c;
  std::stable_sort(
      d.keys.begin(), d.keys.end(), [](const CutsceneKey &a, const CutsceneKey &b) { return a.time < b.time; });
  for (const CutsceneKey &k : d.keys) {
    d.duration = std::max(d.duration, k.time + (k.action == CutsceneAction::CameraAnim ? k.anim.duration() : 0.0f));
  }
  defs_[d.name] = std::move(d);
  return true;
}

void CutsceneSystem::run_key(const CutsceneKey &k)
{
  switch (k.action) {
    case CutsceneAction::CameraCut: host_->cs_camera_cut(k.target); break;
    case CutsceneAction::CameraBlend: host_->cs_camera_blend(k.target, k.duration, k.ease); break;
    case CutsceneAction::CameraAnim: host_->cs_camera_anim(k.target, k.anim); break;
    case CutsceneAction::Sound: host_->cs_sound(k.target, k.has_position ? &k.position : nullptr); break;
    case CutsceneAction::Event: host_->cs_event(k.target); break;
  }
}

bool CutsceneSystem::start(const std::string &name)
{
  auto it = defs_.find(name);
  if (it == defs_.end() || playing_ || !host_) {
    return false;
  }
  cur_ = it->second;
  prev_camera_ = host_->cs_active_camera();
  next_ = 0;
  t_ = 0.0f;
  playing_ = true;
  paused_ = false;
  if (cur_.lock_player) {
    host_->cs_player_control(false);
  }
  if (on_started) {
    on_started(cur_.name);
  }
  update(0.0f); /* dispara as chaves em t = 0 */
  return true;
}

void CutsceneSystem::finish()
{
  if (!playing_) {
    return;
  }
  playing_ = false;
  paused_ = false;
  const std::string back = cur_.end_camera.empty() ? prev_camera_ : cur_.end_camera;
  if (!back.empty()) {
    host_->cs_camera_cut(back);
  }
  if (cur_.lock_player) {
    host_->cs_player_control(true); /* devolve o controle ao jogador */
  }
  const std::string n = cur_.name;
  if (on_finished) {
    on_finished(n);
  }
}

void CutsceneSystem::update(float dt)
{
  if (!playing_ || paused_) {
    return;
  }
  t_ += dt;
  while (next_ < cur_.keys.size() && cur_.keys[next_].time <= t_) {
    run_key(cur_.keys[next_++]); /* dt grande não pula chaves */
    if (!playing_) {
      return;
    }
  }
  if (t_ >= cur_.duration && next_ >= cur_.keys.size()) {
    finish();
  }
}

bool CutsceneSystem::skip()
{
  if (!playing_ || !cur_.skippable) {
    return false;
  }
  /* Executa só o que muda estado (eventos, sons de estado não importam); câmeras
   * e animações são puladas: o fim da cena restaura a câmera final. */
  while (next_ < cur_.keys.size()) {
    const CutsceneKey &k = cur_.keys[next_++];
    if (k.action == CutsceneAction::Event) {
      host_->cs_event(k.target);
    }
  }
  finish();
  return true;
}

void CutsceneSystem::stop()
{
  if (playing_) {
    next_ = cur_.keys.size();
    finish();
  }
}

}  // namespace fanatic::runtime
