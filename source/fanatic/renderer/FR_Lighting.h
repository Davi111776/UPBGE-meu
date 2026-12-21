/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Iluminação híbrida: luzes estáticas (pré-calculadas/baked) e dinâmicas.
 *
 * Neste módulo existe SÓ a seleção/orçamento de luzes dinâmicas. O cálculo de
 * lightmaps (bake) e a combinação baked+dinâmica no shader NÃO estão
 * implementados (ver docs/MODULE2_RENDERER.md).
 */

#include <cstdint>
#include <vector>

#include "FR_Math.h"
#include "FR_Quality.h"

namespace fanatic::renderer {

enum class LightType : uint8_t { Point, Spot, Directional };
enum class LightMode : uint8_t {
  Static,  /* contribui só para lightmaps; NÃO entra no orçamento dinâmico */
  Dynamic
};

struct Light {
  uint32_t id = 0;
  LightType type = LightType::Point;
  LightMode mode = LightMode::Dynamic;
  Vec3 position;
  Vec3 direction{0.0f, -1.0f, 0.0f};
  Vec3 color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float range = 10.0f;       /* ignorado em Directional */
  float spot_angle_deg = 45.0f;
  int priority = 0;          /* maior = mais importante (ex.: lanterna do jogador) */
  bool cast_shadows = false;
  bool enabled = true;
};

struct LightSelection {
  std::vector<uint32_t> dynamic;        /* ids escolhidos, do mais para o menos importante */
  std::vector<uint32_t> shadow_casters; /* subconjunto de `dynamic` */
  int rejected_by_budget = 0;           /* dinâmicas válidas que não couberam */
  int rejected_by_distance = 0;         /* além do alcance útil */
};

/** Pontuação de importância (0 = irrelevante). Exposta para testes e depuração. */
float light_score(const Light &l, Vec3 camera_pos, float max_distance);

/**
 * Escolhe as luzes dinâmicas do quadro respeitando o perfil de qualidade.
 * Determinística: empates são resolvidos pelo menor id.
 */
LightSelection select_lights(const std::vector<Light> &lights,
                             Vec3 camera_pos,
                             const QualitySettings &quality,
                             float max_distance = 200.0f);

}  // namespace fanatic::renderer
