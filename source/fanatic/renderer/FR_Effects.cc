/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Effects.h"

#include <algorithm>
#include <cmath>

namespace fanatic::renderer {

const char *pass_name(PassId p)
{
  switch (p) {
    case PassId::DepthPrepass: return "DepthPrepass";
    case PassId::ShadowMaps: return "ShadowMaps";
    case PassId::Opaque: return "Opaque";
    case PassId::Decals: return "Decals";
    case PassId::AmbientOcclusion: return "AmbientOcclusion";
    case PassId::SSR: return "SSR";
    case PassId::Transparent: return "Transparent";
    case PassId::Volumetric: return "Volumetric";
    case PassId::GodRays: return "GodRays";
    case PassId::DepthOfField: return "DepthOfField";
    case PassId::Bloom: return "Bloom";
    case PassId::GhostFlare: return "GhostFlare";
    case PassId::Outline: return "Outline";
    case PassId::Composite: return "Composite";
    default: return "?";
  }
}

std::vector<PassId> pass_requirements(PassId p)
{
  switch (p) {
    case PassId::Decals:
    case PassId::AmbientOcclusion:
    case PassId::GodRays:
    case PassId::DepthOfField:
    case PassId::Outline:
      return {PassId::DepthPrepass, PassId::Opaque};
    case PassId::SSR:
      return {PassId::DepthPrepass, PassId::Opaque};
    case PassId::Volumetric:
      return {PassId::DepthPrepass, PassId::Opaque};
    case PassId::Transparent:
    case PassId::Bloom:
    case PassId::GhostFlare:
    case PassId::Composite:
      return {PassId::Opaque};
    default:
      return {};
  }
}

namespace {
bool wanted(PassId p, const QualitySettings &q)
{
  switch (p) {
    case PassId::DepthPrepass: return false; /* só entra por dependência */
    case PassId::ShadowMaps:
      return effect_enabled(q, Effect::DynamicShadows) && q.max_shadow_casters > 0;
    case PassId::Opaque:
    case PassId::Transparent:
    case PassId::Composite:
      return true;
    case PassId::Decals: return effect_enabled(q, Effect::Decals);
    case PassId::AmbientOcclusion: return effect_enabled(q, Effect::AmbientOcclusion);
    case PassId::SSR: return effect_enabled(q, Effect::SSR) && q.ssr_quality > 0;
    case PassId::Volumetric: return effect_enabled(q, Effect::Volumetric);
    case PassId::GodRays: return effect_enabled(q, Effect::GodRays);
    case PassId::DepthOfField: return effect_enabled(q, Effect::DepthOfField);
    case PassId::Bloom: return effect_enabled(q, Effect::Bloom);
    case PassId::GhostFlare: return effect_enabled(q, Effect::GhostFlare);
    case PassId::Outline: return effect_enabled(q, Effect::Outline);
    default: return false;
  }
}
}  // namespace

std::vector<PassId> build_pass_order(const QualitySettings &q)
{
  bool include[static_cast<int>(PassId::Count_)] = {};
  for (int i = 0; i < static_cast<int>(PassId::Count_); i++) {
    const PassId p = static_cast<PassId>(i);
    if (wanted(p, q)) {
      include[i] = true;
      for (PassId dep : pass_requirements(p)) {
        include[static_cast<int>(dep)] = true;
      }
    }
  }
  /* A ordem canônica é a própria ordem do enum. */
  std::vector<PassId> order;
  for (int i = 0; i < static_cast<int>(PassId::Count_); i++) {
    if (include[i]) {
      order.push_back(static_cast<PassId>(i));
    }
  }
  return order;
}

bool validate_pass_order(const std::vector<PassId> &order)
{
  std::vector<PassId> seen;
  for (PassId p : order) {
    for (PassId dep : pass_requirements(p)) {
      if (std::find(seen.begin(), seen.end(), dep) == seen.end()) {
        return false;
      }
    }
    seen.push_back(p);
  }
  return true;
}

float fog_factor(FogMode mode, float distance, float density, float start, float end)
{
  float f = 0.0f;
  switch (mode) {
    case FogMode::Linear:
      f = end > start ? (distance - start) / (end - start) : (distance >= end ? 1.0f : 0.0f);
      break;
    case FogMode::Exp:
      f = 1.0f - std::exp(-std::max(distance, 0.0f) * density);
      break;
    case FogMode::Exp2: {
      const float x = std::max(distance, 0.0f) * density;
      f = 1.0f - std::exp(-x * x);
      break;
    }
  }
  return std::min(std::max(f, 0.0f), 1.0f);
}

}  // namespace fanatic::renderer
