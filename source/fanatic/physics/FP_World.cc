/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_World.h"

#include <algorithm>
#include <chrono>

namespace fanatic::physics {

BodyId PhysicsWorldBase::create_body(const BodyDesc &desc)
{
  if (static_cast<int>(bodies_.size()) >= cfg_.max_bodies) {
    return kNoBody;
  }
  BodyDesc d = desc;
  /* Normaliza dados inválidos em vez de passá-los ao backend. */
  if (d.type == BodyType::Dynamic && !(d.mass > 0.0f)) {
    d.mass = 1.0f;
  }
  if (d.layer == 0) {
    d.layer = 1u;
  }
  const BodyId id = next_body_++;
  if (!do_create_body(id, d)) {
    return kNoBody;
  }
  bodies_[id] = d;
  order_.push_back(id);
  return id;
}

void PhysicsWorldBase::destroy_body(BodyId id)
{
  if (!bodies_.count(id)) {
    return;
  }
  do_destroy_body(id);
  bodies_.erase(id);
  order_.erase(std::remove(order_.begin(), order_.end(), id), order_.end());
  pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                [id](const Pending &p) { return p.id == id; }),
                 pending_.end());
}

const BodyDesc *PhysicsWorldBase::body_desc(BodyId id) const
{
  auto it = bodies_.find(id);
  return it == bodies_.end() ? nullptr : &it->second;
}

bool PhysicsWorldBase::get_state(BodyId id, BodyState &out) const
{
  if (!bodies_.count(id)) {
    return false;
  }
  do_get_state(id, out);
  return true;
}

#define FP_REQUIRE_BODY(id) \
  if (!bodies_.count(id)) { \
    return; \
  }

void PhysicsWorldBase::set_transform(BodyId id, Vec3 pos, Quat rot)
{
  FP_REQUIRE_BODY(id)
  do_set_transform(id, pos, rot);
}
void PhysicsWorldBase::move_kinematic(BodyId id, Vec3 pos, Quat rot, float dt)
{
  FP_REQUIRE_BODY(id)
  do_move_kinematic(id, pos, rot, dt);
}
void PhysicsWorldBase::set_linear_velocity(BodyId id, Vec3 v)
{
  FP_REQUIRE_BODY(id)
  do_set_linear_velocity(id, v);
}
void PhysicsWorldBase::set_angular_velocity(BodyId id, Vec3 w)
{
  FP_REQUIRE_BODY(id)
  do_set_angular_velocity(id, w);
}
void PhysicsWorldBase::set_active(BodyId id, bool active)
{
  FP_REQUIRE_BODY(id)
  do_set_active(id, active);
}

void PhysicsWorldBase::add_force(BodyId id, Vec3 force)
{
  FP_REQUIRE_BODY(id)
  pending_.push_back({id, force, {}, 0});
}
void PhysicsWorldBase::add_force_at(BodyId id, Vec3 force, Vec3 world_point)
{
  FP_REQUIRE_BODY(id)
  pending_.push_back({id, force, world_point, 1});
}
void PhysicsWorldBase::add_impulse(BodyId id, Vec3 impulse)
{
  FP_REQUIRE_BODY(id)
  pending_.push_back({id, impulse, {}, 2});
}

JointId PhysicsWorldBase::create_point_joint(BodyId a, BodyId b, Vec3 anchor)
{
  if (!bodies_.count(a) || (b != kNoBody && !bodies_.count(b)) || a == b) {
    return 0;
  }
  const JointId j = next_joint_++;
  if (!do_create_joint(j, a, b, anchor, false, {}, 0, 0)) {
    return 0;
  }
  joints_[j] = true;
  return j;
}

JointId PhysicsWorldBase::create_hinge_joint(BodyId a, BodyId b, Vec3 anchor, Vec3 axis,
                                             float min_rad, float max_rad)
{
  if (!bodies_.count(a) || (b != kNoBody && !bodies_.count(b)) || a == b ||
      length(axis) < 1e-6f || min_rad > max_rad)
  {
    return 0;
  }
  const JointId j = next_joint_++;
  if (!do_create_joint(j, a, b, anchor, true, normalized(axis), min_rad, max_rad)) {
    return 0;
  }
  joints_[j] = true;
  return j;
}

void PhysicsWorldBase::destroy_joint(JointId id)
{
  if (joints_.erase(id)) {
    do_destroy_joint(id);
  }
}

int PhysicsWorldBase::step(float frame_dt)
{
  using Clock = std::chrono::steady_clock;
  const auto t0 = Clock::now();
  if (!(frame_dt > 0.0f) || !std::isfinite(frame_dt)) {
    return 0;
  }
  /* Limita o tempo acumulado: evita a "espiral da morte" quando o jogo trava. */
  accumulator_ += std::min(frame_dt, cfg_.fixed_dt * static_cast<float>(cfg_.max_substeps));
  int steps = 0;
  while (accumulator_ + 1e-6f >= cfg_.fixed_dt && steps < cfg_.max_substeps) {
    for (auto &cb : callbacks_) {
      cb(cfg_.fixed_dt);
    }
    for (const Pending &p : pending_) {
      if (!bodies_.count(p.id)) {
        continue;
      }
      if (p.kind == 2) {
        do_apply_impulse(p.id, p.v);
      }
      else {
        do_apply_force(p.id, p.v, p.kind == 1, p.point);
      }
    }
    pending_.clear();
    do_simulate(cfg_.fixed_dt);
    do_collect_events(events_);
    accumulator_ -= cfg_.fixed_dt;
    steps++;
  }
  if (accumulator_ < 0.0f) {
    accumulator_ = 0.0f;
  }
  substeps_last_ = static_cast<uint32_t>(steps);
  last_ms_ = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
  avg_ms_ = avg_ms_ == 0.0 ? last_ms_ : avg_ms_ * 0.95 + last_ms_ * 0.05;
  return steps;
}

std::vector<ContactEvent> PhysicsWorldBase::take_events()
{
  std::vector<ContactEvent> out;
  out.swap(events_);
  return out;
}

WorldStats PhysicsWorldBase::stats() const
{
  WorldStats s;
  s.bodies = static_cast<uint32_t>(bodies_.size());
  s.joints = static_cast<uint32_t>(joints_.size());
  s.substeps_last_step = substeps_last_;
  s.last_step_ms = last_ms_;
  s.avg_step_ms = avg_ms_;
  for (BodyId id : order_) {
    if (bodies_.at(id).type == BodyType::Static) {
      continue;
    }
    BodyState st;
    do_get_state(id, st);
    s.active_bodies += st.active ? 1u : 0u;
  }
  return s;
}

void PhysicsWorldBase::for_each_body(
    const std::function<void(BodyId, const BodyDesc &, const BodyState &)> &fn) const
{
  for (BodyId id : order_) {
    BodyState st;
    do_get_state(id, st);
    fn(id, bodies_.at(id), st);
  }
}

}  // namespace fanatic::physics
