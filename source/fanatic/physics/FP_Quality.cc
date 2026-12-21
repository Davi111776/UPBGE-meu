/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Quality.h"

#include <vector>

namespace fanatic::physics {

PhysicsQuality make_physics_quality(PhysicsProfile p)
{
  PhysicsQuality q;
  q.profile = p;
  switch (p) {
    case PhysicsProfile::Desktop:
    case PhysicsProfile::Custom:
      break;
    case PhysicsProfile::Mobile:
      q.fixed_dt = 1.0f / 45.0f;
      q.max_substeps = 3;
      q.velocity_iterations = 8;
      q.max_bodies = 1024;
      q.cloth_max_particles = 400;
      q.cloth_substeps = 4;
      q.cloth_iterations = 3;
      q.softbody_max_particles = 42;
      q.sim_distance = 35.0f;
      break;
    case PhysicsProfile::Low:
      q.fixed_dt = 1.0f / 30.0f;
      q.max_substeps = 2;
      q.velocity_iterations = 6;
      q.max_bodies = 512;
      q.cloth_max_particles = 144;
      q.cloth_substeps = 3;
      q.cloth_iterations = 3;
      q.softbody_max_particles = 12;
      q.sim_distance = 20.0f;
      break;
  }
  return q;
}

WorldConfig apply_quality(WorldConfig base, const PhysicsQuality &q)
{
  base.fixed_dt = q.fixed_dt;
  base.max_substeps = q.max_substeps;
  base.velocity_iterations = q.velocity_iterations;
  base.max_bodies = q.max_bodies;
  return base;
}

void SelectiveSimulation::update(Vec3 focus)
{
  struct Todo { BodyId id; bool freeze; };
  std::vector<Todo> todo;
  world_.for_each_body([&](BodyId id, const BodyDesc &d, const BodyState &s) {
    if (d.type != BodyType::Dynamic || always_.count(id)) return;
    const float dist = length(s.position - focus);
    const bool frozen = frozen_.count(id) != 0;
    if (!frozen && dist > dist_ && s.active) {
      const bool slow = length(s.linear_velocity) < 0.5f;
      if (slow || freeze_moving_) todo.push_back({id, true});
    }
    else if (frozen && dist < dist_ - hyst_) {
      todo.push_back({id, false});
    }
  });
  /* Aplica depois da iteração (os callbacks não podem mexer no registro em uso). */
  for (const Todo &t : todo) {
    if (t.freeze) {
      if (freeze_moving_) {
        world_.set_linear_velocity(t.id, {});
        world_.set_angular_velocity(t.id, {});
      }
      world_.set_active(t.id, false);
      frozen_.insert(t.id);
    }
    else {
      world_.set_active(t.id, true);
      frozen_.erase(t.id);
    }
  }
}

}  // namespace fanatic::physics
