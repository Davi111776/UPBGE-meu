/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Sistemas de jogo do Módulo 9 que não dependem do runtime: máquina de estados,
 * checkpoints e preferências do jogador (persistentes). Só C++17.
 */

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "FS_Save.h"

namespace fanatic::save {

/* ------------------------------------------------------- Máquina de estados */

struct StateDef {
  std::function<void()> on_enter, on_exit;
  std::function<void()> on_suspend, on_resume; /* outro estado foi empilhado / desempilhado por cima */
  std::function<void(float)> on_update;        /* só o estado do topo recebe update */
  bool save_safe = false;                      /* autosave permitido neste estado */
};

class GameStateMachine {
 public:
  bool add_state(const std::string &name, StateDef def = {}); /* false: vazio/duplicado */
  bool has_state(const std::string &n) const { return states_.count(n) != 0; }
  /** Restringe: depois de qualquer allow(from, ...) só os destinos listados valem a partir de `from`. */
  void allow(const std::string &from, const std::string &to) { allowed_[from].insert(to); }

  /** Troca o estado do topo. false se desconhecido ou transição proibida. */
  bool change(const std::string &to);
  /** Empilha por cima (ex.: Paused sobre Playing). Mesmas regras de allow(). */
  bool push(const std::string &to);
  bool pop();

  const std::string &current() const { return stack_.empty() ? empty_ : stack_.back(); }
  const std::vector<std::string> &stack() const { return stack_; }
  bool is_in(const std::string &n) const;
  bool save_safe() const;
  void update(float dt);
  std::string last_error() const { return error_; }

  std::function<void(const std::string &from, const std::string &to)> on_changed;

  /** MainMenu, Loading, Playing (save_safe), Paused, Cutscene, GameOver, com transições típicas. */
  void add_default_states();

 private:
  bool can(const std::string &from, const std::string &to);
  std::map<std::string, StateDef> states_;
  std::map<std::string, std::set<std::string>> allowed_;
  std::vector<std::string> stack_;
  std::string error_, empty_;
};

/* -------------------------------------------------------------- Checkpoints */

struct Checkpoint {
  std::string id, scene;
  float x = 0, y = 0, z = 0, yaw_deg = 0;
  std::string spawn; /* nome do SpawnPoint da cena (opcional) */
};

class CheckpointManager {
 public:
  bool add(const Checkpoint &c); /* false: id vazio/duplicado */
  bool has(const std::string &id) const { return cps_.count(id) != 0; }
  /** Ativa (marca como alcançado e torna atual). false se desconhecido. */
  bool activate(const std::string &id);
  const Checkpoint *current() const;
  const Checkpoint *find(const std::string &id) const;
  bool reached(const std::string &id) const { return reached_.count(id) != 0; }
  int reached_count() const { return (int)reached_.size(); }
  int total() const { return (int)cps_.size(); }
  double progress() const { return cps_.empty() ? 0.0 : (double)reached_.size() / (double)cps_.size(); }
  void reset();

  std::function<void(const Checkpoint &)> on_activated;

  Value to_value() const;
  /** Ids que não existem mais no jogo são ignorados (conteúdo mudou entre versões); `ignored` os conta. */
  void from_value(const Value &v, int *ignored = nullptr);

 private:
  std::map<std::string, Checkpoint> cps_;
  std::set<std::string> reached_;
  std::string current_;
};

/* -------------------------------------------------------- Preferências (KV) */

/** Preferências do jogador do próprio jogo (volume de dicas, última cena, idioma...). Arquivo
 *  separado dos saves, mesma gravação segura. As configurações de vídeo/áudio/acessibilidade
 *  continuam no ui::SettingsStore (Módulo 5). */
class PrefsStore {
 public:
  explicit PrefsStore(int version = 1) : version_(version) {}
  void set(const std::string &key, Value v);
  const Value &get(const std::string &key) const { return data_.get(key); }
  bool has(const std::string &key) const { return data_.has(key); }
  bool dirty() const { return dirty_; }
  const Value &all() const { return data_; }

  SaveResult save(const std::string &path);
  /** Só substitui os dados se o arquivo for válido (cai para .bak). Arquivo ausente = Ok com dados padrão. */
  SaveResult load(const std::string &path);

 private:
  Value data_ = Value::object();
  int version_;
  bool dirty_ = false;
};

}  // namespace fanatic::save
