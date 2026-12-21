/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Scene.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace fanatic::renderer {

int select_lod(float distance, const float *lod_distances, int lod_count, float bias)
{
  const int levels = std::min(std::max(lod_count, 1), kMaxLods);
  const float b = bias > 0.0f ? bias : 1.0f;
  int lod = 0;
  for (int i = 0; i < levels - 1; i++) {
    if (distance >= lod_distances[i] * b) {
      lod = i + 1;
    }
  }
  return lod;
}

SceneDrawList build_draw_list(const std::vector<RenderItem> &items, const Frustum &frustum,
                              Vec3 camera_pos, float lod_bias)
{
  SceneDrawList out;
  out.stats.total_items = static_cast<uint32_t>(items.size());

  using Key = std::tuple<uint64_t, uint32_t, uint32_t, int>; /* pipeline, material, mesh, lod */
  std::map<Key, DrawBatch> opaque;

  struct Tr {
    float dist;
    uint32_t object_id;
    DrawBatch batch;
  };
  std::vector<Tr> transparent;

  for (const RenderItem &it : items) {
    if (!aabb_in_frustum(frustum, it.bounds)) {
      out.stats.culled_items++;
      continue;
    }
    out.stats.visible_items++;
    const float dist = length(it.bounds.center() - camera_pos);
    const int lod = select_lod(dist, it.lod_distances, it.lod_count, lod_bias);

    if (it.transparent) {
      DrawBatch b;
      b.mesh_id = it.mesh_id;
      b.material_id = it.material_id;
      b.pipeline_key = it.pipeline_key;
      b.lod = lod;
      b.instances = {it.object_id};
      transparent.push_back({dist, it.object_id, std::move(b)});
    }
    else {
      DrawBatch &b = opaque[Key{it.pipeline_key, it.material_id, it.mesh_id, lod}];
      b.mesh_id = it.mesh_id;
      b.material_id = it.material_id;
      b.pipeline_key = it.pipeline_key;
      b.lod = lod;
      b.instances.push_back(it.object_id);
    }
  }

  for (auto &kv : opaque) {
    std::sort(kv.second.instances.begin(), kv.second.instances.end());
    out.opaque.push_back(std::move(kv.second));
  }
  /* Mais distante primeiro; empate pelo id para ser determinístico. */
  std::sort(transparent.begin(), transparent.end(), [](const Tr &a, const Tr &b) {
    return a.dist != b.dist ? a.dist > b.dist : a.object_id < b.object_id;
  });
  for (Tr &t : transparent) {
    out.transparent.push_back(std::move(t.batch));
  }

  out.stats.draw_calls_unbatched = out.stats.visible_items;
  out.stats.draw_calls_batched =
      static_cast<uint32_t>(out.opaque.size() + out.transparent.size());
  return out;
}

}  // namespace fanatic::renderer
