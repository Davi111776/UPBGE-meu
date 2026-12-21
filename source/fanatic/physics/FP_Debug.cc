/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Debug.h"

#include <cmath>

namespace fanatic::physics {

namespace {
constexpr float kPi = 3.14159265358979f;

/* Círculo no plano gerado por (u, v) centrado em c. */
void circle(Vec3 c, Vec3 u, Vec3 v, float r, int seg, float a0, float a1, Quat q, Vec3 pos,
            DebugColor col, std::vector<DebugLine> &out)
{
  Vec3 prev{};
  for (int i = 0; i <= seg; i++) {
    const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(seg);
    const Vec3 p = pos + rotate(q, c + u * (std::cos(a) * r) + v * (std::sin(a) * r));
    if (i > 0) out.push_back({prev, p, col});
    prev = p;
  }
}
}  // namespace

void append_shape_lines(const ShapeDesc &s, Vec3 pos, Quat q, DebugColor col,
                        std::vector<DebugLine> &out, int seg)
{
  seg = seg < 4 ? 4 : seg;
  const Vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
  switch (s.type) {
    case ShapeType::Box: {
      const Vec3 h = s.half_extents;
      Vec3 c[8];
      for (int i = 0; i < 8; i++) {
        c[i] = pos + rotate(q, {(i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z});
      }
      for (int i = 0; i < 8; i++)
        for (int bit = 1; bit <= 4; bit <<= 1)
          if (!(i & bit)) out.push_back({c[i], c[i | bit], col});
      break;
    }
    case ShapeType::Sphere:
      circle({}, X, Y, s.radius, seg, 0, 2 * kPi, q, pos, col, out);
      circle({}, X, Z, s.radius, seg, 0, 2 * kPi, q, pos, col, out);
      circle({}, Y, Z, s.radius, seg, 0, 2 * kPi, q, pos, col, out);
      break;
    case ShapeType::Capsule: {
      const float h = s.half_height, r = s.radius;
      circle({0, h, 0}, X, Z, r, seg, 0, 2 * kPi, q, pos, col, out);
      circle({0, -h, 0}, X, Z, r, seg, 0, 2 * kPi, q, pos, col, out);
      for (const Vec3 &d : {X, Z, -X, -Z}) {
        out.push_back({pos + rotate(q, Vec3{0, h, 0} + d * r), pos + rotate(q, Vec3{0, -h, 0} + d * r), col});
      }
      /* Tampas: semicírculos nos planos XY e ZY. */
      circle({0, h, 0}, X, Y, r, seg, 0, kPi, q, pos, col, out);
      circle({0, -h, 0}, X, Y, r, seg, kPi, 2 * kPi, q, pos, col, out);
      circle({0, h, 0}, Z, Y, r, seg, 0, kPi, q, pos, col, out);
      circle({0, -h, 0}, Z, Y, r, seg, kPi, 2 * kPi, q, pos, col, out);
      break;
    }
  }
}

std::vector<DebugLine> collect_debug_lines(const IPhysicsWorld &world, int seg)
{
  std::vector<DebugLine> out;
  world.for_each_body([&](BodyId, const BodyDesc &d, const BodyState &s) {
    DebugColor col = DebugColor::Dynamic;
    if (d.type == BodyType::Static) col = DebugColor::Static;
    else if (d.type == BodyType::Kinematic) col = DebugColor::Kinematic;
    else if (!s.active) col = DebugColor::Sleeping;
    append_shape_lines(d.shape, s.position, s.rotation, col, out, seg);
  });
  return out;
}

}  // namespace fanatic::physics
