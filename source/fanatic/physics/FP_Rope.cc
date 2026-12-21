/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Rope.h"

#include <algorithm>
#include <cmath>

namespace fanatic::physics {

namespace {
/* Rotação que leva o eixo +Y para `dir` (unitário). */
Quat align_y_to(Vec3 dir)
{
  const Vec3 y{0, 1, 0};
  const float d = dot(y, dir);
  if (d > 0.99999f) return {};
  if (d < -0.99999f) return quat_from_axis_angle({1, 0, 0}, 3.14159265f);
  return quat_from_axis_angle(cross(y, dir), std::acos(d));
}
}  // namespace

Rope create_rope(IPhysicsWorld &world, const RopeDesc &d)
{
  Rope rope;
  const int n = std::max(d.segments, 1);
  const Vec3 span = d.end - d.start;
  const float len = length(span);
  if (len < 1e-4f) {
    return rope;
  }
  const Vec3 dir = span * (1.0f / len);
  const float spacing = len / static_cast<float>(n);
  const float radius = std::min(d.segment_radius, spacing * 0.4f);
  const Quat rot = align_y_to(dir);
  rope.rest_length = len;

  for (int i = 0; i < n; i++) {
    BodyDesc b;
    b.type = BodyType::Dynamic;
    b.shape.type = ShapeType::Capsule;
    b.shape.radius = radius;
    b.shape.half_height = std::max(spacing * 0.5f - radius, 1e-3f);
    b.position = d.start + dir * (spacing * (static_cast<float>(i) + 0.5f));
    b.rotation = rot;
    b.mass = d.total_mass / static_cast<float>(n);
    b.friction = d.friction;
    b.linear_damping = d.linear_damping;
    b.angular_damping = d.angular_damping;
    b.layer = d.layer;
    b.mask = d.mask;
    const BodyId id = world.create_body(b);
    if (id == kNoBody) {
      destroy_rope(world, rope);
      return Rope{};
    }
    rope.segments.push_back(id);
  }
  auto add_joint = [&](JointId j) {
    if (j == 0) return false;
    rope.joints.push_back(j);
    return true;
  };
  bool ok = true;
  if (d.pin_start) {
    ok &= add_joint(world.create_point_joint(rope.segments.front(), kNoBody, d.start));
  }
  for (int i = 0; i + 1 < n && ok; i++) {
    const Vec3 anchor = d.start + dir * (spacing * static_cast<float>(i + 1));
    ok &= add_joint(world.create_point_joint(rope.segments[i], rope.segments[i + 1], anchor));
  }
  if (ok && d.pin_end) {
    ok &= add_joint(world.create_point_joint(rope.segments.back(), kNoBody, d.end));
  }
  if (!ok) {
    destroy_rope(world, rope);
    return Rope{};
  }
  return rope;
}

void destroy_rope(IPhysicsWorld &world, Rope &rope)
{
  for (JointId j : rope.joints) world.destroy_joint(j);
  for (BodyId b : rope.segments) world.destroy_body(b);
  rope.joints.clear();
  rope.segments.clear();
}

float rope_current_length(const IPhysicsWorld &world, const Rope &rope)
{
  /* Distância entre centros consecutivos + metades dos extremos ~ aproximação:
   * usa a soma das distâncias entre centros mais um vão (um segmento). */
  if (rope.segments.size() < 2) return rope.rest_length;
  float sum = 0.0f;
  BodyState prev, cur;
  world.get_state(rope.segments[0], prev);
  for (size_t i = 1; i < rope.segments.size(); i++) {
    world.get_state(rope.segments[i], cur);
    sum += length(cur.position - prev.position);
    prev = cur;
  }
  const float spacing = rope.rest_length / static_cast<float>(rope.segments.size());
  return sum + spacing;
}

}  // namespace fanatic::physics
