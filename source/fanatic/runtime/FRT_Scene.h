/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Cenas, Trigger Volumes e Loading Screens do Fanatic Runtime.
 * Sem dependência de motor gráfico: o carregamento real de recursos entra por
 * `LoadTask::fn` (executado em thread própria no modo assíncrono).
 */

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "FRT_Math.h"

namespace fanatic::runtime {

/* ------------------------------------------------------------------ Triggers */

enum class TriggerShape : unsigned char { Box, Sphere };
enum class TriggerEvent : unsigned char { Enter, Stay, Exit };

struct Actor {
  std::string id;
  std::string tag; /* ex.: "player" */
  Vec3 position;
};

struct TriggerContext {
  std::string trigger_id;
  const Actor *actor = nullptr;
  TriggerEvent event = TriggerEvent::Enter;
};

struct TriggerDesc {
  std::string id;
  std::string scene; /* "" = ativo em qualquer cena */
  TriggerShape shape = TriggerShape::Box;
  Vec3 center;
  Vec3 half_extents{1, 1, 1}; /* Box */
  float radius = 1.0f;        /* Sphere */
  std::string filter_tag;     /* "" = qualquer ator */
  bool enabled = true;
  bool once = false;          /* dispara Enter uma única vez */
  float cooldown = 0.0f;      /* s entre Enters do mesmo gatilho */
  bool fire_stay = false;
  float stay_interval = 0.0f; /* 0 = todo quadro */

  /* Ações */
  std::string event_name;     /* emitido no barramento de eventos */
  std::string target_scene;   /* troca de cena/área */
  std::string spawn_point;    /* ponto de chegada na cena destino */
  bool use_loading_screen = true;
  std::string cutscene;       /* inicia cutscene */
  std::string sound;          /* som de evento (Audio) */

  std::function<bool(const TriggerContext &)> condition; /* só no Enter */
  std::function<void(const TriggerContext &)> callback;  /* chamada C++ */
};

class TriggerSystem {
 public:
  bool add(const TriggerDesc &t); /* false: id duplicado/vazio ou forma inválida */
  bool remove(const std::string &id);
  bool set_enabled(const std::string &id, bool on);
  size_t count() const { return trig_.size(); }
  bool contains_point(const TriggerDesc &t, Vec3 p) const;
  bool contains(const std::string &id, Vec3 p) const
  {
    for (const State &s : trig_) {
      if (s.desc.id == id) {
        return contains_point(s.desc, p);
      }
    }
    return false;
  }

  /**
   * Atualiza o estado de todos os atores e devolve, via `fire`, cada evento
   * (Enter/Stay/Exit) que passou por filtro, condição, once e cooldown.
   * Um ator só gera novo Enter depois de sair (evita disparo repetido).
   */
  void update(float dt,
              const std::string &current_scene,
              const std::vector<Actor> &actors,
              const std::function<void(const TriggerDesc &, const TriggerContext &)> &fire);

  /** Reinicia "once"/cooldown/ocupação (ex.: ao recarregar a cena). */
  void reset_state();

 private:
  struct State {
    TriggerDesc desc;
    std::set<std::string> inside; /* atores dentro cujo Enter foi aceito */
    std::set<std::string> rejected; /* dentro, mas Enter recusado: não re-tentar até sair */
    bool fired_once = false;
    float cooldown_left = 0.0f;
    float stay_acc = 0.0f;
  };
  std::vector<State> trig_;
};

/* ------------------------------------------------------------ Loading screen */

enum class ProgressStyle : unsigned char { None, Bar, Spinner };

struct LoadingScreenConfig {
  std::string image;        /* caminho de imagem (Módulo 5 desenha) */
  std::string animation;    /* nome de animação de UI */
  std::string text = "Carregando...";
  std::vector<std::string> tips;
  ProgressStyle progress = ProgressStyle::Bar;
  float fade_in = 0.25f, fade_out = 0.25f;
  float min_display = 0.5f; /* evita "piscar" a tela */
};

/** Estado que a UI (Módulo 5) lê para desenhar. O runtime NÃO desenha nada. */
struct LoadingScreenState {
  bool visible = false;
  float alpha = 0.0f;
  float progress = 0.0f;
  std::string text;
  std::string tip;
};

struct LoadTask {
  std::string name;
  float weight = 1.0f;
  std::function<bool()> fn; /* true = ok */
};

/** Carregador assíncrono: executa as tarefas em uma thread e expõe progresso. */
class AsyncLoader {
 public:
  AsyncLoader() = default;
  ~AsyncLoader();
  AsyncLoader(const AsyncLoader &) = delete;
  AsyncLoader &operator=(const AsyncLoader &) = delete;

  void start(std::vector<LoadTask> tasks, bool use_thread = true);
  void cancel(); /* para depois da tarefa atual e espera a thread */
  bool started() const { return started_; }
  bool done() const { return done_.load(); }
  bool failed() const { return failed_.load(); }
  float progress() const { return progress_.load(); }
  std::string error() const;

 private:
  void run(std::vector<LoadTask> tasks);
  void join();
  std::thread th_;
  std::atomic<bool> done_{false}, failed_{false}, cancel_{false};
  std::atomic<float> progress_{0.0f};
  mutable std::mutex mu_;
  std::string error_;
  bool started_ = false;
};

/* ---------------------------------------------------------------- Cenas */

struct SpawnPoint {
  std::string name;
  Vec3 position;
  float yaw_deg = 0.0f;
};

struct SceneDesc {
  std::string name;
  bool small_area = false; /* troca simples, sem tela de carregamento */
  std::vector<SpawnPoint> spawns;
  std::string default_spawn;
  std::string default_camera;
  /** Tarefas de carregamento (recursos). Vazio = nada a carregar. */
  std::function<std::vector<LoadTask>()> make_tasks;
};

enum class TransitionState : unsigned char { Idle, FadeOut, Loading, FadeIn };

class SceneManager {
 public:
  bool register_scene(const SceneDesc &s);
  bool has_scene(const std::string &n) const;
  const std::string &current_scene() const { return current_; }
  TransitionState state() const { return state_; }
  bool busy() const { return state_ != TransitionState::Idle; }

  LoadingScreenConfig loading_config;
  const LoadingScreenState &loading_state() const { return ls_; }

  /** Carrega a cena inicial imediatamente (sem tela). */
  bool load_initial(const std::string &name, const std::string &spawn = "");

  /** Pré-carrega em segundo plano; a próxima transição para ela é instantânea. */
  bool preload(const std::string &name);
  bool is_preloaded(const std::string &name) const { return pre_name_ == name && pre_ready_; }

  /**
   * Pede troca de cena. `use_loading=false` ou `small_area` → troca direta.
   * Recusa (false) se já houver transição em curso ou cena desconhecida.
   */
  bool request_transition(const std::string &name, const std::string &spawn, bool use_loading = true);

  void update(float dt);
  std::string last_error() const { return error_; }

  /** Chamado quando a cena nova fica ativa: (cena, spawn resolvido ou nullptr). */
  std::function<void(const std::string &, const SpawnPoint *)> on_scene_activated;
  std::function<void(const std::string &)> on_scene_unloaded;
  std::function<void(const std::string &)> on_load_failed;

 private:
  void activate();
  const SceneDesc *find(const std::string &n) const;

  std::unordered_map<std::string, SceneDesc> scenes_;
  std::string current_, target_, target_spawn_, error_;
  TransitionState state_ = TransitionState::Idle;
  LoadingScreenState ls_;
  float t_ = 0.0f, shown_ = 0.0f;
  size_t tip_idx_ = 0;
  AsyncLoader loader_;
  AsyncLoader pre_loader_;
  std::string pre_name_;
  bool pre_ready_ = false;
  bool pre_running_ = false;
};

}  // namespace fanatic::runtime
