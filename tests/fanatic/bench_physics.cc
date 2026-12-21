// SPDX-License-Identifier: GPL-2.0-or-later
// Comparativo Jolt x Bullet com cenas idênticas. Os tempos dependem da máquina:
// valem só para comparar backends/versões NA MESMA máquina (1 thread).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "FP_Backends.h"
#include "FP_Rope.h"

using namespace fanatic::physics;
using Factory = std::unique_ptr<IPhysicsWorld> (*)(const WorldConfig &);
static const float DT = 1.0f / 60.0f;
using Clock = std::chrono::steady_clock;

static double time_steps(IPhysicsWorld &w, int n)
{
  const auto t0 = Clock::now();
  for (int i = 0; i < n; i++) w.step(DT);
  return std::chrono::duration<double, std::milli>(Clock::now() - t0).count() / n;
}

static void floor_box(IPhysicsWorld &w)
{
  BodyDesc d;
  d.type = BodyType::Static;
  d.shape.type = ShapeType::Box;
  d.shape.half_extents = {100, 0.5f, 100};
  d.position = {0, -0.5f, 0};
  w.create_body(d);
}

static void scene_boxes(const char *name, Factory f, int side)
{
  WorldConfig c;
  c.max_bodies = 20000;
  auto w = f(c);
  floor_box(*w);
  std::vector<BodyId> ids;
  for (int k = 0; k < side; k++)
    for (int j = 0; j < side; j++)
      for (int i = 0; i < side; i++) {
        BodyDesc d;
        d.shape.type = (i + j + k) % 2 ? ShapeType::Box : ShapeType::Sphere;
        d.shape.half_extents = {0.25f, 0.25f, 0.25f};
        d.shape.radius = 0.25f;
        d.position = {(i - side / 2) * 0.62f, 0.5f + k * 0.62f, (j - side / 2) * 0.62f};
        d.friction = 0.5f;
        ids.push_back(w->create_body(d));
      }
  const double fall = time_steps(*w, 120);           /* queda e primeiro impacto */
  const double pile = time_steps(*w, 240);           /* pilha se acomodando */
  const uint32_t act_mid = w->stats().active_bodies;
  time_steps(*w, 600);                                /* mais 10 s */
  const double rest = time_steps(*w, 60);
  int fell = 0;
  float top = 0;
  for (BodyId id : ids) {
    BodyState s;
    w->get_state(id, s);
    fell += s.position.y < -0.3f;
    top = std::max(top, s.position.y);
  }
  std::printf("%-7s %5d corpos | queda %.3f ms | pilha %.3f ms | repouso %.3f ms | ativos 6s=%u fim=%u | atravessaram=%d\n", name,
              side * side * side, fall, pile, rest, act_mid, w->stats().active_bodies, fell);
}

static void scene_stack(const char *name, Factory f, int n)
{
  auto w = f({});
  floor_box(*w);
  std::vector<BodyId> ids;
  for (int i = 0; i < n; i++) {
    BodyDesc d;
    d.shape.type = ShapeType::Box;
    d.shape.half_extents = {0.5f, 0.5f, 0.5f};
    d.position = {0, 0.5f + i * 1.002f, 0};
    d.friction = 0.6f;
    ids.push_back(w->create_body(d));
  }
  for (int i = 0; i < 900; i++) w->step(DT);
  float drift = 0;
  BodyState top;
  for (BodyId id : ids) {
    BodyState s;
    w->get_state(id, s);
    drift = std::max(drift, std::sqrt(s.position.x * s.position.x + s.position.z * s.position.z));
    top = s;
  }
  std::printf("%-7s pilha de %2d caixas, 15 s: deriva lateral max %.3f m, topo em y=%.2f (esperado %.2f)\n", name, n, drift,
              top.position.y, 0.5f + (n - 1) * 1.0f);
}

static void scene_ropes(const char *name, Factory f, int ropes, int segs)
{
  WorldConfig c;
  c.max_bodies = 20000;
  auto w = f(c);
  std::vector<Rope> rs;
  for (int r = 0; r < ropes; r++) {
    RopeDesc d;
    d.start = {r * 0.5f, 8, 0};
    d.end = {r * 0.5f + 6, 8, 0};
    d.segments = segs;
    rs.push_back(create_rope(*w, d));
  }
  const double swing = time_steps(*w, 180);
  time_steps(*w, 600);
  const double calm = time_steps(*w, 60);
  float worst = 0;
  for (const Rope &r : rs) worst = std::max(worst, rope_current_length(*w, r) / 6.0f);
  std::printf("%-7s %3d cordas x %2d seg (%4d corpos) | balanço %.3f ms | calmo %.3f ms | maior alongamento %.0f%%\n", name, ropes,
              segs, ropes * segs, swing, calm, (worst - 1.0f) * 100.0f);
}

int main()
{
  for (auto &p : {std::make_pair("jolt", make_jolt_world), std::make_pair("bullet", make_bullet_world)}) {
    scene_boxes(p.first, p.second, 8);
    scene_boxes(p.first, p.second, 12);
    scene_stack(p.first, p.second, 10);
    scene_ropes(p.first, p.second, 20, 16);
  }
}
