/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Runtime.h"

namespace fanatic::runtime {

Runtime::Runtime() : cutscenes(this)
{
  input.define_action(kActionPause);
  input.define_action(kActionSkip);

  scenes.on_scene_activated = [this](const std::string &name, const SpawnPoint *sp) {
    triggers.reset_state();
    emit("scene:activated:" + name);
    if (sp) {
      if (on_spawn) {
        on_spawn(*sp);
      }
      emit("spawn:" + sp->name, &sp->position);
    }
  };
}

bool Runtime::start(std::string *warning)
{
  CameraView v;
  if (!cameras.resolve_play_view(v, warning)) {
    return false; /* nunca cai na vista livre do editor */
  }
  state_ = RuntimeState::Running;
  return true;
}

void Runtime::stop()
{
  cutscenes.stop();
  audio.stop_all();
  state_ = RuntimeState::Stopped;
}
void Runtime::pause()
{
  if (state_ == RuntimeState::Running) {
    state_ = RuntimeState::Paused;
    cutscenes.pause();
    audio.pause_all();
  }
}
void Runtime::resume()
{
  if (state_ == RuntimeState::Paused) {
    state_ = RuntimeState::Running;
    cutscenes.resume();
    audio.resume_all();
  }
}

int Runtime::subscribe(const std::string &event, Handler h)
{
  subs_.push_back({next_token_, event, std::move(h)});
  return next_token_++;
}
void Runtime::unsubscribe(int token)
{
  for (size_t i = 0; i < subs_.size(); i++) {
    if (subs_[i].token == token) {
      subs_.erase(subs_.begin() + i);
      return;
    }
  }
}

void Runtime::emit(const std::string &event, const Vec3 *pos)
{
  queue_.push_back({event, pos ? *pos : Vec3(), pos != nullptr});
  if (!dispatching_) {
    flush_events();
  }
}

void Runtime::flush_events()
{
  dispatching_ = true;
  int guard = 0;
  while (!queue_.empty() && guard++ < 10000) { /* guarda contra laços de eventos */
    Pending p = queue_.front();
    queue_.erase(queue_.begin());
    audio.on_event(p.event, p.has_pos ? &p.pos : nullptr);
    /* cópia: handlers podem (des)inscrever */
    std::vector<Sub> snapshot = subs_;
    for (const Sub &s : snapshot) {
      if (s.event == p.event && s.h) {
        s.h(p.event, p.has_pos ? &p.pos : nullptr);
      }
    }
  }
  queue_.clear();
  dispatching_ = false;
}

void Runtime::handle_trigger(const TriggerDesc &d, const TriggerContext &c)
{
  const Vec3 *pos = c.actor ? &c.actor->position : nullptr;
  if (d.callback) {
    d.callback(c);
  }
  if (c.event != TriggerEvent::Enter) {
    if (!d.event_name.empty()) {
      emit(d.event_name + (c.event == TriggerEvent::Exit ? ":exit" : ":stay"), pos);
    }
    return;
  }
  if (!d.event_name.empty()) {
    emit(d.event_name, pos);
  }
  if (!d.sound.empty()) {
    audio.play(d.sound, pos);
  }
  if (!d.cutscene.empty()) {
    cutscenes.start(d.cutscene);
  }
  if (!d.target_scene.empty()) {
    scenes.request_transition(d.target_scene, d.spawn_point, d.use_loading_screen);
  }
}

void Runtime::tick(float dt, const std::vector<Actor> &actors, const Listener &listener)
{
  if (state_ == RuntimeState::Stopped) {
    return;
  }
  input.begin_frame();
  if (input.pressed(kActionPause) && !cutscenes.playing()) {
    state_ == RuntimeState::Running ? pause() : resume();
  }
  if (input.pressed(kActionSkip)) {
    cutscenes.skip();
  }
  scenes.update(dt); /* a tela de loading avança mesmo em pausa */

  if (state_ == RuntimeState::Running) {
    cameras.update(dt);
    cutscenes.update(dt);
    if (!scenes.busy()) { /* sem gatilhos durante a troca de cena */
      triggers.update(dt, scenes.current_scene(), actors,
                      [this](const TriggerDesc &d, const TriggerContext &c) { handle_trigger(d, c); });
    }
    audio.set_listener(listener);
    audio.update(dt);
  }
  input.end_frame();
}

/* ------------------------------------------------------------ CutsceneHost */

void Runtime::cs_camera_cut(const std::string &cam) { cameras.set_game_camera(cam); }
void Runtime::cs_camera_blend(const std::string &cam, float dur, Ease e) { cameras.transition_to(cam, dur, e); }
void Runtime::cs_camera_anim(const std::string &cam, const CameraAnimation &a) { cameras.play_animation(cam, a); }
void Runtime::cs_sound(const std::string &s, const Vec3 *p) { audio.play(s, p); }
void Runtime::cs_event(const std::string &n) { emit(n); }
void Runtime::cs_player_control(bool on)
{
  player_control_ = on;
  if (on_player_control) {
    on_player_control(on);
  }
}

}  // namespace fanatic::runtime
