// SPDX-License-Identifier: GPL-2.0-or-later
// Testes do Fanatic Physics. A MESMA bateria roda em cada backend compilado
// (Jolt: FANATIC_PHYSICS_JOLT, Bullet: FANATIC_PHYSICS_BULLET).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>

#include "FP_Backends.h"
#include "FP_Character.h"
#include "FP_Forces.h"
#include "FP_Rope.h"

using namespace fanatic::physics;

static int g_fail = 0, g_checks = 0;
static std::string g_ctx;
#define CHECK(cond) \
  do { \
    g_checks++; \
    if (!(cond)) { \
      g_fail++; \
      std::printf("FALHOU [%s] %s:%d: %s\n", g_ctx.c_str(), __FILE__, __LINE__, #cond); \
    } \
  } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

using Factory = std::unique_ptr<IPhysicsWorld> (*)(const WorldConfig &);
static const float DT = 1.0f / 60.0f;

static void run(IPhysicsWorld &w, float seconds)
{
  const int n = static_cast<int>(seconds / DT + 0.5f);
  for (int i = 0; i < n; i++) w.step(DT);
}
static BodyState st(const IPhysicsWorld &w, BodyId id)
{
  BodyState s;
  w.get_state(id, s);
  return s;
}
static BodyId floor_box(IPhysicsWorld &w, float half = 50.0f, uint32_t layer = 1u << 1, uint32_t mask = 0xFFFF,
                        Vec3 at = {0, -0.5f, 0})
{
  BodyDesc d;
  d.type = BodyType::Static;
  d.shape.type = ShapeType::Box;
  d.shape.half_extents = {half, 0.5f, half};
  d.position = at;
  d.friction = 0.6f;
  d.layer = layer;
  d.mask = mask;
  return w.create_body(d);
}
static BodyDesc ball(Vec3 p, float r = 0.5f, float mass = 1.0f)
{
  BodyDesc d;
  d.shape.type = ShapeType::Sphere;
  d.shape.radius = r;
  d.position = p;
  d.mass = mass;
  return d;
}
static BodyDesc box(Vec3 p, float h = 0.5f, float mass = 1.0f)
{
  BodyDesc d;
  d.shape.type = ShapeType::Box;
  d.shape.half_extents = {h, h, h};
  d.position = p;
  d.mass = mass;
  return d;
}

static void t_free_fall(Factory f)
{
  auto w = f({});
  BodyDesc d = ball({0, 10, 0}, 0.25f);
  d.linear_damping = 0;
  const BodyId b = w->create_body(d);
  run(*w, 1.0f);
  NEAR(st(*w, b).position.y, 5.1, 0.15);        /* 10 - g t²/2 ~ 5,1 */
  NEAR(st(*w, b).linear_velocity.y, -9.81, 0.3);
}

static void t_rest_and_sleep(Factory f)
{
  auto w = f({});
  floor_box(*w);
  const BodyId b = w->create_body(box({0, 3, 0}));
  run(*w, 4.0f);
  NEAR(st(*w, b).position.y, 0.5, 0.04);
  run(*w, 3.0f);
  CHECK(!st(*w, b).active);                     /* dormiu */
  CHECK(w->stats().active_bodies == 0);
}

static void t_restitution(Factory f)
{
  for (float e : {0.9f, 0.0f}) {
    auto w = f({});
    floor_box(*w);
    BodyDesc d = ball({0, 5, 0});
    d.restitution = e;
    d.linear_damping = 0;
    const BodyId b = w->create_body(d);
    float lowest = 1e9f, rebound = 0;
    bool hit = false;
    for (int i = 0; i < 240; i++) {
      w->step(DT);
      const float y = st(*w, b).position.y;
      if (!hit && st(*w, b).linear_velocity.y > 0.1f) hit = true; /* subindo = já quicou */
      if (hit) rebound = std::max(rebound, y);
      lowest = std::min(lowest, y);
    }
    if (e > 0.5f) CHECK(rebound > 3.0f);        /* ~ 0,5 + 4,5*0,81 = 4,1 */
    else CHECK(rebound < 0.8f);
  }
}

static void t_friction_slope(Factory f)
{
  for (float mu : {0.9f, 0.05f}) {
    auto w = f({});
    const float th = 0.349066f; /* 20° */
    const Quat q = quat_from_axis_angle({0, 0, 1}, th);
    BodyDesc s;
    s.type = BodyType::Static;
    s.shape.type = ShapeType::Box;
    s.shape.half_extents = {10, 0.25f, 10};
    s.rotation = q;
    s.friction = mu;
    w->create_body(s);
    const Vec3 n = rotate(q, {0, 1, 0});
    BodyDesc d = box(n * 0.52f, 0.25f);
    d.rotation = q;
    d.friction = mu;
    const BodyId b = w->create_body(d);
    const Vec3 p0 = st(*w, b).position;
    run(*w, 3.0f);
    const float moved = length(st(*w, b).position - p0);
    if (mu > 0.5f) CHECK(moved < 0.3f);
    else CHECK(moved > 3.0f);
  }
}

static void t_stack(Factory f)
{
  auto w = f({});
  floor_box(*w);
  std::vector<BodyId> ids;
  for (int i = 0; i < 5; i++) {
    BodyDesc d = box({0, 0.5f + i * 1.002f, 0});
    d.friction = 0.6f;
    ids.push_back(w->create_body(d));
  }
  run(*w, 6.0f);
  for (BodyId id : ids) {
    const BodyState s = st(*w, id);
    CHECK(std::fabs(s.position.x) < 0.08f && std::fabs(s.position.z) < 0.08f);
  }
  NEAR(st(*w, ids.back()).position.y, 4.5, 0.2);
}

static void t_layers(Factory f)
{
  auto w = f({});
  floor_box(*w, 50.0f, 1u << 1, 0xFFFF);
  const BodyId a = [&] { BodyDesc d = ball({0, 3, 0}); d.layer = 1u << 2; d.mask = 1u << 2; return w->create_body(d); }();
  const BodyId b = [&] { BodyDesc d = ball({5, 3, 0}); d.layer = 1u << 3; d.mask = 0xFFFF; return w->create_body(d); }();
  /* Assimetria: o chão 2 não aceita a camada 5, mesmo que o corpo aceite o chão. */
  floor_box(*w, 5.0f, 1u << 1, 0xFFFF & ~(1u << 5), {200, -0.5f, 0});
  const BodyId c = [&] { BodyDesc d = ball({200, 3, 0}); d.layer = 1u << 5; d.mask = 0xFFFF; return w->create_body(d); }();
  run(*w, 3.0f);
  CHECK(st(*w, a).position.y < -5.0f);          /* máscara não inclui o chão */
  NEAR(st(*w, b).position.y, 0.5, 0.06);        /* colide */
  CHECK(st(*w, c).position.y < -5.0f);          /* o outro lado recusa */
}

static void t_events(Factory f)
{
  auto w = f({});
  const BodyId fl = floor_box(*w);
  BodyDesc d = ball({0, 2, 0});
  d.restitution = 0;
  const BodyId b = w->create_body(d);
  bool begin = false, end = false;
  for (int i = 0; i < 180; i++) {
    w->step(DT);
    for (const ContactEvent &e : w->take_events()) {
      const bool pair = (e.a == b && e.b == fl) || (e.a == fl && e.b == b);
      if (pair && e.kind == ContactEvent::Kind::Begin) {
        begin = true;
        CHECK(std::fabs(e.normal.y) > 0.9f);
      }
    }
  }
  CHECK(begin);
  w->add_impulse(b, {0, 20, 0});               /* sai do chão */
  for (int i = 0; i < 30; i++) {
    w->step(DT);
    for (const ContactEvent &e : w->take_events()) {
      const bool pair = (e.a == b && e.b == fl) || (e.a == fl && e.b == b);
      if (pair && e.kind == ContactEvent::Kind::End) end = true;
    }
  }
  CHECK(end);
}

static void t_kinematic(Factory f)
{
  auto w = f({});
  BodyDesc p;
  p.type = BodyType::Kinematic;
  p.shape.type = ShapeType::Box;
  p.shape.half_extents = {3, 0.25f, 3};
  p.position = {0, 0.25f, 0};
  p.friction = 0.9f;
  const BodyId plat = w->create_body(p);
  BodyDesc d = box({0, 0.75f, 0}, 0.25f);
  d.friction = 0.9f;
  const BodyId b = w->create_body(d);
  run(*w, 0.5f);
  Vec3 pos = {0, 0.25f, 0};
  for (int i = 0; i < 180; i++) {
    pos.x += 1.0f * DT;
    w->move_kinematic(plat, pos, {}, DT);
    w->step(DT);
  }
  NEAR(st(*w, plat).position.x, 3.0, 0.1);
  CHECK(st(*w, b).position.x > 1.8f);           /* foi carregada pela plataforma */
}

static void t_joints(Factory f)
{
  { /* pêndulo */
    WorldConfig c;
    auto w = f(c);
    BodyDesc d = ball({2, 5, 0}, 0.2f);
    d.linear_damping = 0;
    d.angular_damping = 0;
    const BodyId b = w->create_body(d);
    CHECK(w->create_point_joint(b, kNoBody, {0, 5, 0}) != 0);
    float miny = 1e9f, maxdev = 0;
    for (int i = 0; i < 240; i++) {
      w->step(DT);
      const Vec3 p = st(*w, b).position;
      miny = std::min(miny, p.y);
      maxdev = std::max(maxdev, std::fabs(length(p - Vec3{0, 5, 0}) - 2.0f));
    }
    CHECK(miny < 3.4f);                         /* desce ~ 2 m */
    CHECK(maxdev < 0.1f);                       /* o comprimento se mantém */
  }
  { /* dobradiça com limites */
    auto w = f({});
    BodyDesc d = box({1, 2, 0}, 0.5f);
    d.shape.half_extents = {1.0f, 0.5f, 0.1f};
    d.gravity_scale = 0;
    d.linear_damping = 0.2f;
    d.angular_damping = 0.2f;
    const BodyId b = w->create_body(d);
    CHECK(w->create_hinge_joint(b, kNoBody, {0, 2, 0}, {0, 1, 0}, -0.5f, 0.5f) != 0);
    for (int i = 0; i < 20; i++) {
      w->add_impulse(b, {0, 0, 3});             /* empurra a porta */
      run(*w, 0.1f);
    }
    const BodyState s = st(*w, b);
    const float yaw = 2.0f * std::atan2(s.rotation.y, s.rotation.w);
    CHECK(std::fabs(yaw) <= 0.6f);              /* respeitou o limite (~0,5) */
    CHECK(std::fabs(yaw) > 0.3f);               /* e chegou perto dele */
    NEAR(length(s.position - Vec3{0, 2, 0}), 1.0, 0.1);
  }
}

static void t_raycast(Factory f)
{
  auto w = f({});
  const BodyId fl = floor_box(*w, 50.0f, 1u << 1);
  RayHit h;
  CHECK(w->raycast({0, 5, 0}, {0, -5, 0}, 0xFFFF, h));
  NEAR(h.distance, 5.0, 0.03);
  NEAR(h.point.y, 0.0, 0.03);
  NEAR(h.normal.y, 1.0, 0.02);
  CHECK(h.body == fl);
  CHECK(!w->raycast({0, 5, 0}, {0, -5, 0}, 1u << 4, h));  /* máscara exclui o chão */
  CHECK(!w->raycast({0, 5, 0}, {0, 5, 0}, 0xFFFF, h));    /* raio de comprimento zero */
}

static void t_forces(Factory f)
{
  { /* impulso */
    auto w = f({});
    BodyDesc d = ball({0, 0, 0});
    d.gravity_scale = 0;
    d.linear_damping = 0;
    const BodyId b = w->create_body(d);
    w->add_impulse(b, {10, 0, 0});
    w->step(DT);
    NEAR(st(*w, b).linear_velocity.x, 10.0, 0.1);
  }
  { /* força contínua num callback de passo fixo, e força avulsa vale só 1 subpasso */
    auto w = f({});
    BodyDesc d = ball({0, 0, 0});
    d.gravity_scale = 0;
    d.linear_damping = 0;
    const BodyId b = w->create_body(d);
    w->add_pre_step_callback([&](float) { w->add_force(b, {10, 0, 0}); });
    run(*w, 1.0f);
    NEAR(st(*w, b).linear_velocity.x, 10.0, 0.3);

    auto w2 = f({});
    const BodyId b2 = w2->create_body(d);
    w2->add_force(b2, {10, 0, 0});
    run(*w2, 1.0f);
    NEAR(st(*w2, b2).linear_velocity.x, 10.0 * DT, 0.02);
  }
  { /* torque por força fora do centro */
    auto w = f({});
    BodyDesc d = box({0, 0, 0});
    d.gravity_scale = 0;
    d.angular_damping = 0;
    const BodyId b = w->create_body(d);
    w->add_force_at(b, {0, 0, 50}, {0.5f, 0, 0});
    w->step(DT);
    CHECK(std::fabs(st(*w, b).angular_velocity.y) > 0.1f);
  }
}

static void t_world_rules(Factory f)
{
  WorldConfig c;
  auto w = f(c);
  CHECK(w->create_body(ball({0, 0, 0}, 0.0f)) == kNoBody);         /* raio inválido */
  BodyDesc zero = ball({0, 5, 0});
  zero.mass = 0;
  const BodyId m = w->create_body(zero);                           /* massa 0 -> corrigida */
  CHECK(m != kNoBody);
  CHECK(w->create_point_joint(m, m, {0, 0, 0}) == 0);              /* mesmo corpo */
  CHECK(w->create_point_joint(m, 9999, {0, 0, 0}) == 0);           /* corpo inexistente */
  CHECK(w->step(std::nanf("")) == 0 && w->step(-1.0f) == 0);
  CHECK(w->step(1.0f) <= c.max_substeps);                          /* sem espiral da morte */
  w->destroy_body(m);
  BodyState s;
  CHECK(!w->get_state(m, s));
  w->destroy_body(m);                                              /* duplo destroy é seguro */
  w->set_active(m, true);                                          /* id morto é ignorado */
  w->add_force(m, {1, 0, 0});
  w->step(DT);
}

static void t_determinism(Factory f)
{
  Vec3 end[2];
  for (int k = 0; k < 2; k++) {
    auto w = f({});
    floor_box(*w);
    std::vector<BodyId> ids;
    for (int i = 0; i < 20; i++) ids.push_back(w->create_body(box({0.3f * (i % 3), 1.0f + i * 1.2f, 0.2f * (i % 2)}, 0.4f)));
    run(*w, 3.0f);
    end[k] = st(*w, ids.back()).position;
  }
  CHECK(end[0].x == end[1].x && end[0].y == end[1].y && end[0].z == end[1].z);
}

static void t_rope(Factory f)
{
  auto w = f({});
  RopeDesc rd;
  rd.start = {0, 6, 0};
  rd.end = {6, 6, 0};
  rd.segments = 12;
  rd.total_mass = 2.0f;
  Rope r = create_rope(*w, rd);
  CHECK(r.valid() && r.segments.size() == 12 && r.joints.size() == 12); /* 1 pino + 11 elos */
  float tip_min = 1e9f;
  for (int i = 0; i < 720; i++) {                                 /* 12 s: o pêndulo amortece */
    w->step(DT);
    tip_min = std::min(tip_min, st(*w, r.segments.back()).position.y);
  }
  const BodyState tip = st(*w, r.segments.back());
  CHECK(tip_min < 0.8f);                                          /* desceu até o fundo do arco */
  CHECK(tip.position.y < 1.5f);                                   /* e pendurou */
  NEAR(length(tip.position - Vec3{0, 6, 0}), 6.0, 0.8);           /* ~ comprimento */
  const float len = rope_current_length(*w, r);
  CHECK(len > 5.8f && len < 6.0f * 1.12f);                        /* não esticou mais que ~12% */
  /* puxar a ponta lateralmente: corda balança e continua inteira */
  w->add_pre_step_callback([&](float) { w->add_force(r.segments.back(), {40, 0, 0}); });
  run(*w, 2.0f);
  CHECK(st(*w, r.segments.back()).position.x > 1.0f);
  CHECK(rope_current_length(*w, r) < 6.0f * 1.3f);
  destroy_rope(*w, r);
  CHECK(!r.valid() && w->stats().joints == 0);
  /* corda pinada nas duas pontas (ponte) sustenta uma carga */
  RopeDesc bridge;
  bridge.start = {-4, 4, 0};
  bridge.end = {4, 4, 0};
  bridge.segments = 16;
  bridge.pin_end = true;
  bridge.total_mass = 4.0f;
  bridge.segment_radius = 0.1f;
  Rope br = create_rope(*w, bridge);
  CHECK(br.valid() && br.joints.size() == 17);
  BodyDesc load = ball({0, 4.5f, 0}, 0.3f, 1.0f);   /* razão de massa carga/segmento = 4 (limite prático ~10) */
  const BodyId lb = w->create_body(load);
  run(*w, 4.0f);
  const BodyState ls = st(*w, lb);
  CHECK(ls.position.y > 0.5f && ls.position.y < 4.2f);            /* a carga ficou apoiada na ponte */
  /* entradas inválidas */
  CHECK(!create_rope(*w, RopeDesc{{0, 0, 0}, {0, 0, 0}}).valid());
}

static void t_buoyancy(Factory f)
{
  auto w = f({});
  const float r = 0.5f, V = 4.0f / 3.0f * 3.14159265f * r * r * r;
  BodyDesc d = ball({0, 0.6f, 0}, r, 0.5f * 1000.0f * V);   /* 50% da densidade da água */
  d.linear_damping = 0;
  d.angular_damping = 0;
  const BodyId b = w->create_body(d);
  BuoyancyParams bp;
  bp.samples_per_axis = 10;
  auto water = [](float, float) { return 0.0f; };
  float frac = 0;
  w->add_pre_step_callback([&](float dt) { frac = apply_buoyancy(*w, b, water, bp, dt); });
  run(*w, 8.0f);
  NEAR(st(*w, b).position.y, 0.0, 0.12);                     /* meio submersa: centro na superfície */
  NEAR(frac, 0.5, 0.1);
  /* corpo mais denso afunda; mais leve flutua mais alto */
  auto w2 = f({});
  BodyDesc heavy = ball({0, 0.6f, 0}, r, 2.0f * 1000.0f * V);
  heavy.linear_damping = 0;
  const BodyId hb = w2->create_body(heavy);
  w2->add_pre_step_callback([&](float dt) { apply_buoyancy(*w2, hb, water, bp, dt); });
  run(*w2, 3.0f);
  CHECK(st(*w2, hb).position.y < -1.0f);
  auto w3 = f({});
  BodyDesc light = ball({0, -0.2f, 0}, r, 0.1f * 1000.0f * V);
  const BodyId lb = w3->create_body(light);
  w3->add_pre_step_callback([&](float dt) { apply_buoyancy(*w3, lb, water, bp, dt); });
  run(*w3, 8.0f);
  CHECK(st(*w3, lb).position.y > 0.25f);                     /* 10% de densidade: ~80% fora */
  /* fora da água não aplica nada */
  auto w4 = f({});
  const BodyId ab = w4->create_body(ball({0, 10, 0}, r, 1.0f));
  CHECK(apply_buoyancy(*w4, ab, water, bp, DT) == 0.0f);
  /* wind drag acelera corpo leve até perto da velocidade do vento, sem passar */
  auto w5 = f({});
  BodyDesc leaf = ball({0, 0, 0}, 0.1f, 0.05f);
  leaf.gravity_scale = 0;
  leaf.linear_damping = 0;
  const BodyId lf = w5->create_body(leaf);
  WindDesc wd;
  wd.direction = {1, 0, 0};
  wd.speed = 6.0f;
  WindField wind(wd);
  float t = 0;
  w5->add_pre_step_callback([&](float dt) { t += dt; apply_wind_drag(*w5, lf, wind, t, 0.5f, dt); });
  run(*w5, 5.0f);
  const float vx = st(*w5, lf).linear_velocity.x;
  CHECK(vx > 4.5f && vx <= 6.05f);
}

static void t_character(Factory f)
{
  auto w = f({});
  floor_box(*w);
  CharacterDesc cd;
  cd.position = {0, 1.5f, 0};
  CharacterController ch(*w, cd);
  run(*w, 1.0f);
  CHECK(ch.grounded());
  NEAR(ch.position().y, cd.half_height + cd.radius, 0.08);
  /* anda */
  ch.set_move_input({1, 0, 0});
  run(*w, 1.0f);
  CHECK(ch.velocity().x > 3.5f && ch.position().x > 2.0f);
  /* pula */
  ch.set_move_input({0, 0, 0});
  run(*w, 0.5f);
  const float y0 = ch.position().y;
  ch.jump();
  float peak = y0;
  for (int i = 0; i < 60; i++) { w->step(DT); peak = std::max(peak, ch.position().y); }
  CHECK(peak > y0 + 0.8f);                                   /* v²/2g = 1,27 m */
  run(*w, 1.0f);
  CHECK(ch.grounded());
  /* parede: não atravessa */
  BodyDesc wall;
  wall.type = BodyType::Static;
  wall.shape.type = ShapeType::Box;
  wall.shape.half_extents = {0.5f, 2, 5};
  wall.position = {8, 2, 0};
  w->create_body(wall);
  ch.set_move_input({1, 0, 0});
  run(*w, 4.0f);
  CHECK(ch.position().x < 8.0f - 0.5f);
  /* empurra uma bola: ela reage fisicamente */
  auto w2 = f({});
  floor_box(*w2);
  CharacterDesc c2;
  c2.position = {0, 1.0f, 0};
  CharacterController p(*w2, c2);
  BodyDesc bd = ball({3, 0.5f, 0}, 0.5f, 2.0f);
  const BodyId bb = w2->create_body(bd);
  run(*w2, 0.5f);
  p.set_move_input({1, 0, 0});
  run(*w2, 2.5f);
  CHECK(st(*w2, bb).position.x > 5.0f);                      /* a bola rolou à frente */
  CHECK(st(*w2, bb).linear_velocity.x > 1.0f);
}

static void t_selective_and_stats(Factory f)
{
  WorldConfig c;
  c.max_bodies = 2000;
  auto w = f(c);
  floor_box(*w, 200.0f);
  for (int i = 0; i < 100; i++)
    w->create_body(box({static_cast<float>((i % 10) * 3), 0.5f + 1.0f * (i / 10), static_cast<float>(i % 7) * 0.1f}, 0.4f));
  CHECK(w->stats().bodies == 101);
  run(*w, 10.0f);
  CHECK(w->stats().active_bodies < 10);                      /* quase tudo dormiu */
  CHECK(w->stats().last_step_ms >= 0.0);
  /* limite de corpos */
  WorldConfig small;
  small.max_bodies = 3;
  auto w2 = f(small);
  CHECK(w2->create_body(ball({0, 0, 0})) != kNoBody);
  CHECK(w2->create_body(ball({3, 0, 0})) != kNoBody);
  CHECK(w2->create_body(ball({6, 0, 0})) != kNoBody);
  CHECK(w2->create_body(ball({9, 0, 0})) == kNoBody);
}

static void run_backend(const char *name, Factory f)
{
  g_ctx = name;
  const int before = g_fail;
  auto w = f({});
  std::printf("== backend %s %s ==\n", w->backend_name(), w->backend_version().c_str());
  w.reset();
  t_free_fall(f);
  t_rest_and_sleep(f);
  t_restitution(f);
  t_friction_slope(f);
  t_stack(f);
  t_layers(f);
  t_events(f);
  t_kinematic(f);
  t_joints(f);
  t_raycast(f);
  t_forces(f);
  t_world_rules(f);
  t_determinism(f);
  t_rope(f);
  t_buoyancy(f);
  t_character(f);
  t_selective_and_stats(f);
  std::printf("%s: %d falhas neste backend\n", name, g_fail - before);
}

int main()
{
#ifdef FANATIC_PHYSICS_JOLT
  run_backend("jolt", make_jolt_world);
#endif
#ifdef FANATIC_PHYSICS_BULLET
  run_backend("bullet", make_bullet_world);
#endif
  std::printf("%s: %d verificações, %d falhas\n", g_fail ? "FALHOU" : "OK", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
