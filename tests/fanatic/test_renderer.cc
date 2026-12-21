// SPDX-License-Identifier: GPL-2.0-or-later
// Testes do Fanatic Renderer (Módulo 2). Só lógica independente de GPU.
#include <cmath>
#include <cstdio>
#include <set>

#include "FR_Device.h"
#include "FR_Effects.h"
#include "FR_Lighting.h"
#include "FR_Material.h"
#include "FR_Math.h"
#include "FR_Metrics.h"
#include "FR_Particles.h"
#include "FR_Quality.h"
#include "FR_Scene.h"
#include "FR_Water.h"

using namespace fanatic::renderer;

static int g_fail = 0, g_checks = 0;
#define CHECK(cond) \
  do { \
    g_checks++; \
    if (!(cond)) { \
      g_fail++; \
      std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
  } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

static void perspective(float m[16], float fovy_rad, float aspect, float zn, float zf, bool zero_to_one)
{
  for (int i = 0; i < 16; i++) m[i] = 0;
  const float f = 1.0f / std::tan(fovy_rad / 2);
  m[0] = f / aspect;
  m[5] = f;
  m[11] = -1;
  if (zero_to_one) {
    m[10] = zf / (zn - zf);
    m[14] = zn * zf / (zn - zf);
  }
  else {
    m[10] = (zf + zn) / (zn - zf);
    m[14] = 2 * zf * zn / (zn - zf);
  }
}

static AABB box_at(float x, float y, float z, float h = 0.5f)
{
  return {{x - h, y - h, z - h}, {x + h, y + h, z + h}};
}

static void test_frustum()
{
  for (bool z01 : {false, true}) {
    float m[16];
    perspective(m, 1.0472f, 1.0f, 0.1f, 100.0f, z01);
    const Frustum f = frustum_from_view_proj(m, z01);
    CHECK(aabb_in_frustum(f, box_at(0, 0, -10)));    /* na frente */
    CHECK(!aabb_in_frustum(f, box_at(0, 0, 10)));    /* atrás da câmera */
    CHECK(!aabb_in_frustum(f, box_at(0, 0, -150)));  /* além do plano longe */
    CHECK(!aabb_in_frustum(f, box_at(100, 0, -10))); /* muito à direita */
    CHECK(!aabb_in_frustum(f, box_at(-100, 0, -10)));
    CHECK(!aabb_in_frustum(f, box_at(0, 100, -10)));
    CHECK(aabb_in_frustum(f, box_at(6.0f, 0, -10)));  /* encosta na borda (conservador) */
    CHECK(!aabb_in_frustum(f, box_at(0, 0, -0.01f, 0.01f))); /* antes do plano perto */
  }
}

static void test_quality_and_passes()
{
  const QualitySettings low = make_settings(QualityProfile::Low);
  const QualitySettings med = make_settings(QualityProfile::Medium);
  const QualitySettings high = make_settings(QualityProfile::High);
  CHECK(low.max_dynamic_lights < med.max_dynamic_lights && med.max_dynamic_lights < high.max_dynamic_lights);
  CHECK(low.max_particles_scene < med.max_particles_scene && med.max_particles_scene < high.max_particles_scene);
  CHECK(!effect_enabled(low, Effect::Bloom) && effect_enabled(med, Effect::Bloom));
  for (int e = 0; e < static_cast<int>(Effect::Count_); e++) CHECK(effect_enabled(high, static_cast<Effect>(e)));

  QualitySettings c = med;
  set_effect(c, Effect::SSR, true);
  CHECK(c.profile == QualityProfile::Custom && effect_enabled(c, Effect::SSR));
  set_effect(c, Effect::SSR, false);
  CHECK(!effect_enabled(c, Effect::SSR));

  for (const QualitySettings &q : {low, med, high, c}) {
    const auto order = build_pass_order(q);
    CHECK(validate_pass_order(order));
    CHECK(!order.empty() && order.front() != PassId::Count_);
    CHECK(order.back() == PassId::Composite);
  }
  /* Low: só Opaque, Transparent, Composite (Fog é no shader, sem passe). */
  CHECK(build_pass_order(low).size() == 3);
  /* AO/SSR/DOF exigem DepthPrepass: incluído automaticamente. */
  QualitySettings d = low;
  set_effect(d, Effect::AmbientOcclusion, true);
  const auto od = build_pass_order(d);
  CHECK(od.front() == PassId::DepthPrepass && validate_pass_order(od));
  /* SSR com ssr_quality 0 não entra. */
  QualitySettings s = high;
  s.ssr_quality = 0;
  bool has_ssr = false;
  for (PassId p : build_pass_order(s)) has_ssr |= (p == PassId::SSR);
  CHECK(!has_ssr);
  /* Ordem inválida é detectada. */
  CHECK(!validate_pass_order({PassId::SSR, PassId::DepthPrepass, PassId::Opaque}));
  CHECK(!validate_pass_order({PassId::Bloom}));
}

static void test_fog()
{
  NEAR(fog_factor(FogMode::Linear, 5, 0, 0, 10), 0.5, 1e-6);
  NEAR(fog_factor(FogMode::Linear, -3, 0, 0, 10), 0.0, 1e-6);
  NEAR(fog_factor(FogMode::Linear, 99, 0, 0, 10), 1.0, 1e-6);
  NEAR(fog_factor(FogMode::Exp, 10, 0.1f, 0, 0), 1.0 - std::exp(-1.0), 1e-6);
  NEAR(fog_factor(FogMode::Exp2, 10, 0.1f, 0, 0), 1.0 - std::exp(-1.0), 1e-6);
  NEAR(fog_factor(FogMode::Exp2, 5, 0.1f, 0, 0), 1.0 - std::exp(-0.25), 1e-6);
  NEAR(fog_factor(FogMode::Exp, 0, 0.5f, 0, 0), 0.0, 1e-9);
  CHECK(fog_factor(FogMode::Exp, 1e9f, 1.0f, 0, 0) <= 1.0f);
}

static void test_material()
{
  MaterialDesc m;
  CHECK(material_is_usable(validate_material(m)) && validate_material(m).empty());
  m.roughness = 1.5f;
  CHECK(!material_is_usable(validate_material(m)));
  m = {}; m.metallic = -0.1f;
  CHECK(!material_is_usable(validate_material(m)));
  m = {}; m.roughness = std::nanf("");
  CHECK(!material_is_usable(validate_material(m)));
  m = {}; m.alpha_mode = AlphaMode::Clip; m.alpha_cutoff = 0.0f;
  CHECK(!material_is_usable(validate_material(m)));
  m = {}; m.alpha_mode = AlphaMode::Clip; m.alpha_cutoff = 0.5f;
  CHECK(material_is_usable(validate_material(m)));
  m = {}; m.kind = MaterialKind::Glass;   /* vidro opaco: aviso, mas utilizável */
  auto iss = validate_material(m);
  CHECK(material_is_usable(iss) && !iss.empty() && iss[0].severity == Severity::Warning);
  m = {}; m.emission_strength = 2.0f;
  CHECK(!validate_material(m).empty());
  m = {}; m.alpha_mode = AlphaMode::Blend; m.alpha = 0.4f;
  CHECK(needs_depth_sorting(m));
  CHECK(pipeline_key(m) != pipeline_key(MaterialDesc{}));
  MaterialDesc a, b;
  b.base_color = {0.2f, 0.3f, 0.4f}; b.roughness = 0.9f; /* valores não mudam o pipeline */
  CHECK(pipeline_key(a) == pipeline_key(b));
  b.normal_tex = 3;                                       /* presença de textura muda */
  CHECK(pipeline_key(a) != pipeline_key(b));
}

static Light L(uint32_t id, LightType t, LightMode mode, float x, int prio = 0, bool sh = false)
{
  Light l; l.id = id; l.type = t; l.mode = mode; l.position = {x, 0, 0};
  l.priority = prio; l.cast_shadows = sh; l.range = 10; l.intensity = 1;
  return l;
}

static void test_lighting()
{
  QualitySettings q = make_settings(QualityProfile::Medium);
  q.max_dynamic_lights = 3;
  q.max_shadow_casters = 1;
  std::vector<Light> ls;
  ls.push_back(L(1, LightType::Point, LightMode::Static, 1));          /* baked: nunca dinâmica */
  ls.push_back(L(2, LightType::Point, LightMode::Dynamic, 5, 0, true));
  ls.push_back(L(3, LightType::Point, LightMode::Dynamic, 2, 0, true));
  ls.push_back(L(4, LightType::Point, LightMode::Dynamic, 50));
  ls.push_back(L(5, LightType::Point, LightMode::Dynamic, 30, 5));     /* lanterna: prioridade */
  ls.push_back(L(6, LightType::Point, LightMode::Dynamic, 1000));      /* além do alcance */
  Light off = L(7, LightType::Point, LightMode::Dynamic, 0); off.enabled = false;
  ls.push_back(off);
  const LightSelection s = select_lights(ls, {0, 0, 0}, q);
  CHECK(s.dynamic.size() == 3);
  CHECK(s.dynamic[0] == 5);                 /* prioridade vence distância */
  CHECK(s.dynamic[1] == 3 && s.dynamic[2] == 2); /* mais perto primeiro */
  CHECK(s.rejected_by_budget == 1);         /* a luz 4 não coube */
  CHECK(s.rejected_by_distance == 1);       /* a luz 6 */
  CHECK(s.shadow_casters.size() == 1 && s.shadow_casters[0] == 3);
  for (uint32_t id : s.dynamic) CHECK(id != 1 && id != 7);
  /* Sem DynamicShadows nenhuma luz projeta sombra. */
  set_effect(q, Effect::DynamicShadows, false);
  CHECK(select_lights(ls, {0, 0, 0}, q).shadow_casters.empty());
  /* Determinismo e empate por id. */
  std::vector<Light> eq = {L(9, LightType::Point, LightMode::Dynamic, 3), L(8, LightType::Point, LightMode::Dynamic, 3)};
  QualitySettings q2 = make_settings(QualityProfile::High);
  CHECK(select_lights(eq, {0, 0, 0}, q2).dynamic[0] == 8);
  /* Sol (direcional) entra primeiro entre luzes de mesma prioridade. */
  Light sun = L(20, LightType::Directional, LightMode::Dynamic, 9999);
  std::vector<Light> mix = {L(21, LightType::Point, LightMode::Dynamic, 1), sun};
  CHECK(select_lights(mix, {0, 0, 0}, q2).dynamic[0] == 20);
}

static void test_scene()
{
  float lod[kMaxLods] = {10, 30, 60, 0};
  CHECK(select_lod(5, lod, 3, 1.0f) == 0);
  CHECK(select_lod(10, lod, 3, 1.0f) == 1);
  CHECK(select_lod(25, lod, 3, 1.0f) == 1);
  CHECK(select_lod(45, lod, 3, 1.0f) == 2);
  CHECK(select_lod(500, lod, 3, 1.0f) == 2);   /* nunca passa de lod_count-1 */
  CHECK(select_lod(500, lod, 1, 1.0f) == 0);
  CHECK(select_lod(8, lod, 3, 0.5f) == 1);     /* bias < 1 troca mais cedo */
  CHECK(select_lod(8, lod, 3, 2.0f) == 0);

  float m[16];
  perspective(m, 1.0472f, 1.0f, 0.1f, 100.0f, true);
  const Frustum fr = frustum_from_view_proj(m, true);
  std::vector<RenderItem> items;
  for (uint32_t i = 0; i < 1000; i++) {   /* 1000 árvores iguais, todas visíveis */
    RenderItem it; it.object_id = i; it.mesh_id = 1; it.material_id = 1; it.pipeline_key = 7;
    it.bounds = box_at(static_cast<float>(i % 10) - 5, 0, -20 - static_cast<float>(i / 10) * 0.1f);
    it.lod_count = 2; it.lod_distances[0] = 1000;
    items.push_back(it);
  }
  for (uint32_t i = 0; i < 50; i++) {     /* 50 atrás da câmera */
    RenderItem it; it.object_id = 5000 + i; it.mesh_id = 2; it.material_id = 2; it.pipeline_key = 7;
    it.bounds = box_at(0, 0, 20);
    items.push_back(it);
  }
  for (uint32_t i = 0; i < 3; i++) {      /* 3 vidros em distâncias diferentes */
    RenderItem it; it.object_id = 9000 + i; it.mesh_id = 3; it.material_id = 3; it.pipeline_key = 9;
    it.transparent = true;
    it.bounds = box_at(0, 0, -10 - static_cast<float>(i) * 5);
    items.push_back(it);
  }
  const SceneDrawList dl = build_draw_list(items, fr, {0, 0, 0}, 1.0f);
  CHECK(dl.stats.total_items == 1053);
  CHECK(dl.stats.culled_items == 50);
  CHECK(dl.stats.visible_items == 1003);
  CHECK(dl.opaque.size() == 1 && dl.opaque[0].instances.size() == 1000);
  CHECK(dl.transparent.size() == 3);
  CHECK(dl.transparent[0].instances[0] == 9002 && dl.transparent[2].instances[0] == 9000); /* trás -> frente */
  CHECK(dl.stats.draw_calls_unbatched == 1003);
  CHECK(dl.stats.draw_calls_batched == 4);
  /* LOD diferente separa lotes. */
  std::vector<RenderItem> two;
  for (uint32_t i = 0; i < 2; i++) {
    RenderItem it; it.object_id = i; it.mesh_id = 1; it.material_id = 1; it.pipeline_key = 1;
    it.bounds = box_at(0, 0, i == 0 ? -5.0f : -50.0f);
    it.lod_count = 2; it.lod_distances[0] = 20;
    two.push_back(it);
  }
  CHECK(build_draw_list(two, fr, {0, 0, 0}, 1.0f).opaque.size() == 2);
  /* Dispositivo nulo conta o que recebeu. */
  NullDevice dev;
  dev.begin_frame();
  submit_draw_list(dl, dev);
  dev.end_frame();
  const FrameStats fs = dev.last_frame_stats();
  CHECK(fs.draw_calls == 4 && fs.instances == 1003 && fs.passes == 2);
}

static void test_water()
{
  WaterParams p; p.grid = 65; p.size = 10; p.wave_speed = 2; p.damping = 0.5f;
  WaterSurface w(p);
  w.add_disturbance(5, 5, 1.0f, 0.2f);
  NEAR(w.height_at(5, 5), 0.2, 1e-3);          /* pico = intensidade */
  NEAR(w.height_at(8, 5), 0.0, 1e-6);          /* fora do raio */
  /* Velocidade finita: depois de 0,2 s a onda não chegou a 4 m do centro. */
  w.step(0.2f);
  CHECK(std::fabs(w.height_at(9.5f, 5)) < 1e-6);
  CHECK(std::fabs(w.height_at(5.0f, 5)) < 0.2f);     /* o pico espalhou */
  /* Mais tempo: a perturbação chega longe. */
  for (int i = 0; i < 20; i++) w.step(0.1f);
  bool moved = false;
  for (float x = 0; x <= 10; x += 0.5f) moved |= std::fabs(w.height_at(x, 5)) > 1e-5f;
  CHECK(moved);
  /* Energia decai com amortecimento. */
  WaterSurface d(p);
  d.add_disturbance(5, 5, 1.5f, 0.3f);
  d.step(0.05f);
  double prev = d.energy();
  bool monotonic = true;
  for (int i = 0; i < 100; i++) {
    d.step(0.05f);
    const double e = d.energy();
    if (e > prev * 1.0001) monotonic = false;
    prev = e;
  }
  CHECK(monotonic);
  CHECK(prev < 0.2 * [&] { WaterSurface z(p); z.add_disturbance(5, 5, 1.5f, 0.3f); z.step(0.05f); return z.energy(); }());
  /* Estabilidade: dt enorme e muitas perturbações não geram NaN/Inf nem explodem. */
  WaterSurface s(p);
  for (int i = 0; i < 10; i++) s.add_disturbance(1.0f + i, 2.0f + i * 0.5f, 0.8f, 0.5f);
  for (int i = 0; i < 50; i++) s.step(1.0f);
  bool finite = true;
  float maxabs = 0;
  for (float h : s.heights()) { finite &= std::isfinite(h) != 0; maxabs = std::max(maxabs, std::fabs(h)); }
  CHECK(finite);
  CHECK(maxabs < 5.0f);
  CHECK(s.substeps_last_step() >= 1 && s.substeps_last_step() <= 64);
  CHECK(!std::isnan(s.total_height_at(3, 3)));
  /* Sem amortecimento a energia fica na mesma ordem de grandeza (esquema simplético). */
  WaterParams q = p; q.damping = 0.0f;
  WaterSurface u(q);
  u.add_disturbance(5, 5, 1.5f, 0.3f);
  u.step(0.05f);
  const double e0 = u.energy();
  for (int i = 0; i < 100; i++) u.step(0.05f);
  CHECK(u.energy() > 0.5 * e0 && u.energy() < 1.5 * e0);
  /* Ondas ambientes e correnteza. */
  WaterParams a = p; a.ambient_amplitude = 0.1f; a.flow_x = 1.0f;
  WaterSurface amb(a);
  const float h0 = amb.total_height_at(2, 2);
  amb.step(0.5f);
  CHECK(std::fabs(h0 - amb.total_height_at(2, 2)) > 1e-4f);
  WaterSurface still(p);   /* água parada: amplitude 0 */
  still.step(1.0f);
  NEAR(still.total_height_at(2, 2), 0.0, 1e-9);
  /* Perturbação com raio inválido é ignorada. */
  WaterSurface z(p);
  z.add_disturbance(5, 5, 0.0f, 1.0f);
  NEAR(z.height_at(5, 5), 0.0, 1e-9);
}

static EmitterParams ep()
{
  EmitterParams e;
  e.rate = 10; e.lifetime_min = e.lifetime_max = 1.0f;
  e.speed_min = e.speed_max = 1.0f; e.gravity = {0, 0, 0}; e.max_particles = 1000;
  return e;
}

static void test_particles()
{
  const std::vector<ForceZone> none;
  {
    ParticleEmitter a(ep()), b(ep());
    for (int i = 0; i < 30; i++) { a.step(0.05f, {}, none); b.step(0.05f, {}, none); }
    const auto ia = a.gather(), ib = b.gather();
    CHECK(ia.size() == ib.size() && !ia.empty());
    bool same = true;
    for (size_t i = 0; i < ia.size(); i++)
      same &= ia[i].position.x == ib[i].position.x && ia[i].position.y == ib[i].position.y;
    CHECK(same);                                    /* determinismo por semente */
    EmitterParams o = ep(); o.seed = 99; o.cone_angle_deg = 45;
    EmitterParams o2 = o; o2.seed = 100;
    ParticleEmitter c(o), d(o2);
    c.burst(5); d.burst(5);
    CHECK(c.gather()[0].position.x == 0);           /* ainda na origem */
    c.step(0.1f, {}, none); d.step(0.1f, {}, none);
    CHECK(c.gather()[0].position.x != d.gather()[0].position.x);  /* sementes diferentes */
  }
  {
    ParticleEmitter e(ep());                         /* 10/s por 1 s ~ 10 nascem */
    uint32_t born = 0;
    for (int i = 0; i < 20; i++) born += e.step(0.05f, {}, none);
    CHECK(born >= 9 && born <= 10);
    for (int i = 0; i < 40; i++) e.step(0.05f, {}, none);  /* vida = 1 s: regime estável */
    CHECK(e.count() >= 8 && e.count() <= 11);
  }
  {
    EmitterParams c = ep(); c.max_particles = 5; c.rate = 100;   /* limite por emissor */
    ParticleEmitter e(c);
    for (int i = 0; i < 20; i++) e.step(0.05f, {}, none);
    CHECK(e.count() == 5);
    CHECK(e.burst(100) == 0);
  }
  {
    ParticleSystem sys(20);                          /* limite da cena */
    EmitterParams c = ep(); c.rate = 500; c.lifetime_min = c.lifetime_max = 100.0f;
    sys.add_emitter(c); sys.add_emitter(c);
    for (int i = 0; i < 50; i++) { sys.step(0.05f); CHECK(sys.total_count() <= 20); }
    CHECK(sys.total_count() == 20);
  }
  {
    ParticleEmitter e(ep());                         /* pause congela */
    e.step(0.5f, {}, none);
    const size_t n = e.count();
    const auto before = e.gather();
    e.pause();
    for (int i = 0; i < 10; i++) e.step(0.1f, {}, none);
    const auto after = e.gather();
    CHECK(e.count() == n && before.size() == after.size() && before[0].position.y == after[0].position.y);
    e.play();
    e.step(0.1f, {}, none);
    CHECK(e.gather()[0].position.y != before[0].position.y);
    e.stop();                                        /* stop: não emite; as vivas morrem */
    for (int i = 0; i < 40; i++) e.step(0.05f, {}, none);
    CHECK(e.count() == 0);
    e.restart();
    CHECK(e.count() == 0 && e.state() == EmitterState::Playing);
    e.step(0.5f, {}, none);
    CHECK(e.count() > 0);
  }
  {
    EmitterParams g = ep(); g.rate = 0; g.gravity = {0, -10, 0}; g.direction = {0, 0, 0};
    ParticleEmitter e(g);
    e.burst(1);
    for (int i = 0; i < 10; i++) e.step(0.05f, {}, none);
    CHECK(e.gather()[0].position.y < -0.5f || e.gather()[0].position.y > 0.5f);  /* gravidade/direção atuam */
    EmitterParams w = ep(); w.rate = 0; w.speed_min = w.speed_max = 0; w.gravity = {0, 0, 0};
    ParticleEmitter we(w), ig(w);
    we.burst(1); ig.burst(1);
    EmitterParams wi = w; wi.wind_influence = 0; ParticleEmitter nowind(wi); nowind.burst(1);
    for (int i = 0; i < 8; i++) { we.step(0.1f, {2, 0, 0}, none); nowind.step(0.1f, {2, 0, 0}, none); }
    CHECK(we.count() == 1 && nowind.count() == 1);
    CHECK(we.gather()[0].position.x > 0.5f);         /* vento empurra */
    CHECK(nowind.gather()[0].position.x == 0.0f);    /* wind_influence 0 ignora */
    ForceZone z; z.center = {0, 0, 0}; z.radius = 100; z.acceleration = {0, 3, 0};
    ParticleEmitter zz(w); zz.burst(1);
    for (int i = 0; i < 8; i++) zz.step(0.1f, {}, {z});
    CHECK(zz.count() == 1);
    CHECK(zz.gather()[0].position.y > 0.5f);         /* zona de força */
  }
  {
    EmitterParams l = ep(); l.local_space = true; l.rate = 0; l.speed_min = l.speed_max = 0;
    EmitterParams gl = l; gl.local_space = false;
    ParticleEmitter loc(l), glo(gl);
    loc.burst(1); glo.burst(1);
    loc.step(0.1f, {}, none); glo.step(0.1f, {}, none);
    loc.set_origin({10, 0, 0}); glo.set_origin({10, 0, 0});
    NEAR(loc.gather()[0].position.x, 10.0, 1e-4);    /* local: segue o emissor */
    NEAR(glo.gather()[0].position.x, 0.0, 1e-4);     /* global: fica */
  }
  {
    EmitterParams c = ep(); c.size_start = 1; c.size_end = 3; c.color_start[3] = 1; c.color_end[3] = 0;
    c.rate = 0; c.lifetime_min = c.lifetime_max = 1.0f;
    ParticleEmitter e(c); e.burst(1);
    e.step(0.5f, {}, none);
    const auto g = e.gather()[0];
    NEAR(g.size, 2.0, 1e-4); NEAR(g.color[3], 0.5, 1e-4);   /* interpolação ao longo da vida */
    EmitterParams cone = ep(); cone.cone_angle_deg = 30; cone.rate = 0; cone.speed_min = cone.speed_max = 1;
    ParticleEmitter ce(cone); ce.burst(200);
    ce.step(1e-3f, {}, none);
    bool inside = true;
    for (const auto &q : ce.gather()) {
      const float l = std::sqrt(q.position.x * q.position.x + q.position.y * q.position.y + q.position.z * q.position.z);
      inside &= (q.position.y / l) >= std::cos(30.0f * 3.14159265f / 180.0f) - 1e-3f;
    }
    CHECK(inside);                                   /* cone respeitado */
  }
}

static void test_metrics()
{
  FrameTimeStats st(100);
  CHECK(st.summary().samples == 0);
  for (int i = 0; i < 99; i++) st.add(16.0);
  st.add(80.0);                                      /* um pico */
  const FrameTimeSummary s = st.summary();
  CHECK(s.samples == 100 && s.spikes == 1);
  NEAR(s.min_ms, 16.0, 1e-9); NEAR(s.max_ms, 80.0, 1e-9);
  NEAR(s.avg_ms, 16.64, 1e-9);
  NEAR(s.p95_ms, 16.0, 1e-9); NEAR(s.p99_ms, 16.0, 1e-9);
  CHECK(s.stddev_ms > 5.0);
  st.add(-1.0); st.add(std::nan(""));               /* inválidos ignorados */
  CHECK(st.summary().samples == 100);
  for (int i = 0; i < 100; i++) st.add(10.0);       /* janela deslizante */
  NEAR(st.summary().avg_ms, 10.0, 1e-9);
  NEAR(st.summary().fps_avg, 100.0, 1e-6);
}

int main()
{
  test_frustum();
  test_quality_and_passes();
  test_fog();
  test_material();
  test_lighting();
  test_scene();
  test_water();
  test_particles();
  test_metrics();
  std::printf("%s: %d verificações, %d falhas\n", g_fail ? "FALHOU" : "OK", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
