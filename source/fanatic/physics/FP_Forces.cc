/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Forces.h"

#include <algorithm>
#include <cmath>

namespace fanatic::physics {

namespace {
constexpr float kPi = 3.14159265358979f;
}

Vec3 WindField::velocity_at(Vec3 p, float t) const
{
  Vec3 v{};
  const Vec3 dir = normalized(desc_.direction);
  if (desc_.speed != 0.0f) {
    /* A rajada tem fase diferente por posição para o vento não "pulsar" igual em todo lugar. */
    const float phase = 0.37f * (p.x + p.z);
    const float gust = 1.0f + desc_.gust_amplitude *
                                  std::sin(2.0f * kPi * desc_.gust_frequency * t + phase);
    v = dir * (desc_.speed * std::max(gust, 0.0f));
  }
  for (const WindZone &z : zones_) {
    const float d = length(p - z.center);
    if (d < z.radius && z.radius > 0.0f) {
      const float f = 1.0f - d / z.radius;
      v += z.velocity * f;
    }
  }
  return v;
}

void apply_wind_drag(IPhysicsWorld &world, BodyId id, const WindField &wind, float time, float k,
                     float dt)
{
  BodyState s;
  const BodyDesc *d = world.body_desc(id);
  if (!d || d->type != BodyType::Dynamic || !world.get_state(id, s)) return;
  const Vec3 rel = wind.velocity_at(s.position, time) - s.linear_velocity;
  const float speed = length(rel);
  if (speed < 1e-4f) return;
  float mag = k * speed * speed;
  const float max_mag = d->mass * speed / std::max(dt, 1e-6f); /* não passar da velocidade do vento */
  mag = std::min(mag, max_mag);
  world.add_force(id, rel * (mag / speed));
}

float shape_volume(const ShapeDesc &s)
{
  switch (s.type) {
    case ShapeType::Box:
      return 8.0f * s.half_extents.x * s.half_extents.y * s.half_extents.z;
    case ShapeType::Sphere:
      return 4.0f / 3.0f * kPi * s.radius * s.radius * s.radius;
    case ShapeType::Capsule:
      return kPi * s.radius * s.radius * 2.0f * s.half_height +
             4.0f / 3.0f * kPi * s.radius * s.radius * s.radius;
  }
  return 0.0f;
}

namespace {
bool inside_shape(const ShapeDesc &s, Vec3 p)
{
  switch (s.type) {
    case ShapeType::Box: return true;
    case ShapeType::Sphere: return length(p) <= s.radius;
    case ShapeType::Capsule: {
      const float cy = std::min(std::max(p.y, -s.half_height), s.half_height);
      return length(p - Vec3{0, cy, 0}) <= s.radius;
    }
  }
  return false;
}
Vec3 local_extent(const ShapeDesc &s)
{
  switch (s.type) {
    case ShapeType::Box: return s.half_extents;
    case ShapeType::Sphere: return {s.radius, s.radius, s.radius};
    case ShapeType::Capsule: return {s.radius, s.half_height + s.radius, s.radius};
  }
  return {};
}
}  // namespace

float apply_buoyancy(IPhysicsWorld &world, BodyId id, const WaterHeightFn &water,
                     const BuoyancyParams &prm, float dt)
{
  const BodyDesc *d = world.body_desc(id);
  BodyState st;
  if (!d || d->type != BodyType::Dynamic || !world.get_state(id, st)) return 0.0f;
  const int n = std::max(prm.samples_per_axis, 2);
  const Vec3 ext = local_extent(d->shape);

  /* 1) Pontos de amostragem dentro do colisor (centros de células). */
  struct Sample { Vec3 world; bool wet; };
  std::vector<Sample> pts;
  pts.reserve(static_cast<size_t>(n) * n * n);
  for (int k = 0; k < n; k++)
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        const Vec3 local{ext.x * (2.0f * (i + 0.5f) / n - 1.0f),
                         ext.y * (2.0f * (j + 0.5f) / n - 1.0f),
                         ext.z * (2.0f * (k + 0.5f) / n - 1.0f)};
        if (!inside_shape(d->shape, local)) continue;
        const Vec3 w = st.position + rotate(st.rotation, local);
        pts.push_back({w, w.y < water(w.x, w.z)});
      }
  if (pts.empty()) return 0.0f;

  /* 2) Cada ponto submerso empurra para cima com sua parcela do volume. */
  const float dv = shape_volume(d->shape) / static_cast<float>(pts.size());
  const float g = length(world.config().gravity) * d->gravity_scale;
  size_t wet = 0;
  for (const Sample &s : pts) {
    if (!s.wet) continue;
    wet++;
    world.add_force_at(id, Vec3{0, 1, 0} * (prm.fluid_density * g * dv), s.world);
  }
  const float frac = static_cast<float>(wet) / static_cast<float>(pts.size());

  /* 3) Arrasto da água proporcional à fração submersa (estabiliza a flutuação). */
  if (frac > 0.0f) {
    world.add_force(id, st.linear_velocity * (-prm.linear_drag * frac * d->mass));
    const float k = std::max(0.0f, 1.0f - prm.angular_drag * frac * dt);
    world.set_angular_velocity(id, st.angular_velocity * k);
  }
  return frac;
}

}  // namespace fanatic::physics
