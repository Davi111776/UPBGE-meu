/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Audio.h"

namespace fanatic::runtime {

float distance_gain(Rolloff r, float d, float mn, float mx)
{
  if (mn < 0.0f) {
    mn = 0.0f;
  }
  if (mx <= mn) {
    return d <= mn ? 1.0f : 0.0f;
  }
  if (d <= mn) {
    return 1.0f;
  }
  if (d >= mx) {
    return 0.0f;
  }
  switch (r) {
    case Rolloff::Inverse: {
      const float g = mn / d; /* 1/d clássico, forçado a 0 em max_dist */
      const float edge = mn / mx;
      return clampf((g - edge) / (1.0f - edge), 0.0f, 1.0f);
    }
    case Rolloff::Logarithmic: {
      const float u = (d - mn) / (mx - mn);
      return clampf(1.0f - std::log10(1.0f + 9.0f * u), 0.0f, 1.0f);
    }
    default:
      return 1.0f - (d - mn) / (mx - mn);
  }
}

AudioSystem::AudioSystem(std::shared_ptr<IAudioBackend> backend)
    : be_(backend ? std::move(backend) : std::make_shared<NullAudioBackend>())
{
  groups_["master"] = Group();
  for (const char *g : {"music", "sfx", "ambient", "voice", "ui"}) {
    groups_[g] = Group();
  }
}

bool AudioSystem::add_group(const std::string &n)
{
  if (n.empty() || groups_.count(n)) {
    return false;
  }
  groups_[n] = Group();
  return true;
}
bool AudioSystem::set_group_volume(const std::string &g, float v)
{
  auto it = groups_.find(g);
  if (it == groups_.end()) {
    return false;
  }
  it->second.volume = clampf(v, 0.0f, 1.0f);
  return true;
}
bool AudioSystem::set_group_mute(const std::string &g, bool m)
{
  auto it = groups_.find(g);
  if (it == groups_.end()) {
    return false;
  }
  it->second.mute = m;
  return true;
}
float AudioSystem::group_volume(const std::string &g) const
{
  auto it = groups_.find(g);
  if (it == groups_.end()) {
    return 0.0f;
  }
  const Group &m = groups_.at("master");
  const float own = it->second.mute ? 0.0f : it->second.volume;
  if (g == "master") {
    return own;
  }
  return own * (m.mute ? 0.0f : m.volume);
}

bool AudioSystem::register_sound(const SoundDesc &s)
{
  if (s.name.empty() || !groups_.count(s.group) || s.duration <= 0.0f) {
    return false;
  }
  sounds_[s.name] = s;
  return true;
}

void AudioSystem::compute(Voice &v) const
{
  float g = v.s.volume * group_volume(v.s.group);
  float pan = 0.0f;
  if (v.s.spatial && v.has_pos) {
    const Vec3 d = v.pos - listener_.position;
    const float dist = length(d);
    g *= distance_gain(v.s.rolloff, dist, v.s.min_dist, v.s.max_dist);
    const Vec3 right = normalized(cross(listener_.forward, listener_.up));
    if (dist > 1e-4f) {
      pan = clampf(dot(d * (1.0f / dist), right), -1.0f, 1.0f);
    }
  }
  if (v.fade_dur > 0.0f) {
    const float f = clampf(v.fade_t / v.fade_dur, 0.0f, 1.0f);
    g *= v.fading_out ? (1.0f - f) : 1.0f;
  }
  v.gain = g;
  v.pan = pan;
}

int AudioSystem::play(const std::string &sound, const Vec3 *position)
{
  auto it = sounds_.find(sound);
  if (it == sounds_.end()) {
    return 0;
  }
  Voice nv{next_id_, it->second, position ? *position : Vec3(), position != nullptr};
  compute(nv);
  if ((int)voices_.size() >= max_voices_) {
    /* Escolhe a vítima: menor prioridade; empate → a mais baixa (menos audível). */
    int vi = -1;
    for (int i = 0; i < (int)voices_.size(); i++) {
      if (vi < 0 || voices_[i].s.priority < voices_[vi].s.priority ||
          (voices_[i].s.priority == voices_[vi].s.priority && voices_[i].gain < voices_[vi].gain)) {
        vi = i;
      }
    }
    const Voice &victim = voices_[vi];
    const bool better = nv.s.priority > victim.s.priority ||
                        (nv.s.priority == victim.s.priority && nv.gain > victim.gain);
    if (!better) {
      rejected_count++;
      return 0;
    }
    be_->stop_voice(victim.id);
    voices_.erase(voices_.begin() + vi);
    stolen_count++;
  }
  next_id_++;
  be_->start_voice(nv.id, nv.s);
  be_->update_voice(nv.id, nv.gain, nv.pan, nv.s.pitch);
  voices_.push_back(nv);
  return nv.id;
}

void AudioSystem::stop(int id, float fade)
{
  for (size_t i = 0; i < voices_.size(); i++) {
    if (voices_[i].id == id) {
      if (fade > 0.0f) {
        voices_[i].fading_out = true;
        voices_[i].fade_t = 0.0f;
        voices_[i].fade_dur = fade;
      }
      else {
        be_->stop_voice(id);
        voices_.erase(voices_.begin() + i);
      }
      return;
    }
  }
}

void AudioSystem::stop_group(const std::string &g)
{
  for (size_t i = 0; i < voices_.size();) {
    if (voices_[i].s.group == g) {
      be_->stop_voice(voices_[i].id);
      voices_.erase(voices_.begin() + i);
    }
    else {
      i++;
    }
  }
}

bool AudioSystem::is_playing(int id) const
{
  for (const Voice &v : voices_) {
    if (v.id == id) {
      return true;
    }
  }
  return false;
}

void AudioSystem::bind_event(const std::string &e, const std::string &s) { events_[e] = s; }

int AudioSystem::on_event(const std::string &e, const Vec3 *pos)
{
  auto it = events_.find(e);
  return it == events_.end() ? 0 : play(it->second, pos);
}

bool AudioSystem::voice_state(int id, float &g, float &p) const
{
  for (const Voice &v : voices_) {
    if (v.id == id) {
      g = v.gain;
      p = v.pan;
      return true;
    }
  }
  return false;
}

void AudioSystem::update(float dt)
{
  for (size_t i = 0; i < voices_.size();) {
    Voice &v = voices_[i];
    v.age += dt;
    bool end = be_->voice_finished(v.id) || (!be_->knows_end() && !v.s.loop && v.age >= v.s.duration);
    if (v.fading_out) {
      v.fade_t += dt;
      end |= v.fade_t >= v.fade_dur;
    }
    if (end) {
      be_->stop_voice(v.id);
      voices_.erase(voices_.begin() + i);
      continue;
    }
    compute(v);
    be_->update_voice(v.id, v.gain, v.pan, v.s.pitch);
    i++;
  }
}

}  // namespace fanatic::runtime
