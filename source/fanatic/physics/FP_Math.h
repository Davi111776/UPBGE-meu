/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Matemática mínima do Fanatic Physics. Propositalmente separada de
 * renderer/FR_Math.h para a física poder rodar sem o renderer (ex.: servidor,
 * testes). Unificar em core/ fica para o Módulo 4.
 */

#include <cmath>

namespace fanatic::physics {

struct Vec3 {
  float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator-(Vec3 a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 &operator+=(Vec3 &a, Vec3 b) { a = a + b; return a; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalized(Vec3 a)
{
  const float l = length(a);
  return l > 1e-12f ? a * (1.0f / l) : Vec3{0.0f, 0.0f, 0.0f};
}

/** Quaternion (x, y, z, w), w = parte escalar. */
struct Quat {
  float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

inline Quat operator*(Quat a, Quat b)
{
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
          a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat quat_from_axis_angle(Vec3 axis, float rad)
{
  const Vec3 n = normalized(axis);
  const float s = std::sin(rad * 0.5f);
  return {n.x * s, n.y * s, n.z * s, std::cos(rad * 0.5f)};
}
inline Vec3 rotate(Quat q, Vec3 v)
{
  const Vec3 u{q.x, q.y, q.z};
  const Vec3 t = cross(u, v) * 2.0f;
  return v + t * q.w + cross(u, t);
}

}  // namespace fanatic::physics
