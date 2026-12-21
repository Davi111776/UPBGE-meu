/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Camera.h"

namespace fanatic::runtime {

std::string validate_camera_view(const CameraView &v)
{
  if (!(v.fov_deg > 1.0f && v.fov_deg < 179.0f)) {
    return "FOV fora do intervalo (1, 179)";
  }
  if (!(v.near_clip > 0.0f)) {
    return "near clip deve ser > 0";
  }
  if (!(v.far_clip > v.near_clip)) {
    return "far clip deve ser maior que near clip";
  }
  if (v.aspect < 0.0f) {
    return "aspect negativo";
  }
  if (length(v.forward) < 1e-6f) {
    return "direção da câmera nula";
  }
  return "";
}

CameraView blend_views(const CameraView &a, const CameraView &b, float t)
{
  CameraView r;
  r.position = lerp(a.position, b.position, t);
  r.forward = normalized(lerp(normalized(a.forward), normalized(b.forward), t));
  if (length(r.forward) < 1e-6f) { /* direções opostas: evita zero */
    r.forward = t < 0.5f ? a.forward : b.forward;
  }
  r.fov_deg = lerpf(a.fov_deg, b.fov_deg, t);
  r.near_clip = lerpf(a.near_clip, b.near_clip, t);
  r.far_clip = lerpf(a.far_clip, b.far_clip, t);
  r.aspect = lerpf(a.aspect, b.aspect, t);
  return r;
}

void CameraAnimation::add_key(const CameraKey &k)
{
  auto it = std::upper_bound(
      keys_.begin(), keys_.end(), k, [](const CameraKey &a, const CameraKey &b) { return a.time < b.time; });
  keys_.insert(it, k);
}

float CameraAnimation::duration() const { return keys_.empty() ? 0.0f : keys_.back().time; }

CameraView CameraAnimation::sample(float t) const
{
  if (keys_.empty()) {
    return CameraView();
  }
  if (t <= keys_.front().time) {
    return keys_.front().view;
  }
  if (t >= keys_.back().time) {
    return keys_.back().view;
  }
  for (size_t i = 1; i < keys_.size(); i++) {
    if (t <= keys_[i].time) {
      const CameraKey &a = keys_[i - 1], &b = keys_[i];
      const float span = b.time - a.time;
      const float u = span > 1e-9f ? (t - a.time) / span : 1.0f;
      return blend_views(a.view, b.view, apply_ease(Ease::SmoothStep, u));
    }
  }
  return keys_.back().view;
}

const CameraManager::Cam *CameraManager::find(const std::string &n) const
{
  for (const Cam &c : cams_) {
    if (c.name == n) {
      return &c;
    }
  }
  return nullptr;
}

CameraManager::Cam *CameraManager::find(const std::string &n)
{
  return const_cast<Cam *>(static_cast<const CameraManager *>(this)->find(n));
}

bool CameraManager::add_camera(const std::string &name, const CameraView &view)
{
  if (name.empty() || find(name) || !validate_camera_view(view).empty()) {
    return false;
  }
  cams_.push_back({name, view});
  return true;
}

bool CameraManager::remove_camera(const std::string &name)
{
  for (size_t i = 0; i < cams_.size(); i++) {
    if (cams_[i].name == name) {
      cams_.erase(cams_.begin() + i);
      if (active_ == name) {
        active_.clear();
        trans_active_ = anim_active_ = false;
      }
      if (preview_ == name) {
        preview_.clear();
      }
      if (trans_active_ && trans_to_ == name) {
        trans_active_ = false;
      }
      return true;
    }
  }
  return false;
}

bool CameraManager::has_camera(const std::string &n) const { return find(n) != nullptr; }

bool CameraManager::update_camera(const std::string &name, const CameraView &view)
{
  Cam *c = find(name);
  if (!c || !validate_camera_view(view).empty()) {
    return false;
  }
  c->view = view;
  return true;
}

bool CameraManager::get_camera(const std::string &name, CameraView &out) const
{
  const Cam *c = find(name);
  if (!c) {
    return false;
  }
  out = c->view;
  return true;
}

CameraView CameraManager::current_base() const
{
  CameraView v;
  game_view(v);
  return v;
}

bool CameraManager::set_game_camera(const std::string &name)
{
  if (!find(name)) {
    return false;
  }
  const std::string from = active_;
  trans_active_ = anim_active_ = false;
  active_ = name;
  if (on_camera_changed && from != name) {
    on_camera_changed(from, name);
  }
  return true;
}

bool CameraManager::transition_to(const std::string &name, float duration, Ease ease)
{
  if (!find(name)) {
    return false;
  }
  if (active_.empty() || duration <= 0.0f) {
    return set_game_camera(name);
  }
  trans_from_ = current_base(); /* parte do que está na tela, mesmo no meio de outra transição */
  anim_active_ = false;
  trans_to_ = name;
  trans_t_ = 0.0f;
  trans_dur_ = duration;
  trans_ease_ = ease;
  trans_active_ = true;
  return true;
}

bool CameraManager::play_animation(const std::string &name, const CameraAnimation &anim, bool loop)
{
  if (!find(name) || anim.empty()) {
    return false;
  }
  if (active_ != name) {
    set_game_camera(name);
  }
  trans_active_ = false;
  anim_ = anim;
  anim_t_ = 0.0f;
  anim_loop_ = loop;
  anim_active_ = true;
  anim_last_ = anim_.sample(0.0f);
  return true;
}

void CameraManager::stop_animation() { anim_active_ = false; }

bool CameraManager::set_preview_camera(const std::string &name)
{
  if (!name.empty() && !find(name)) {
    return false;
  }
  preview_ = name;
  return true;
}

bool CameraManager::preview_view(CameraView &out) const
{
  const Cam *c = find(preview_);
  if (!c) {
    return false;
  }
  out = c->view;
  return true;
}

bool CameraManager::game_view(CameraView &out) const
{
  const Cam *c = find(active_);
  if (!c) {
    return false;
  }
  if (anim_active_) {
    out = anim_last_;
    return true;
  }
  if (trans_active_) {
    const Cam *to = find(trans_to_);
    if (to) {
      out = blend_views(trans_from_, to->view, apply_ease(trans_ease_, trans_t_ / trans_dur_));
      return true;
    }
  }
  out = c->view;
  return true;
}

bool CameraManager::resolve_play_view(CameraView &out, std::string *warning) const
{
  if (!game_view(out)) {
    if (warning) {
      *warning = cams_.empty() ? "Nenhuma câmera no projeto: defina uma Game Camera."
                               : "Nenhuma Game Camera ativa: defina uma (o Play não usa a vista do editor).";
    }
    return false;
  }
  const std::string why = validate_camera_view(out);
  if (!why.empty()) {
    if (warning) {
      *warning = "Game Camera inválida: " + why;
    }
    return false;
  }
  return true;
}

void CameraManager::update(float dt)
{
  if (dt < 0.0f) {
    dt = 0.0f;
  }
  if (anim_active_) {
    anim_t_ += dt;
    const float d = anim_.duration();
    if (anim_t_ >= d) {
      if (anim_loop_ && d > 0.0f) {
        anim_t_ = std::fmod(anim_t_, d);
      }
      else {
        anim_t_ = d;
        anim_last_ = anim_.sample(d);
        anim_active_ = false; /* termina parada no último quadro */
        Cam *c = find(active_);
        if (c) {
          c->view = anim_last_;
        }
        return;
      }
    }
    anim_last_ = anim_.sample(anim_t_);
    return;
  }
  if (trans_active_) {
    trans_t_ += dt;
    if (trans_t_ >= trans_dur_) {
      trans_active_ = false;
      const std::string to = trans_to_;
      const std::string from = active_;
      active_ = to;
      if (on_camera_changed && from != to) {
        on_camera_changed(from, to);
      }
    }
  }
}

}  // namespace fanatic::runtime
