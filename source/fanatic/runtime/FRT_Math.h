/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Matemática mínima do Fanatic Runtime (independente de renderer/physics).
 */

#include <algorithm>
#include <cmath>

namespace fanatic::runtime {

struct Vec3 {
  float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b)
{
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(Vec3 a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalized(Vec3 a)
{
  const float l = length(a);
  return l > 1e-12f ? a * (1.0f / l) : Vec3{0.0f, 1.0f, 0.0f};
}
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

enum class Ease : unsigned char { Linear, SmoothStep, EaseIn, EaseOut };

inline float apply_ease(Ease e, float t)
{
  t = clampf(t, 0.0f, 1.0f);
  switch (e) {
    case Ease::SmoothStep: return t * t * (3.0f - 2.0f * t);
    case Ease::EaseIn: return t * t;
    case Ease::EaseOut: return 1.0f - (1.0f - t) * (1.0f - t);
    default: return t;
  }
}

}  // namespace fanatic::runtime
