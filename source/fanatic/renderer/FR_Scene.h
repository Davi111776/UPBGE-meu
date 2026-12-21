/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Culling por frustum, escolha de LOD e agrupamento (batching/instancing) de
 * draw calls. Oclusão (occlusion culling) e impostors NÃO estão implementados.
 */

#include <cstdint>
#include <vector>

#include "FR_Math.h"

namespace fanatic::renderer {

constexpr int kMaxLods = 4;

struct RenderItem {
  uint32_t object_id = 0;
  uint32_t mesh_id = 0;
  uint32_t material_id = 0;
  uint64_t pipeline_key = 0;
  AABB bounds;
  bool transparent = false;
  /* LOD 0 é o mais detalhado. `lod_count` níveis; lod_distances[i] é a distância a
   * partir da qual se passa do nível i para i+1 (lod_count-1 valores usados). */
  int lod_count = 1;
  float lod_distances[kMaxLods] = {0, 0, 0, 0};
};

/** Escolhe o LOD pela distância; `bias` < 1 troca para LODs menores mais cedo. */
int select_lod(float distance, const float *lod_distances, int lod_count, float bias);

struct DrawBatch {
  uint32_t mesh_id = 0;
  uint32_t material_id = 0;
  uint64_t pipeline_key = 0;
  int lod = 0;
  std::vector<uint32_t> instances; /* object_id de cada instância */
};

struct SceneStats {
  uint32_t total_items = 0;
  uint32_t visible_items = 0;
  uint32_t culled_items = 0;
  uint32_t draw_calls_unbatched = 0; /* um por objeto visível */
  uint32_t draw_calls_batched = 0;   /* depois de instancing + transparentes */
};

struct SceneDrawList {
  std::vector<DrawBatch> opaque;               /* ordenado por pipeline, material, mesh, lod */
  std::vector<DrawBatch> transparent;          /* uma instância por batch, de trás p/ frente */
  SceneStats stats;
};

SceneDrawList build_draw_list(const std::vector<RenderItem> &items, const Frustum &frustum,
                              Vec3 camera_pos, float lod_bias);

}  // namespace fanatic::renderer
