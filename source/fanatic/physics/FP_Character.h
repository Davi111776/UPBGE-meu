/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Character Controller sobre corpo dinâmico: cápsula em pé (rotação travada, atrito
 * zero), velocidade horizontal controlada por aceleração, pulo e detecção de chão
 * por raio. Empurra objetos dinâmicos de verdade (é um corpo físico).
 *
 * NÃO implementado: subir degraus, "colar" no chão em descidas, plataformas móveis
 * com herança de velocidade, empurrão limitado por massa (o personagem sempre
 * mantém a velocidade pedida), ladeiras acima do limite apenas deslizam.
 */

#include <memory>

#include "FP_World.h"

namespace fanatic::physics {

struct CharacterDesc {
  Vec3 position;
  float radius = 0.35f;
  float half_height = 0.55f; /* parte cilíndrica; altura total = 2*(half_height+radius) */
  float mass = 70.0f;
  float move_speed = 4.0f;   /* m/s */
  float acceleration = 30.0f;/* m/s² no chão */
  float air_control = 0.3f;  /* fração da aceleração no ar */
  float jump_speed = 5.0f;   /* m/s */
  float ground_probe = 0.12f;/* tolerância abaixo dos pés (m) */
  float max_slope_deg = 50.0f;
  uint32_t layer = 1u << 14;
  uint32_t mask = 0xFFFFu;
};

class CharacterController {
 public:
  CharacterController(IPhysicsWorld &world, const CharacterDesc &desc);
  ~CharacterController();
  CharacterController(const CharacterController &) = delete;
  CharacterController &operator=(const CharacterController &) = delete;

  /** Direção desejada no plano XZ (comprimento <= 1). Mantém-se até a próxima chamada. */
  void set_move_input(Vec3 direction);
  /** Pede um pulo; só ocorre se estiver no chão no próximo subpasso. */
  void jump();

  BodyId body() const;
  bool grounded() const;
  Vec3 position() const;
  Vec3 velocity() const;

 private:
  struct State;
  std::shared_ptr<State> s_;
};

}  // namespace fanatic::physics
