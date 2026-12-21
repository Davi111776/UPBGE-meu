/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Quality.h"

namespace fanatic::renderer {

QualitySettings make_settings(QualityProfile profile)
{
  QualitySettings s;
  s.profile = profile;
  switch (profile) {
    case QualityProfile::Low:
      s.effect_mask = effect_bit(Effect::Fog);
      s.max_dynamic_lights = 4;
      s.max_shadow_casters = 1;
      s.max_particles_scene = 500;
      s.max_particles_per_emitter = 100;
      s.ssr_quality = 0;
      s.shadow_map_size = 512;
      s.water_grid_size = 32;
      s.texture_max_resolution = 512;
      s.lod_bias = 0.6f;
      break;
    case QualityProfile::Medium:
    case QualityProfile::Custom:
      s.effect_mask = effect_bit(Effect::Fog) | effect_bit(Effect::Bloom) |
                      effect_bit(Effect::GodRays) | effect_bit(Effect::LightCookie) |
                      effect_bit(Effect::DynamicShadows) | effect_bit(Effect::Outline);
      s.max_dynamic_lights = 8;
      s.max_shadow_casters = 2;
      s.max_particles_scene = 2000;
      s.max_particles_per_emitter = 300;
      s.ssr_quality = 1;
      s.shadow_map_size = 1024;
      s.water_grid_size = 64;
      s.texture_max_resolution = 1024;
      s.lod_bias = 1.0f;
      break;
    case QualityProfile::High:
      s.effect_mask = (1u << static_cast<uint32_t>(Effect::Count_)) - 1u;
      s.max_dynamic_lights = 16;
      s.max_shadow_casters = 4;
      s.max_particles_scene = 10000;
      s.max_particles_per_emitter = 1000;
      s.ssr_quality = 3;
      s.shadow_map_size = 2048;
      s.water_grid_size = 128;
      s.texture_max_resolution = 2048;
      s.lod_bias = 1.5f;
      break;
  }
  return s;
}

void set_effect(QualitySettings &s, Effect e, bool enabled)
{
  if (enabled) {
    s.effect_mask |= effect_bit(e);
  }
  else {
    s.effect_mask &= ~effect_bit(e);
  }
  s.profile = QualityProfile::Custom;
}

const char *effect_name(Effect e)
{
  switch (e) {
    case Effect::Bloom: return "Bloom";
    case Effect::GhostFlare: return "GhostFlare";
    case Effect::GodRays: return "GodRays";
    case Effect::Fog: return "Fog";
    case Effect::Volumetric: return "Volumetric";
    case Effect::LightCookie: return "LightCookie";
    case Effect::SSR: return "SSR";
    case Effect::AmbientOcclusion: return "AmbientOcclusion";
    case Effect::DepthOfField: return "DepthOfField";
    case Effect::Outline: return "Outline";
    case Effect::Decals: return "Decals";
    case Effect::DynamicShadows: return "DynamicShadows";
    default: return "?";
  }
}

}  // namespace fanatic::renderer
