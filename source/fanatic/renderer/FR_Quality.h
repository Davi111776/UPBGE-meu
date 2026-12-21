/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Perfis de qualidade e ativação individual de efeitos.
 *
 * ATENÇÃO: os valores dos perfis Low/Medium/High são PONTOS DE PARTIDA, não foram
 * calibrados em hardware real. Devem ser ajustados com medições (Módulo 8).
 */

#include <cstdint>

namespace fanatic::renderer {

enum class QualityProfile : uint8_t { Low, Medium, High, Custom };

enum class Effect : uint8_t {
  Bloom,
  GhostFlare,
  GodRays,
  Fog,
  Volumetric,
  LightCookie,
  SSR,
  AmbientOcclusion,
  DepthOfField,
  Outline,
  Decals,
  DynamicShadows,
  Count_
};

constexpr uint32_t effect_bit(Effect e) { return 1u << static_cast<uint32_t>(e); }

struct QualitySettings {
  QualityProfile profile = QualityProfile::Medium;
  uint32_t effect_mask = 0;
  int max_dynamic_lights = 8;
  int max_shadow_casters = 2;
  int max_particles_scene = 2000;
  int max_particles_per_emitter = 300;
  int ssr_quality = 1;      /* 0 = desligado, 1..3 = crescente */
  int shadow_map_size = 1024;
  int water_grid_size = 64; /* N x N células da superfície interativa */
  int texture_max_resolution = 1024;
  float lod_bias = 1.0f;    /* multiplica as distâncias de troca de LOD */
};

QualitySettings make_settings(QualityProfile profile);

inline bool effect_enabled(const QualitySettings &s, Effect e)
{
  return (s.effect_mask & effect_bit(e)) != 0;
}

/** Liga/desliga um efeito e marca o perfil como Custom. */
void set_effect(QualitySettings &s, Effect e, bool enabled);

const char *effect_name(Effect e);

}  // namespace fanatic::renderer
