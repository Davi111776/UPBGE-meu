/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Character.h"

#include <algorithm>
#include <cmath>

namespace fanatic::physics {

struct CharacterController::State {
  IPhysicsWorld *world = nullptr;
  CharacterDesc desc;
  BodyId body = kNoBody;
  Vec3 input;
  bool jump_requested = false;
  bool grounded = false;
  bool alive = true;
};

CharacterController::CharacterController(IPhysicsWorld &world, const CharacterDesc &desc)
    : s_(std::make_shared<State>())
{
  s_->world = &world;
  s_->desc = desc;
  BodyDesc b;
  b.type = BodyType::Dynamic;
  b.shape.type = ShapeType::Capsule;
  b.shape.radius = desc.radius;
  b.shape.half_height = desc.half_height;
  b.position = desc.position;
  b.mass = desc.mass;
  b.friction = 0.0f;           /* desliza em paredes em vez de grudar */
  b.restitution = 0.0f;
  b.linear_damping = 0.0f;
  b.angular_damping = 0.0f;
  b.lock_rotation = true;
  b.allow_sleep = false;
  b.layer = desc.layer;
  b.mask = desc.mask;
  s_->body = world.create_body(b);

  std::weak_ptr<State> weak = s_;
  world.add_pre_step_callback([weak](float dt) {
    auto s = weak.lock();
    if (!s || !s->alive || s->body == kNoBody) return;
    IPhysicsWorld &w = *s->world;
    BodyState st;
    if (!w.get_state(s->body, st)) return;
    const CharacterDesc &d = s->desc;

    /* Chão: raio dos pés para baixo, ignorando a própria camada. */
    const float foot = d.half_height + d.radius;
    RayHit hit;
    const bool any = w.raycast(st.position, st.position - Vec3{0, foot + d.ground_probe, 0},
                               0xFFFFu & ~d.layer, hit);
    const float min_ny = std::cos(d.max_slope_deg * 3.14159265f / 180.0f);
    s->grounded = any && hit.normal.y >= min_ny;

    /* Velocidade horizontal: aproxima do desejado com aceleração limitada. */
    Vec3 want{s->input.x * d.move_speed, 0.0f, s->input.z * d.move_speed};
    if (length(want) > d.move_speed) want = normalized(want) * d.move_speed;
    const Vec3 cur{st.linear_velocity.x, 0.0f, st.linear_velocity.z};
    const float accel = d.acceleration * (s->grounded ? 1.0f : d.air_control);
    Vec3 diff = want - cur;
    const float maxd = accel * dt;
    const float dl = length(diff);
    if (dl > maxd) diff = diff * (maxd / dl);
    Vec3 v = st.linear_velocity;
    v.x = cur.x + diff.x;
    v.z = cur.z + diff.z;
    if (s->jump_requested && s->grounded) {
      v.y = d.jump_speed;
    }
    s->jump_requested = false;
    w.set_linear_velocity(s->body, v);
  });
}

CharacterController::~CharacterController()
{
  s_->alive = false; /* o callback do mundo vira no-op */
  if (s_->body != kNoBody) s_->world->destroy_body(s_->body);
}

void CharacterController::set_move_input(Vec3 direction)
{
  s_->input = {direction.x, 0.0f, direction.z};
}
void CharacterController::jump() { s_->jump_requested = true; }
BodyId CharacterController::body() const { return s_->body; }
bool CharacterController::grounded() const { return s_->grounded; }
Vec3 CharacterController::position() const
{
  BodyState st;
  s_->world->get_state(s_->body, st);
  return st.position;
}
Vec3 CharacterController::velocity() const
{
  BodyState st;
  s_->world->get_state(s_->body, st);
  return st.linear_velocity;
}

}  // namespace fanatic::physics
