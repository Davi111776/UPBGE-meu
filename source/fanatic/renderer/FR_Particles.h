/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Sistema de partículas em CPU (simulação + coleta de instâncias para o renderer).
 * Decisão CPU/GPU/híbrido continua aberta; esta é a implementação de referência.
 */

#include <cstdint>
#include <vector>

#include "FR_Math.h"

namespace fanatic::renderer {

struct EmitterParams {
  float rate = 10.0f;              /* partículas por segundo (emissão contínua) */
  float lifetime_min = 1.0f, lifetime_max = 2.0f;
  float speed_min = 1.0f, speed_max = 2.0f;
  Vec3 direction{0.0f, 1.0f, 0.0f};
  float cone_angle_deg = 0.0f;     /* 0 = reto; 180 = todas as direções */
  Vec3 gravity{0.0f, -9.81f, 0.0f};
  float wind_influence = 1.0f;     /* 0 = ignora vento/zonas */
  float size_start = 0.1f, size_end = 0.1f;
  float rotation_speed = 0.0f;     /* rad/s */
  float color_start[4] = {1, 1, 1, 1};
  float color_end[4] = {1, 1, 1, 0};
  uint32_t max_particles = 256;
  bool local_space = false;        /* true: partículas seguem o emissor */
  uint32_t seed = 1;
};

struct ForceZone {
  Vec3 center;
  float radius = 1.0f;
  Vec3 acceleration;               /* m/s² aplicada dentro da esfera */
};

struct ParticleInstance {          /* dados prontos para upload/instancing */
  Vec3 position;                   /* sempre em espaço do mundo */
  float size;
  float rotation;
  float color[4];
};

enum class EmitterState : uint8_t { Playing, Paused, Stopped };

class ParticleEmitter {
 public:
  explicit ParticleEmitter(const EmitterParams &params);

  void set_origin(Vec3 world_position) { origin_ = world_position; }
  Vec3 origin() const { return origin_; }

  void play() { state_ = EmitterState::Playing; }
  void pause() { state_ = EmitterState::Paused; }       /* congela tudo */
  void stop() { state_ = EmitterState::Stopped; }       /* não emite; as vivas terminam */
  void restart();                                       /* limpa e volta a emitir */

  /** Emissão por evento. Respeita `max_particles` e o orçamento restante. */
  uint32_t burst(uint32_t count, uint32_t scene_budget_remaining = 0xFFFFFFFFu);

  /** Avança a simulação. Retorna quantas partículas nasceram neste passo. */
  uint32_t step(float dt, Vec3 wind, const std::vector<ForceZone> &zones,
                uint32_t scene_budget_remaining = 0xFFFFFFFFu);

  size_t count() const { return particles_.size(); }
  EmitterState state() const { return state_; }
  std::vector<ParticleInstance> gather() const;

 private:
  struct Particle {
    Vec3 pos, vel;
    float age, life, rot;
  };
  uint32_t spawn(uint32_t n);
  float rand01();
  Vec3 random_direction();

  EmitterParams p_;
  EmitterState state_ = EmitterState::Playing;
  Vec3 origin_;
  float accumulator_ = 0.0f;
  uint32_t rng_;
  std::vector<Particle> particles_;
};

/** Reúne emissores e aplica o limite global de partículas da cena. */
class ParticleSystem {
 public:
  explicit ParticleSystem(uint32_t scene_max_particles) : scene_max_(scene_max_particles) {}

  size_t add_emitter(const EmitterParams &params);
  ParticleEmitter &emitter(size_t id) { return emitters_[id]; }
  void set_wind(Vec3 w) { wind_ = w; }
  void add_zone(const ForceZone &z) { zones_.push_back(z); }
  void step(float dt);
  size_t total_count() const;

 private:
  uint32_t scene_max_;
  Vec3 wind_;
  std::vector<ForceZone> zones_;
  std::vector<ParticleEmitter> emitters_;
};

}  // namespace fanatic::renderer
