/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Grafo de passes do Fanatic Renderer: decide QUAIS passes rodam e em que ordem,
 * a partir do perfil de qualidade. Não contém shaders: os efeitos em si
 * (bloom, SSR, etc.) NÃO estão implementados neste módulo.
 */

#include <vector>

#include "FR_Quality.h"

namespace fanatic::renderer {

enum class PassId : uint8_t {
  DepthPrepass,
  ShadowMaps,
  Opaque,
  Decals,
  AmbientOcclusion,
  SSR,
  Transparent,
  Volumetric,
  GodRays,
  DepthOfField,
  Bloom,
  GhostFlare,
  Outline,
  Composite,
  Count_
};

const char *pass_name(PassId p);

/** Passes que `p` exige que já tenham rodado. */
std::vector<PassId> pass_requirements(PassId p);

/**
 * Lista de passes do quadro, em ordem de execução. Passes de que outros dependem
 * (ex.: DepthPrepass para SSR/AO/DOF) são incluídos automaticamente.
 */
std::vector<PassId> build_pass_order(const QualitySettings &q);

/** Verifica se a ordem respeita todas as dependências. */
bool validate_pass_order(const std::vector<PassId> &order);

enum class FogMode : uint8_t { Linear, Exp, Exp2 };

/**
 * Fator de névoa em [0,1] (0 = sem névoa, 1 = névoa total) por distância.
 * Referência em CPU para conferir os shaders. `density` vale para Exp/Exp2;
 * `start`/`end` para Linear.
 */
float fog_factor(FogMode mode, float distance, float density, float start, float end);

}  // namespace fanatic::renderer
