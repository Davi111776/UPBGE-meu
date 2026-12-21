/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Perfis de custo da física (Desktop/Mobile/Low/Custom) e simulação seletiva.
 *
 * ATENÇÃO: os números dos perfis são PONTOS DE PARTIDA, não foram medidos no seu
 * PC nem no Galaxy A15. Calibrar com o profiler (Módulo 8).
 */

#include <unordered_set>

#include "FP_World.h"

namespace fanatic::physics {

enum class PhysicsProfile : uint8_t { Desktop, Mobile, Low, Custom };

struct PhysicsQuality {
  PhysicsProfile profile = PhysicsProfile::Desktop;
  float fixed_dt = 1.0f / 60.0f;
  int max_substeps = 4;
  int velocity_iterations = 10;
  int max_bodies = 4096;
  int cloth_max_particles = 1024;   /* por tecido */
  int cloth_substeps = 6;
  int cloth_iterations = 4;
  int softbody_max_particles = 162;
  float sim_distance = 60.0f;       /* corpos além disso podem ser congelados */
};

PhysicsQuality make_physics_quality(PhysicsProfile p);

/** Aplica o perfil sobre uma configuração de mundo (mantém gravidade e sono). */
WorldConfig apply_quality(WorldConfig base, const PhysicsQuality &q);

/**
 * Simulação seletiva: congela (dorme) corpos dinâmicos longe do foco (câmera/jogador)
 * e acorda quando o foco se aproxima (histerese evita liga/desliga na borda).
 * Por padrão só congela corpos já quase parados; `freeze_moving` congela também os
 * que estão em movimento (zerando a velocidade) — eles "param no ar".
 */
class SelectiveSimulation {
 public:
  SelectiveSimulation(IPhysicsWorld &world, float sim_distance, float hysteresis = 5.0f,
                      bool freeze_moving = false)
      : world_(world), dist_(sim_distance), hyst_(hysteresis), freeze_moving_(freeze_moving) {}

  void keep_always_active(BodyId id) { always_.insert(id); }
  /** Chame a cada N quadros (custo O(corpos)). */
  void update(Vec3 focus);
  size_t frozen_count() const { return frozen_.size(); }

 private:
  IPhysicsWorld &world_;
  float dist_, hyst_;
  bool freeze_moving_;
  std::unordered_set<BodyId> frozen_, always_;
};

}  // namespace fanatic::physics
