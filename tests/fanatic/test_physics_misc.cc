// SPDX-License-Identifier: GPL-2.0-or-later
// Testes curtos de perfis, linhas de depuracao e vento (sem backend de fisica).
#include <cstdio>
#include "FP_Debug.h"
#include "FP_Forces.h"
#include "FP_Quality.h"
using namespace fanatic::physics;
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if (!(c)) { bad++; std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
int main()
{
  const PhysicsQuality d = make_physics_quality(PhysicsProfile::Desktop), m = make_physics_quality(PhysicsProfile::Mobile),
                       l = make_physics_quality(PhysicsProfile::Low);
  CHECK(d.max_bodies > m.max_bodies && m.max_bodies > l.max_bodies);
  CHECK(d.cloth_max_particles > m.cloth_max_particles && m.cloth_max_particles > l.cloth_max_particles);
  WorldConfig c = apply_quality(WorldConfig{}, m);
  CHECK(c.max_substeps == 3 && c.gravity.y < -9.0f);
  std::vector<DebugLine> lines;
  ShapeDesc box; box.type = ShapeType::Box;
  append_shape_lines(box, {}, {}, DebugColor::Static, lines);
  CHECK(lines.size() == 12);
  lines.clear();
  ShapeDesc sph; sph.type = ShapeType::Sphere;
  append_shape_lines(sph, {}, {}, DebugColor::Dynamic, lines, 16);
  CHECK(lines.size() == 48);
  WindDesc wd; wd.direction = {0, 0, 1}; wd.speed = 5.0f; wd.gust_amplitude = 0.5f;
  WindField w(wd);
  w.add_zone({{10, 0, 0}, 2.0f, {0, 3, 0}});
  CHECK(w.velocity_at({0, 0, 0}, 0.0f).z > 0.0f);
  CHECK(w.velocity_at({10, 0, 0}, 0.0f).y == 3.0f);   /* centro da zona */
  CHECK(w.velocity_at({50, 0, 0}, 0.0f).y == 0.0f);   /* fora */
  std::printf("%s: %d verificacoes, %d falhas\n", bad ? "FALHOU" : "OK", n, bad);
  return bad ? 1 : 0;
}
