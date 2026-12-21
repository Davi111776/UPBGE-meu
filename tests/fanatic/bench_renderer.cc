// SPDX-License-Identifier: GPL-2.0-or-later
// Micro-benchmark da lógica CPU do renderer. Os números dependem da máquina:
// só valem para comparar versões NA MESMA máquina (ver docs/MODULE2_RENDERER.md).
#include <chrono>
#include <cstdio>

#include "FR_Math.h"
#include "FR_Particles.h"
#include "FR_Scene.h"
#include "FR_Water.h"

using namespace fanatic::renderer;
using Clock = std::chrono::steady_clock;

template<class F> static double ms_per_call(int reps, F f)
{
  const auto t0 = Clock::now();
  for (int i = 0; i < reps; i++) f();
  return std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / reps;
}

int main()
{
  for (int grid : {32, 64, 128}) {
    WaterParams p; p.grid = grid;
    WaterSurface w(p);
    w.add_disturbance(5, 5, 1, 0.2f);
    const double t = ms_per_call(200, [&] { w.step(1.0f / 60.0f); });
    std::printf("agua %3dx%-3d  step(16.6ms): %.4f ms  (subpassos=%d)\n", grid, grid, t, w.substeps_last_step());
  }
  for (uint32_t n : {1000u, 10000u}) {
    EmitterParams e; e.rate = 1e6f; e.max_particles = n; e.lifetime_min = e.lifetime_max = 1000.0f;
    ParticleEmitter em(e);
    em.burst(n);
    std::printf("particulas %5u  step(16.6ms): %.4f ms\n", n, ms_per_call(200, [&] { em.step(1.0f / 60.0f, {}, {}); }));
  }
  float m[16] = {};
  const float f = 1.0f / std::tan(0.5236f);
  m[0] = f; m[5] = f; m[10] = 100.1f / -99.9f; m[11] = -1; m[14] = 2 * 100.0f * 0.1f / -99.9f;
  const Frustum fr = frustum_from_view_proj(m, false);
  for (uint32_t n : {1000u, 10000u, 50000u}) {
    std::vector<RenderItem> items(n);
    for (uint32_t i = 0; i < n; i++) {
      RenderItem &it = items[i];
      it.object_id = i; it.mesh_id = i % 20; it.material_id = i % 7; it.pipeline_key = i % 3;
      const float x = static_cast<float>(i % 200) - 100, z = -static_cast<float>(i / 200) - 5;
      it.bounds = {{x, 0, z}, {x + 1, 1, z + 1}};
    }
    SceneDrawList dl;
    const double t = ms_per_call(20, [&] { dl = build_draw_list(items, fr, {0, 0, 0}, 1.0f); });
    std::printf("cena %5u objetos: culling+batching %.3f ms  (visiveis=%u, draw calls %u -> %u)\n", n, t,
                dl.stats.visible_items, dl.stats.draw_calls_unbatched, dl.stats.draw_calls_batched);
  }
}
