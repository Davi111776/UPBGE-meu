/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Particles.h"

#include <algorithm>
#include <cmath>

namespace fanatic::renderer {

namespace {
constexpr float kPi = 3.14159265358979f;
}

ParticleEmitter::ParticleEmitter(const EmitterParams &params)
    : p_(params), rng_(params.seed ? params.seed : 1u)
{
  particles_.reserve(p_.max_particles);
}

float ParticleEmitter::rand01()
{
  /* xorshift32: determinístico e suficiente para efeitos visuais. */
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return static_cast<float>(rng_ >> 8) * (1.0f / 16777216.0f);
}

Vec3 ParticleEmitter::random_direction()
{
  const Vec3 axis = normalized(p_.direction);
  if (p_.cone_angle_deg <= 0.0f || length(axis) == 0.0f) {
    return length(axis) == 0.0f ? Vec3{0, 1, 0} : axis;
  }
  const float max_a = std::min(p_.cone_angle_deg, 180.0f) * kPi / 180.0f;
  /* Uniforme em ângulo sólido dentro do cone. */
  const float cos_t = 1.0f - rand01() * (1.0f - std::cos(max_a));
  const float sin_t = std::sqrt(std::max(0.0f, 1.0f - cos_t * cos_t));
  const float phi = 2.0f * kPi * rand01();
  const Vec3 helper = std::fabs(axis.y) < 0.99f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
  const Vec3 u = normalized(cross(helper, axis));
  const Vec3 v = cross(axis, u);
  return u * (sin_t * std::cos(phi)) + v * (sin_t * std::sin(phi)) + axis * cos_t;
}

uint32_t ParticleEmitter::spawn(uint32_t n)
{
  uint32_t made = 0;
  for (; made < n && particles_.size() < p_.max_particles; made++) {
    Particle q;
    const float speed = p_.speed_min + (p_.speed_max - p_.speed_min) * rand01();
    q.vel = random_direction() * speed;
    q.pos = p_.local_space ? Vec3{0, 0, 0} : origin_;
    q.age = 0.0f;
    q.life = p_.lifetime_min + (p_.lifetime_max - p_.lifetime_min) * rand01();
    q.rot = 0.0f;
    particles_.push_back(q);
  }
  return made;
}

void ParticleEmitter::restart()
{
  particles_.clear();
  accumulator_ = 0.0f;
  rng_ = p_.seed ? p_.seed : 1u;
  state_ = EmitterState::Playing;
}

uint32_t ParticleEmitter::burst(uint32_t count, uint32_t scene_budget_remaining)
{
  return spawn(std::min(count, scene_budget_remaining));
}

uint32_t ParticleEmitter::step(float dt, Vec3 wind, const std::vector<ForceZone> &zones,
                               uint32_t scene_budget_remaining)
{
  if (state_ == EmitterState::Paused || !(dt > 0.0f)) {
    return 0;
  }
  /* 1) Simula as vivas. */
  for (Particle &q : particles_) {
    Vec3 acc = p_.gravity;
    if (p_.wind_influence != 0.0f) {
      acc = acc + wind * p_.wind_influence;
      const Vec3 world_pos = p_.local_space ? q.pos + origin_ : q.pos;
      for (const ForceZone &z : zones) {
        if (length(world_pos - z.center) <= z.radius) {
          acc = acc + z.acceleration * p_.wind_influence;
        }
      }
    }
    q.vel = q.vel + acc * dt;
    q.pos = q.pos + q.vel * dt;
    q.rot += p_.rotation_speed * dt;
    q.age += dt;
  }
  particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
                                  [](const Particle &q) { return q.age >= q.life; }),
                   particles_.end());

  /* 2) Emite novas (só se estiver tocando). */
  uint32_t born = 0;
  if (state_ == EmitterState::Playing && p_.rate > 0.0f) {
    accumulator_ += p_.rate * dt;
    const uint32_t want = static_cast<uint32_t>(accumulator_);
    accumulator_ -= static_cast<float>(want);
    born = spawn(std::min(want, scene_budget_remaining));
  }
  return born;
}

std::vector<ParticleInstance> ParticleEmitter::gather() const
{
  std::vector<ParticleInstance> out;
  out.reserve(particles_.size());
  for (const Particle &q : particles_) {
    const float t = q.life > 0.0f ? std::min(q.age / q.life, 1.0f) : 1.0f;
    ParticleInstance in;
    in.position = p_.local_space ? q.pos + origin_ : q.pos;
    in.size = p_.size_start + (p_.size_end - p_.size_start) * t;
    in.rotation = q.rot;
    for (int c = 0; c < 4; c++) {
      in.color[c] = p_.color_start[c] + (p_.color_end[c] - p_.color_start[c]) * t;
    }
    out.push_back(in);
  }
  return out;
}

size_t ParticleSystem::add_emitter(const EmitterParams &params)
{
  emitters_.emplace_back(params);
  return emitters_.size() - 1;
}

size_t ParticleSystem::total_count() const
{
  size_t n = 0;
  for (const ParticleEmitter &e : emitters_) {
    n += e.count();
  }
  return n;
}

void ParticleSystem::step(float dt)
{
  for (ParticleEmitter &e : emitters_) {
    const size_t used = total_count();
    const uint32_t remaining = used >= scene_max_ ? 0u : static_cast<uint32_t>(scene_max_ - used);
    e.step(dt, wind_, zones_, remaining);
  }
}

}  // namespace fanatic::renderer
