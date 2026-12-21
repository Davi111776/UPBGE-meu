/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Cordas, cabos e correntes: cápsulas em fila ligadas por juntas esféricas.
 * Funciona em qualquer backend. NÃO há rigidez de dobra (corda totalmente
 * flexível) nem limite de ângulo entre elos; "rigidez" aqui depende do número de
 * segmentos e das iterações do solver.
 */

#include <vector>

#include "FP_World.h"

namespace fanatic::physics {

struct RopeDesc {
  Vec3 start, end;
  int segments = 10;
  float segment_radius = 0.05f; /* reduzido automaticamente se maior que 40% do vão */
  float total_mass = 1.0f;
  bool pin_start = true;        /* prende a ponta inicial ao mundo */
  bool pin_end = false;         /* prende a ponta final ao mundo */
  float friction = 0.5f;
  float linear_damping = 0.1f;
  float angular_damping = 0.3f;
  /* Os segmentos não colidem entre si (mesma camada, fora da própria máscara). */
  uint32_t layer = 1u << 15;
  uint32_t mask = 0xFFFFu & ~(1u << 15);
};

struct Rope {
  std::vector<BodyId> segments;
  std::vector<JointId> joints;
  float rest_length = 0.0f;
  bool valid() const { return !segments.empty(); }
};

Rope create_rope(IPhysicsWorld &world, const RopeDesc &desc);

/** Remove juntas primeiro e depois os corpos (ordem exigida pelos backends). */
void destroy_rope(IPhysicsWorld &world, Rope &rope);

/** Comprimento atual medido pelos eixos dos segmentos (soma dos vãos entre juntas). */
float rope_current_length(const IPhysicsWorld &world, const Rope &rope);

}  // namespace fanatic::physics
