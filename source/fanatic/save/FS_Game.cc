/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FS_Game.h"

#include <algorithm>

namespace fanatic::save {

/* ------------------------------------------------------- Máquina de estados */

bool GameStateMachine::add_state(const std::string &name, StateDef def)
{
  if (name.empty() || states_.count(name)) return false;
  states_[name] = std::move(def);
  return true;
}

bool GameStateMachine::can(const std::string &from, const std::string &to)
{
  if (!states_.count(to)) {
    error_ = "estado desconhecido: " + to;
    return false;
  }
  if (from.empty()) return true;
  auto it = allowed_.find(from);
  if (it != allowed_.end() && !it->second.count(to)) {
    error_ = "transição proibida: " + from + " -> " + to;
    return false;
  }
  return true;
}

bool GameStateMachine::change(const std::string &to)
{
  const std::string from = current();
  if (!can(from, to)) return false;
  if (!stack_.empty()) {
    auto &d = states_[from];
    if (d.on_exit) d.on_exit();
    stack_.pop_back();
  }
  stack_.push_back(to);
  auto &n = states_[to];
  if (n.on_enter) n.on_enter();
  if (on_changed) on_changed(from, to);
  return true;
}

bool GameStateMachine::push(const std::string &to)
{
  const std::string from = current();
  if (!can(from, to)) return false;
  if (!stack_.empty() && states_[from].on_suspend) states_[from].on_suspend();
  stack_.push_back(to);
  if (states_[to].on_enter) states_[to].on_enter();
  if (on_changed) on_changed(from, to);
  return true;
}

bool GameStateMachine::pop()
{
  if (stack_.size() < 2) {
    error_ = "nada para desempilhar";
    return false;
  }
  const std::string from = stack_.back();
  if (states_[from].on_exit) states_[from].on_exit();
  stack_.pop_back();
  const std::string to = stack_.back();
  if (states_[to].on_resume) states_[to].on_resume();
  if (on_changed) on_changed(from, to);
  return true;
}

bool GameStateMachine::is_in(const std::string &n) const
{
  return std::find(stack_.begin(), stack_.end(), n) != stack_.end();
}

bool GameStateMachine::save_safe() const
{
  if (stack_.empty()) return false;
  auto it = states_.find(stack_.back());
  return it != states_.end() && it->second.save_safe;
}

void GameStateMachine::update(float dt)
{
  if (stack_.empty()) return;
  auto &d = states_[stack_.back()];
  if (d.on_update) d.on_update(dt);
}

void GameStateMachine::add_default_states()
{
  add_state("MainMenu");
  add_state("Loading");
  StateDef play;
  play.save_safe = true;
  add_state("Playing", play);
  add_state("Paused");
  add_state("Cutscene");
  add_state("GameOver");
  /* Paused é empilhado sobre Playing/Cutscene; as demais trocas são livres a partir daí */
  allow("Playing", "Paused");
  allow("Playing", "Cutscene");
  allow("Playing", "Loading");
  allow("Playing", "GameOver");
  allow("Playing", "MainMenu");
  allow("Paused", "MainMenu");
  allow("Paused", "Playing");
  allow("Cutscene", "Playing");
  allow("Cutscene", "Paused");
  allow("Cutscene", "Loading");
  allow("Cutscene", "MainMenu");
}

/* -------------------------------------------------------------- Checkpoints */

bool CheckpointManager::add(const Checkpoint &c)
{
  if (c.id.empty() || cps_.count(c.id)) return false;
  cps_[c.id] = c;
  return true;
}

const Checkpoint *CheckpointManager::find(const std::string &id) const
{
  auto it = cps_.find(id);
  return it == cps_.end() ? nullptr : &it->second;
}

const Checkpoint *CheckpointManager::current() const { return find(current_); }

bool CheckpointManager::activate(const std::string &id)
{
  auto it = cps_.find(id);
  if (it == cps_.end()) return false;
  current_ = id;
  reached_.insert(id);
  if (on_activated) on_activated(it->second);
  return true;
}

void CheckpointManager::reset()
{
  current_.clear();
  reached_.clear();
}

Value CheckpointManager::to_value() const
{
  Value v = Value::object();
  v.set("current", current_);
  Value r = Value::array();
  for (auto &id : reached_) r.push(id);
  v.set("reached", r);
  return v;
}

void CheckpointManager::from_value(const Value &v, int *ignored)
{
  reset();
  int ign = 0;
  for (auto &e : v.get("reached").elements()) {
    if (cps_.count(e.as_string())) reached_.insert(e.as_string());
    else ign++;
  }
  const std::string cur = v.get("current").as_string();
  if (cps_.count(cur)) {
    current_ = cur;
    reached_.insert(cur);
  }
  else if (!cur.empty()) ign++;
  if (ignored) *ignored = ign;
}

/* ------------------------------------------------------------------ Prefs */

void PrefsStore::set(const std::string &key, Value v)
{
  if (data_.get(key) == v && data_.has(key)) return;
  data_.set(key, std::move(v));
  dirty_ = true;
}

SaveResult PrefsStore::save(const std::string &path)
{
  SaveResult r;
  Value meta = Value::object();
  meta.set("kind", "prefs");
  meta.set("data_version", version_);
  std::string err;
  if (!atomic_write(path, encode_container(meta, data_), &err)) {
    r.error = SaveError::IoError;
    r.message = err;
    return r;
  }
  dirty_ = false;
  return r;
}

SaveResult PrefsStore::load(const std::string &path)
{
  SaveResult r;
  std::string bytes, msg;
  Value meta, data;
  SaveError e = SaveError::NotFound;
  if (read_file(path, &bytes)) e = decode_container(bytes, &meta, &data, &msg);
  if (e != SaveError::Ok && e != SaveError::TooNew) {
    std::string b2, m2;
    Value mt2, d2;
    if (read_file(path + ".bak", &b2) && decode_container(b2, &mt2, &d2, &m2) == SaveError::Ok) {
      meta = mt2;
      data = d2;
      e = SaveError::Ok;
    }
  }
  if (e == SaveError::NotFound) return r; /* primeira execução: valores padrão */
  if (e != SaveError::Ok) {
    r.error = e;
    r.message = msg;
    return r;
  }
  if (meta.get("kind").as_string() != "prefs" || !data.is_object()) {
    r.error = SaveError::NotASave;
    r.message = "não é um arquivo de preferências";
    return r;
  }
  if (meta.get("data_version").as_int(1) > version_) {
    r.error = SaveError::TooNew;
    r.message = "preferências de uma versão mais nova";
    return r;
  }
  data_ = std::move(data);
  dirty_ = false;
  return r;
}

}  // namespace fanatic::save
