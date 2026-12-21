/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Geometria de depuração dos colisores (linhas), pronta para qualquer desenhista:
 * o editor (addon, via módulo `gpu` do Blender) e o runtime (renderer) usam a mesma.
 */

#include <vector>

#include "FP_World.h"

namespace fanatic::physics {

enum class DebugColor : uint8_t { Static, Dynamic, Sleeping, Kinematic };

struct DebugLine {
  Vec3 a, b;
  DebugColor color;
};

/** Contorno do colisor com transformação (caixa: 12 arestas; esfera: 3 círculos; cápsula: 2 círculos + 4 linhas + 2 arcos). */
void append_shape_lines(const ShapeDesc &shape, Vec3 pos, Quat rot, DebugColor color,
                        std::vector<DebugLine> &out, int circle_segments = 16);

/** Linhas de todos os corpos do mundo (cor por tipo/estado). */
std::vector<DebugLine> collect_debug_lines(const IPhysicsWorld &world, int circle_segments = 16);

}  // namespace fanatic::physics
