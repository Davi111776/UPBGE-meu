/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

#include <memory>

#include "FP_World.h"

namespace fanatic::physics {

/** Disponível se compilado com FANATIC_PHYSICS_JOLT (Jolt Physics, MIT). */
std::unique_ptr<IPhysicsWorld> make_jolt_world(const WorldConfig &cfg);

/** Disponível se compilado com FANATIC_PHYSICS_BULLET (Bullet do UPBGE, zlib). */
std::unique_ptr<IPhysicsWorld> make_bullet_world(const WorldConfig &cfg);

}  // namespace fanatic::physics
