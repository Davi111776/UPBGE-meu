/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Scene.h"

namespace fanatic::runtime {

/* ------------------------------------------------------------------ Triggers */

bool TriggerSystem::contains_point(const TriggerDesc &t, Vec3 p) const
{
  const Vec3 d = p - t.center;
  if (t.shape == TriggerShape::Sphere) {
    return dot(d, d) <= t.radius * t.radius;
  }
  return std::fabs(d.x) <= t.half_extents.x && std::fabs(d.y) <= t.half_extents.y &&
         std::fabs(d.z) <= t.half_extents.z;
}

bool TriggerSystem::add(const TriggerDesc &t)
{
  if (t.id.empty()) {
    return false;
  }
  for (const State &s : trig_) {
    if (s.desc.id == t.id) {
      return false;
    }
  }
  if (t.shape == TriggerShape::Sphere ? !(t.radius > 0.0f)
                                      : !(t.half_extents.x > 0 && t.half_extents.y > 0 && t.half_extents.z > 0)) {
    return false;
  }
  State s;
  s.desc = t;
  trig_.push_back(std::move(s));
  return true;
}

bool TriggerSystem::remove(const std::string &id)
{
  for (size_t i = 0; i < trig_.size(); i++) {
    if (trig_[i].desc.id == id) {
      trig_.erase(trig_.begin() + i);
      return true;
    }
  }
  return false;
}

bool TriggerSystem::set_enabled(const std::string &id, bool on)
{
  for (State &s : trig_) {
    if (s.desc.id == id) {
      s.desc.enabled = on;
      return true;
    }
  }
  return false;
}

void TriggerSystem::reset_state()
{
  for (State &s : trig_) {
    s.inside.clear();
    s.rejected.clear();
    s.fired_once = false;
    s.cooldown_left = 0.0f;
    s.stay_acc = 0.0f;
  }
}

void TriggerSystem::update(float dt,
                           const std::string &current_scene,
                           const std::vector<Actor> &actors,
                           const std::function<void(const TriggerDesc &, const TriggerContext &)> &fire)
{
  /* Eventos são coletados e disparados no fim: callbacks podem adicionar/remover
   * gatilhos sem invalidar o estado interno. `condition` deve ser sem efeitos colaterais. */
  struct Pending {
    TriggerDesc desc;
    Actor actor;
    TriggerEvent ev;
  };
  std::vector<Pending> pending;
  for (size_t i = 0; i < trig_.size(); i++) {
    State &s = trig_[i];
    s.cooldown_left = std::max(0.0f, s.cooldown_left - dt);
    const bool active = s.desc.enabled && (s.desc.scene.empty() || s.desc.scene == current_scene);

    bool any_inside_now = false;
    std::set<std::string> now_in;
    for (const Actor &a : actors) {
      if (!s.desc.filter_tag.empty() && a.tag != s.desc.filter_tag) {
        continue;
      }
      if (contains_point(s.desc, a.position)) {
        now_in.insert(a.id);
      }
    }

    /* Saídas: atores que estavam aceitos e saíram (ou o gatilho foi desativado). */
    std::vector<std::string> exited;
    for (const std::string &id : s.inside) {
      if (!active || !now_in.count(id)) {
        exited.push_back(id);
      }
    }
    for (const std::string &id : exited) {
      s.inside.erase(id);
      const Actor *ap = nullptr;
      for (const Actor &a : actors) {
        if (a.id == id) {
          ap = &a;
        }
      }
      if (fire && ap) {
        pending.push_back({s.desc, *ap, TriggerEvent::Exit});
      }
    }
    State &s2 = s;
    for (auto it = s2.rejected.begin(); it != s2.rejected.end();) {
      it = (!active || !now_in.count(*it)) ? s2.rejected.erase(it) : std::next(it);
    }
    if (!active) {
      continue;
    }

    /* Entradas e permanência. */
    for (const Actor &a : actors) {
      if (!now_in.count(a.id) || s2.rejected.count(a.id)) {
        continue;
      }
      any_inside_now = true;
      if (!s2.inside.count(a.id)) {
        if ((s2.desc.once && s2.fired_once) || s2.cooldown_left > 0.0f) {
          s2.rejected.insert(a.id); /* não re-tenta enquanto não sair */
          continue;
        }
        const TriggerContext ctx{s2.desc.id, &a, TriggerEvent::Enter};
        if (s2.desc.condition && !s2.desc.condition(ctx)) {
          s2.rejected.insert(a.id);
          continue;
        }
        s2.inside.insert(a.id);
        s2.fired_once = true;
        s2.cooldown_left = s2.desc.cooldown;
        s2.stay_acc = 0.0f;
        if (fire) {
          pending.push_back({s2.desc, a, TriggerEvent::Enter});
        }
      }
    }
    State &s3 = s;
    if (s3.desc.fire_stay && any_inside_now && !s3.inside.empty()) {
      s3.stay_acc += dt;
      if (s3.stay_acc >= s3.desc.stay_interval) {
        s3.stay_acc = 0.0f;
        for (const Actor &a : actors) {
          if (s3.inside.count(a.id) && fire) {
            pending.push_back({s3.desc, a, TriggerEvent::Stay});
          }
        }
      }
    }
  }
  for (const Pending &p : pending) {
    fire(p.desc, TriggerContext{p.desc.id, &p.actor, p.ev});
  }
}

/* ------------------------------------------------------------- AsyncLoader */

AsyncLoader::~AsyncLoader() { cancel(); }

void AsyncLoader::join()
{
  if (th_.joinable()) {
    th_.join();
  }
}

void AsyncLoader::cancel()
{
  cancel_ = true;
  join();
}

std::string AsyncLoader::error() const
{
  std::lock_guard<std::mutex> lk(mu_);
  return error_;
}

void AsyncLoader::run(std::vector<LoadTask> tasks)
{
  float total = 0.0f;
  for (const LoadTask &t : tasks) {
    total += std::max(t.weight, 0.0f);
  }
  float acc = 0.0f;
  for (const LoadTask &t : tasks) {
    if (cancel_) {
      break;
    }
    bool ok = true;
    if (t.fn) {
      try {
        ok = t.fn();
      }
      catch (...) {
        ok = false;
      }
    }
    if (!ok) {
      std::lock_guard<std::mutex> lk(mu_);
      error_ = "Falha ao carregar: " + t.name;
      failed_ = true;
      break;
    }
    acc += std::max(t.weight, 0.0f);
    progress_ = total > 0.0f ? acc / total : 1.0f;
  }
  if (!failed_ && !cancel_) {
    progress_ = 1.0f;
  }
  done_ = true;
}

void AsyncLoader::start(std::vector<LoadTask> tasks, bool use_thread)
{
  cancel();
  done_ = failed_ = cancel_ = false;
  progress_ = 0.0f;
  error_.clear();
  started_ = true;
  if (use_thread) {
    th_ = std::thread([this, tasks = std::move(tasks)]() mutable { run(std::move(tasks)); });
  }
  else {
    run(std::move(tasks));
  }
}

/* ------------------------------------------------------------ SceneManager */

const SceneDesc *SceneManager::find(const std::string &n) const
{
  auto it = scenes_.find(n);
  return it == scenes_.end() ? nullptr : &it->second;
}

bool SceneManager::register_scene(const SceneDesc &s)
{
  if (s.name.empty() || scenes_.count(s.name)) {
    return false;
  }
  scenes_[s.name] = s;
  return true;
}

bool SceneManager::has_scene(const std::string &n) const { return find(n) != nullptr; }

void SceneManager::activate()
{
  const std::string old = current_;
  if (!old.empty() && on_scene_unloaded) {
    on_scene_unloaded(old);
  }
  current_ = target_;
  const SceneDesc *sd = find(current_);
  const SpawnPoint *sp = nullptr;
  if (sd) {
    const std::string &want = target_spawn_.empty() ? sd->default_spawn : target_spawn_;
    for (const SpawnPoint &p : sd->spawns) {
      if (p.name == want) {
        sp = &p;
      }
    }
  }
  if (pre_name_ == current_) {
    pre_name_.clear();
    pre_ready_ = false;
  }
  if (on_scene_activated) {
    on_scene_activated(current_, sp);
  }
}

bool SceneManager::load_initial(const std::string &name, const std::string &spawn)
{
  const SceneDesc *sd = find(name);
  if (!sd || busy()) {
    return false;
  }
  if (sd->make_tasks) {
    AsyncLoader l;
    l.start(sd->make_tasks(), false);
    if (l.failed()) {
      error_ = l.error();
      return false;
    }
  }
  target_ = name;
  target_spawn_ = spawn;
  activate();
  return true;
}

bool SceneManager::preload(const std::string &name)
{
  const SceneDesc *sd = find(name);
  if (!sd || name == current_ || pre_running_) {
    return false;
  }
  pre_name_ = name;
  pre_ready_ = false;
  pre_running_ = true;
  pre_loader_.start(sd->make_tasks ? sd->make_tasks() : std::vector<LoadTask>{}, true);
  return true;
}

bool SceneManager::request_transition(const std::string &name, const std::string &spawn, bool use_loading)
{
  const SceneDesc *sd = find(name);
  if (!sd || busy() || name == current_) {
    return false;
  }
  target_ = name;
  target_spawn_ = spawn;
  error_.clear();

  /* Pré-carregada: troca instantânea, sem tela. */
  if (pre_name_ == name && (pre_ready_ || pre_running_)) {
    if (pre_running_) {
      /* ainda carregando: continua pela tela de loading usando o carregador de pré-carga */
    }
    else {
      activate();
      return true;
    }
  }
  if (!use_loading || sd->small_area) {
    if (sd->make_tasks) {
      AsyncLoader l;
      l.start(sd->make_tasks(), false);
      if (l.failed()) {
        error_ = l.error();
        if (on_load_failed) {
          on_load_failed(name);
        }
        return false;
      }
    }
    activate();
    return true;
  }
  state_ = TransitionState::FadeOut;
  t_ = 0.0f;
  shown_ = 0.0f;
  ls_ = LoadingScreenState();
  ls_.visible = true;
  ls_.text = loading_config.text;
  if (!loading_config.tips.empty()) {
    ls_.tip = loading_config.tips[tip_idx_++ % loading_config.tips.size()];
  }
  return true;
}

void SceneManager::update(float dt)
{
  if (pre_running_ && pre_loader_.done()) {
    pre_running_ = false;
    pre_ready_ = !pre_loader_.failed();
    if (pre_loader_.failed()) {
      error_ = pre_loader_.error();
      pre_name_.clear();
    }
  }
  const LoadingScreenConfig &c = loading_config;
  switch (state_) {
    case TransitionState::Idle:
      return;
    case TransitionState::FadeOut:
      t_ += dt;
      ls_.alpha = c.fade_in > 0.0f ? clampf(t_ / c.fade_in, 0.0f, 1.0f) : 1.0f;
      if (ls_.alpha >= 1.0f) {
        state_ = TransitionState::Loading;
        shown_ = 0.0f;
        if (pre_name_ == target_) {
          /* usa o carregador de pré-carga já em andamento */
        }
        else {
          const SceneDesc *sd = find(target_);
          loader_.start(sd && sd->make_tasks ? sd->make_tasks() : std::vector<LoadTask>{}, true);
        }
      }
      break;
    case TransitionState::Loading: {
      shown_ += dt;
      const bool use_pre = (pre_name_ == target_);
      AsyncLoader &l = use_pre ? pre_loader_ : loader_;
      ls_.progress = l.progress();
      if (l.done() && l.failed()) {
        error_ = l.error();
        if (use_pre) {
          pre_running_ = false;
          pre_name_.clear();
        }
        if (on_load_failed) {
          on_load_failed(target_);
        }
        state_ = TransitionState::FadeIn; /* volta à cena atual, sem trocar */
        target_ = current_;
        t_ = 0.0f;
        break;
      }
      if (l.done() && shown_ >= c.min_display) {
        if (use_pre) {
          pre_running_ = false;
          pre_ready_ = false;
        }
        ls_.progress = 1.0f;
        activate();
        state_ = TransitionState::FadeIn;
        t_ = 0.0f;
      }
      break;
    }
    case TransitionState::FadeIn:
      t_ += dt;
      ls_.alpha = c.fade_out > 0.0f ? 1.0f - clampf(t_ / c.fade_out, 0.0f, 1.0f) : 0.0f;
      if (ls_.alpha <= 0.0f) {
        ls_ = LoadingScreenState();
        state_ = TransitionState::Idle;
      }
      break;
  }
}

}  // namespace fanatic::runtime
