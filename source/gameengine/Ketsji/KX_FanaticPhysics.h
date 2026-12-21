/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Fanatic Physics ligada aos objetos da cena: corpos, sólidos, cordas, vento e
 * água. É um mundo Bullet separado da física do UPBGE (um não enxerga o outro).
 */

#include <memory>
#include <string>
#include <vector>

#include "FP_Forces.h"
#include "FP_Rope.h"
#include "FP_World.h"

class KX_Scene;
class KX_GameObject;

class KX_FanaticPhysics {
 public:
  void build(KX_Scene *scene);
  /** `running` = false (pausa) só redesenha as cordas. */
  void update(KX_Scene *scene, float dt, bool running);

 private:
  struct Link {
    KX_GameObject *object;
    fanatic::physics::BodyId body;
  };
  struct Water {
    float x, y, half_x, half_y, top, density;
  };
  void add_body(KX_GameObject *obj, bool dynamic);
  void apply_forces(float dt);

  std::unique_ptr<fanatic::physics::IPhysicsWorld> world_;
  std::vector<Link> bodies_, solids_;
  std::vector<fanatic::physics::Rope> ropes_;
  std::vector<Water> waters_;
  fanatic::physics::WindField wind_;
  bool has_wind_ = false;
  float time_ = 0.0f;
};
