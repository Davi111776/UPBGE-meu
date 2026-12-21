/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Descrição de material PBR do Fanatic Renderer e validação independente do
 * Blender. A conversão a partir dos nós do Blender é trabalho do Módulo 7
 * (Runtime Compatibility Checker); aqui só existe o lado do runtime.
 */

#include <cstdint>
#include <string>
#include <vector>

#include "FR_Math.h"

namespace fanatic::renderer {

enum class AlphaMode : uint8_t { Opaque, Clip, Blend, Dither };
enum class MaterialKind : uint8_t { Standard, Glass, Water, Emissive, Translucent };
enum class Severity : uint8_t { Info, Warning, Error };

struct MaterialDesc {
  std::string name;
  Vec3 base_color{1.0f, 1.0f, 1.0f};
  float alpha = 1.0f;
  float roughness = 0.5f;
  float metallic = 0.0f;
  Vec3 emission{0.0f, 0.0f, 0.0f};
  float emission_strength = 0.0f;
  AlphaMode alpha_mode = AlphaMode::Opaque;
  float alpha_cutoff = 0.5f; /* usado só em Clip */
  bool two_sided = false;
  MaterialKind kind = MaterialKind::Standard;
  /* Índices de textura no gerenciador de recursos; -1 = sem textura. */
  int32_t base_color_tex = -1;
  int32_t normal_tex = -1;
  int32_t metallic_roughness_tex = -1;
  int32_t emission_tex = -1;
};

struct MaterialIssue {
  Severity severity;
  std::string message;
};

std::vector<MaterialIssue> validate_material(const MaterialDesc &m);

/** Só Error impede o uso do material. */
bool material_is_usable(const std::vector<MaterialIssue> &issues);

/** Chave 64-bit dos campos que mudam o estado do pipeline (agrupa draw calls). */
uint64_t pipeline_key(const MaterialDesc &m);

/** Materiais com mistura de alpha precisam ser desenhados de trás para frente. */
inline bool needs_depth_sorting(const MaterialDesc &m)
{
  return m.alpha_mode == AlphaMode::Blend;
}

}  // namespace fanatic::renderer
