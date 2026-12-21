/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Matemática mínima do Fanatic Renderer (sem dependências externas).
 * Matrizes são float[16] em ordem de coluna (m[coluna*4 + linha]), como em
 * OpenGL/Vulkan/GLM.
 */

#include <cmath>

namespace fanatic::renderer {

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
  return l > 1e-12f ? a * (1.0f / l) : Vec3{0.0f, 0.0f, 0.0f};
}

struct AABB {
  Vec3 min, max;
  Vec3 center() const { return (min + max) * 0.5f; }
};

/** Plano n·p + d = 0; "dentro" é n·p + d >= 0. */
struct Plane {
  Vec3 n;
  float d = 0.0f;
};

/** Ordem: esquerda, direita, baixo, cima, perto, longe. */
struct Frustum {
  Plane planes[6];
};

/**
 * Extrai os 6 planos de uma matriz view-projeção (método de Gribb-Hartmann).
 * \param zero_to_one_depth true para Vulkan/D3D (z de clip em [0,w]),
 *        false para OpenGL (z de clip em [-w,w]).
 */
Frustum frustum_from_view_proj(const float m[16], bool zero_to_one_depth);

/** Teste conservador: retorna false só se a caixa está totalmente fora de algum plano. */
bool aabb_in_frustum(const Frustum &f, const AABB &box);

}  // namespace fanatic::renderer
