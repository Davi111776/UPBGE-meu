/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Vento e flutuação (buoyancy). Funções que aplicam forças a corpos de qualquer
 * backend; devem ser chamadas dentro de `add_pre_step_callback` (a cada subpasso).
 * O campo de vento também serve a tecidos (FP_Cloth) e a partículas.
 */

#include <functional>
#include <vector>

#include "FP_World.h"

namespace fanatic::physics {

struct WindZone {
  Vec3 center;
  float radius = 1.0f;
  Vec3 velocity; /* velocidade do ar somada dentro da zona (com queda suave na borda) */
};

struct WindDesc {
  Vec3 direction{1.0f, 0.0f, 0.0f};
  float speed = 0.0f;           /* m/s */
  float gust_amplitude = 0.0f;  /* fração da velocidade (0..1) */
  float gust_frequency = 0.5f;  /* Hz */
};

class WindField {
 public:
  WindField() = default;
  explicit WindField(const WindDesc &d) : desc_(d) {}
  void set_desc(const WindDesc &d) { desc_ = d; }
  void add_zone(const WindZone &z) { zones_.push_back(z); }
  void clear_zones() { zones_.clear(); }
  /** Velocidade do ar em `p` no instante `t` (s). Determinística. */
  Vec3 velocity_at(Vec3 p, float t) const;

 private:
  WindDesc desc_;
  std::vector<WindZone> zones_;
};

/**
 * Arrasto do vento em um corpo: F = k * |v_rel| * v_rel, com v_rel = vento - v.
 * `k` = 0,5 * densidade_do_ar * Cd * área (o chamador escolhe). A força é limitada
 * para nunca acelerar o corpo além da velocidade do vento num subpasso.
 */
void apply_wind_drag(IPhysicsWorld &world, BodyId id, const WindField &wind, float time, float k,
                     float dt);

/** Altura da superfície da água em (x, z) do mundo; retorne um valor muito baixo se não há água. */
using WaterHeightFn = std::function<float(float x, float z)>;

struct BuoyancyParams {
  float fluid_density = 1000.0f; /* kg/m³ */
  float linear_drag = 2.0f;      /* 1/s, proporcional à fração submersa */
  float angular_drag = 1.0f;     /* 1/s */
  int samples_per_axis = 6;      /* pontos de amostragem por eixo (custo n³) */
};

/** Volume do colisor (m³). */
float shape_volume(const ShapeDesc &s);

/**
 * Empuxo de Arquimedes por amostragem de pontos dentro do colisor: cada ponto
 * submerso gera uma força ρ·g·dV para cima aplicada no próprio ponto (gera
 * torque de endireitar). Retorna a fração submersa (0..1).
 */
float apply_buoyancy(IPhysicsWorld &world, BodyId id, const WaterHeightFn &water,
                     const BuoyancyParams &params, float dt);

}  // namespace fanatic::physics
