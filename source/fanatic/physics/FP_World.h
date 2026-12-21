/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Interface de mundo físico do Fanatic Physics. O resto da engine só fala com
 * `IPhysicsWorld`; Jolt e Bullet são backends (FP_JoltWorld / FP_BulletWorld).
 *
 * Convenções (iguais nos dois backends, verificadas por testes):
 *  - Metros, quilogramas, segundos; Y para cima; ângulos em radianos.
 *  - Simulação em passo FIXO. `step(frame_dt)` acumula tempo e executa 0..N
 *    subpassos de `fixed_dt`.
 *  - FORÇAS: `add_force*` e `add_impulse` valem só para o PRÓXIMO subpasso e
 *    são limpas depois dele. Força contínua = aplicar a cada subpasso dentro de
 *    um callback registrado com `add_pre_step_callback` (como o FixedUpdate).
 *  - Camadas: `layer` é UM bit (1<<n) e `mask` são as camadas com que colide.
 *    Dois corpos colidem se (A.layer & B.mask) && (B.layer & A.mask).
 */

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "FP_Math.h"

namespace fanatic::physics {

using BodyId = uint32_t;
using JointId = uint32_t;
constexpr BodyId kNoBody = 0;

enum class BodyType : uint8_t { Static, Dynamic, Kinematic };
enum class ShapeType : uint8_t { Box, Sphere, Capsule };

struct ShapeDesc {
  ShapeType type = ShapeType::Sphere;
  Vec3 half_extents{0.5f, 0.5f, 0.5f}; /* Box */
  float radius = 0.5f;                 /* Sphere, Capsule */
  float half_height = 0.5f;            /* Capsule: metade da parte cilíndrica, eixo Y */
};

struct BodyDesc {
  BodyType type = BodyType::Dynamic;
  ShapeDesc shape;
  Vec3 position;
  Quat rotation;
  float mass = 1.0f; /* só Dynamic */
  float friction = 0.5f;
  float restitution = 0.0f;
  float linear_damping = 0.05f;
  float angular_damping = 0.05f;
  float gravity_scale = 1.0f;
  uint32_t layer = 1u << 0;
  uint32_t mask = 0xFFFFu;
  bool lock_rotation = false; /* ex.: personagem em pé */
  bool allow_sleep = true;
  uint64_t user_data = 0;
};

struct BodyState {
  Vec3 position;
  Quat rotation;
  Vec3 linear_velocity;
  Vec3 angular_velocity;
  bool active = false; /* false = dormindo (ou estático) */
};

struct RayHit {
  bool hit = false;
  BodyId body = kNoBody;
  Vec3 point;
  Vec3 normal;
  float distance = 0.0f;
};

struct ContactEvent {
  enum class Kind : uint8_t { Begin, End };
  Kind kind = Kind::Begin;
  BodyId a = kNoBody, b = kNoBody;
  Vec3 point;   /* só em Begin */
  Vec3 normal;  /* só em Begin */
};

struct WorldConfig {
  Vec3 gravity{0.0f, -9.81f, 0.0f};
  float fixed_dt = 1.0f / 60.0f;
  int max_substeps = 4;
  int velocity_iterations = 10;
  int max_bodies = 4096;
  float sleep_velocity = 0.05f; /* m/s abaixo do qual o corpo é candidato a dormir */
  float sleep_time = 0.5f;      /* s parado antes de dormir */
  int threads = 0;              /* 0 = sem threads de trabalho (determinístico) */
};

struct WorldStats {
  uint32_t bodies = 0;
  uint32_t active_bodies = 0; /* dinâmicos/cinemáticos acordados */
  uint32_t joints = 0;
  uint32_t substeps_last_step = 0;
  double last_step_ms = 0.0;
  double avg_step_ms = 0.0; /* média móvel */
};

class IPhysicsWorld {
 public:
  virtual ~IPhysicsWorld() = default;
  virtual const char *backend_name() const = 0;
  virtual std::string backend_version() const = 0;
  virtual const WorldConfig &config() const = 0;

  virtual BodyId create_body(const BodyDesc &desc) = 0;
  virtual void destroy_body(BodyId id) = 0;
  virtual const BodyDesc *body_desc(BodyId id) const = 0;
  virtual bool get_state(BodyId id, BodyState &out) const = 0;

  virtual void set_transform(BodyId id, Vec3 pos, Quat rot) = 0; /* teleporte */
  virtual void move_kinematic(BodyId id, Vec3 pos, Quat rot, float dt) = 0;
  virtual void set_linear_velocity(BodyId id, Vec3 v) = 0;
  virtual void set_angular_velocity(BodyId id, Vec3 w) = 0;
  virtual void set_active(BodyId id, bool active) = 0;

  virtual void add_force(BodyId id, Vec3 force) = 0;
  virtual void add_force_at(BodyId id, Vec3 force, Vec3 world_point) = 0;
  virtual void add_impulse(BodyId id, Vec3 impulse) = 0;

  /** Junta esférica (ball-socket). `b == kNoBody` prende `a` ao mundo. */
  virtual JointId create_point_joint(BodyId a, BodyId b, Vec3 world_anchor) = 0;
  /** Dobradiça com limites em radianos (use -pi..pi para livre). */
  virtual JointId create_hinge_joint(BodyId a, BodyId b, Vec3 world_anchor, Vec3 axis,
                                     float min_rad, float max_rad) = 0;
  virtual void destroy_joint(JointId id) = 0;

  virtual bool raycast(Vec3 from, Vec3 to, uint32_t mask, RayHit &out) const = 0;

  /** Avança o tempo. Retorna quantos subpassos fixos foram executados. */
  virtual int step(float frame_dt) = 0;
  /** Chamado antes de CADA subpasso fixo com `fixed_dt`. */
  virtual void add_pre_step_callback(std::function<void(float)> cb) = 0;
  virtual std::vector<ContactEvent> take_events() = 0;

  virtual WorldStats stats() const = 0;
  virtual void for_each_body(
      const std::function<void(BodyId, const BodyDesc &, const BodyState &)> &fn) const = 0;
};

/**
 * Parte comum a todos os backends: registro de corpos, acumulador de tempo fixo,
 * filas de forças/impulsos, callbacks, eventos e estatísticas. O backend só
 * implementa os ganchos `do_*`.
 */
class PhysicsWorldBase : public IPhysicsWorld {
 public:
  explicit PhysicsWorldBase(const WorldConfig &cfg) : cfg_(cfg) {}

  const WorldConfig &config() const override { return cfg_; }
  BodyId create_body(const BodyDesc &desc) final;
  void destroy_body(BodyId id) final;
  const BodyDesc *body_desc(BodyId id) const final;
  bool get_state(BodyId id, BodyState &out) const final;
  void set_transform(BodyId id, Vec3 pos, Quat rot) final;
  void move_kinematic(BodyId id, Vec3 pos, Quat rot, float dt) final;
  void set_linear_velocity(BodyId id, Vec3 v) final;
  void set_angular_velocity(BodyId id, Vec3 w) final;
  void set_active(BodyId id, bool active) final;
  void add_force(BodyId id, Vec3 force) final;
  void add_force_at(BodyId id, Vec3 force, Vec3 world_point) final;
  void add_impulse(BodyId id, Vec3 impulse) final;
  JointId create_point_joint(BodyId a, BodyId b, Vec3 world_anchor) final;
  JointId create_hinge_joint(BodyId a, BodyId b, Vec3 world_anchor, Vec3 axis, float min_rad,
                             float max_rad) final;
  void destroy_joint(JointId id) final;
  int step(float frame_dt) final;
  void add_pre_step_callback(std::function<void(float)> cb) final
  {
    callbacks_.push_back(std::move(cb));
  }
  std::vector<ContactEvent> take_events() final;
  WorldStats stats() const final;
  void for_each_body(
      const std::function<void(BodyId, const BodyDesc &, const BodyState &)> &fn) const final;

 protected:
  /* Ganchos do backend. Os ids já foram validados pela base. */
  virtual bool do_create_body(BodyId id, const BodyDesc &desc) = 0;
  virtual void do_destroy_body(BodyId id) = 0;
  virtual void do_get_state(BodyId id, BodyState &out) const = 0;
  virtual void do_set_transform(BodyId id, Vec3 pos, Quat rot) = 0;
  virtual void do_move_kinematic(BodyId id, Vec3 pos, Quat rot, float dt) = 0;
  virtual void do_set_linear_velocity(BodyId id, Vec3 v) = 0;
  virtual void do_set_angular_velocity(BodyId id, Vec3 w) = 0;
  virtual void do_set_active(BodyId id, bool active) = 0;
  virtual void do_apply_force(BodyId id, Vec3 force, bool at_point, Vec3 world_point) = 0;
  virtual void do_apply_impulse(BodyId id, Vec3 impulse) = 0;
  virtual bool do_create_joint(JointId jid, BodyId a, BodyId b, Vec3 anchor, bool hinge, Vec3 axis,
                               float min_rad, float max_rad) = 0;
  virtual void do_destroy_joint(JointId jid) = 0;
  virtual void do_simulate(float dt) = 0;
  /** Eventos de contato ocorridos no último `do_simulate`. */
  virtual void do_collect_events(std::vector<ContactEvent> &out) = 0;

  WorldConfig cfg_;

 private:
  struct Pending {
    BodyId id;
    Vec3 v, point;
    int kind; /* 0 força, 1 força em ponto, 2 impulso */
  };
  BodyId next_body_ = 1;
  JointId next_joint_ = 1;
  std::unordered_map<BodyId, BodyDesc> bodies_;
  std::vector<BodyId> order_; /* ordem de criação, para iteração determinística */
  std::unordered_map<JointId, bool> joints_;
  std::vector<Pending> pending_;
  std::vector<std::function<void(float)>> callbacks_;
  std::vector<ContactEvent> events_;
  float accumulator_ = 0.0f;
  uint32_t substeps_last_ = 0;
  double last_ms_ = 0.0, avg_ms_ = 0.0;
};

}  // namespace fanatic::physics
