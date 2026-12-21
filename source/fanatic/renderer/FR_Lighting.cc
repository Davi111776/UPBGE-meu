/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Lighting.h"

#include <algorithm>

namespace fanatic::renderer {

float light_score(const Light &l, Vec3 camera_pos, float max_distance)
{
  if (!l.enabled || l.mode != LightMode::Dynamic || l.intensity <= 0.0f) {
    return 0.0f;
  }
  const float prio = 1000.0f * static_cast<float>(std::max(l.priority, 0) + 1);
  if (l.type == LightType::Directional) {
    /* Sol/lua: não depende de distância; fica acima de luzes locais de mesma prioridade. */
    return prio * 10.0f + l.intensity;
  }
  const float d = length(l.position - camera_pos);
  if (d - l.range > max_distance) {
    return 0.0f; /* esfera de influência totalmente além do alcance útil */
  }
  const float influence = l.intensity * l.range * l.range / (1.0f + d * d);
  return prio + influence;
}

LightSelection select_lights(const std::vector<Light> &lights,
                             Vec3 camera_pos,
                             const QualitySettings &quality,
                             float max_distance)
{
  struct Scored {
    float score;
    uint32_t id;
    bool shadows;
  };
  LightSelection out;
  std::vector<Scored> candidates;
  candidates.reserve(lights.size());

  for (const Light &l : lights) {
    if (!l.enabled || l.mode != LightMode::Dynamic || l.intensity <= 0.0f) {
      continue; /* desligada ou estática: nunca conta como dinâmica */
    }
    const float s = light_score(l, camera_pos, max_distance);
    if (s <= 0.0f) {
      out.rejected_by_distance++;
      continue;
    }
    candidates.push_back({s, l.id, l.cast_shadows});
  }

  std::sort(candidates.begin(), candidates.end(), [](const Scored &a, const Scored &b) {
    return a.score != b.score ? a.score > b.score : a.id < b.id;
  });

  const size_t budget = static_cast<size_t>(std::max(quality.max_dynamic_lights, 0));
  const size_t shadow_budget =
      effect_enabled(quality, Effect::DynamicShadows) ?
          static_cast<size_t>(std::max(quality.max_shadow_casters, 0)) :
          0u;

  for (size_t i = 0; i < candidates.size(); i++) {
    if (out.dynamic.size() >= budget) {
      out.rejected_by_budget = static_cast<int>(candidates.size() - i);
      break;
    }
    out.dynamic.push_back(candidates[i].id);
    if (candidates[i].shadows && out.shadow_casters.size() < shadow_budget) {
      out.shadow_casters.push_back(candidates[i].id);
    }
  }
  return out;
}

}  // namespace fanatic::renderer
