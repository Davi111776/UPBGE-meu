// SPDX-License-Identifier: GPL-2.0-or-later
// Testes de tecido e corpo mole (FP_Soft). Não dependem de Jolt/Bullet.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "FP_Soft.h"

using namespace fanatic::physics;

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

static const float DT = 1.0f / 60.0f;

static ClothDesc hanging(int n = 16)
{
  ClothDesc d;
  d.cols = d.rows = n;
  d.spacing = 0.1f;
  d.origin = {0, 3, 0};
  d.axis_u = {1, 0, 0};
  d.axis_v = {0, -1, 0}; /* linhas descem: o tecido fica no plano XY, preso em cima */
  d.total_mass = 0.5f;
  return d;
}

static void cloth_tests()
{
  { /* pendurado */
    ClothSim c(hanging(), 1000);
    CHECK(c.valid() && c.particle_count() == 256);
    c.pin_row(0);
    SimColliders none;
    for (int i = 0; i < 180; i++) c.step(DT, none);
    CHECK(c.all_finite());
    CHECK(c.max_stretch_ratio() < 1.05f);
    const Vec3 bottom = c.positions()[c.index(8, 15)];
    NEAR(bottom.y, 3.0 - 1.5, 0.12);
    CHECK(c.positions()[c.index(0, 0)].y == 3.0f); /* presos não se movem */
  }
  { /* queda livre */
    ClothDesc d = hanging();
    d.damping = 0.0f;
    ClothSim c(d, 1000);
    SimColliders none;
    for (int i = 0; i < 30; i++) c.step(DT, none);
    NEAR(c.positions()[c.index(8, 0)].y, 3.0 - 0.5 * 9.81 * 0.25, 0.12);
  }
  { /* limite de partículas e entradas inválidas */
    CHECK(!ClothSim(hanging(40), 1000).valid());     /* 1600 > 1000 */
    ClothDesc bad = hanging();
    bad.cols = 1;
    CHECK(!ClothSim(bad, 1000).valid());
    bad = hanging();
    bad.spacing = 0.0f;
    CHECK(!ClothSim(bad, 1000).valid());
    ClothSim inv(bad, 1000);
    SimColliders none;
    inv.step(DT, none);                                /* tecido inválido ignora step */
    CHECK(inv.particle_count() == 0);
  }
  { /* drapeja sobre uma esfera sem penetrar */
    ClothDesc d;
    d.cols = d.rows = 20;
    d.spacing = 0.1f;
    d.origin = {-0.95f, 1.5f, -0.95f};
    d.total_mass = 0.4f;
    ClothSim c(d, 1000);
    SimColliders col;
    col.spheres.push_back({{0, 0.5f, 0}, 0.5f});
    col.has_ground = true;
    col.ground_y = -0.5f;
    for (int i = 0; i < 150; i++) c.step(DT, col);  /* 2,5 s: depois disso o pano escorrega da esfera */
    CHECK(c.all_finite());
    float worst = 1e9f;
    for (const Vec3 &p : c.positions()) worst = std::min(worst, length(p - Vec3{0, 0.5f, 0}) - 0.5f);
    CHECK(worst > -0.02f);                                   /* penetração < 2 cm */
    const Vec3 mid = c.positions()[c.index(10, 10)];
    NEAR(mid.y, 1.0, 0.08);                                  /* repousa no topo da esfera */
    float miny = 1e9f;
    for (const Vec3 &p : c.positions()) miny = std::min(miny, p.y);
    CHECK(miny >= -0.5f + 0.01f - 1e-4f);                    /* respeita o chão */
    CHECK(miny < 0.4f);                                      /* as bordas caíram dos lados */
  }
  { /* vento empurra tecido pendurado; sem vento fica parado */
    SimColliders none;
    float shift[2];
    for (int k = 0; k < 2; k++) {
      ClothSim c(hanging(), 1000);
      c.pin_row(0);
      WindDesc wd;
      wd.direction = {0, 0, 1};
      wd.speed = k ? 8.0f : 0.0f;
      WindField wind(wd);
      float t = 0;
      for (int i = 0; i < 180; i++) {
        c.step(DT, none, &wind, t);
        t += DT;
      }
      CHECK(c.all_finite());
      shift[k] = c.positions()[c.index(8, 15)].z;
    }
    CHECK(std::fabs(shift[0]) < 0.02f);
    CHECK(shift[1] > 0.3f);
  }
  { /* mais elástico estica mais */
    float r[2];
    for (int k = 0; k < 2; k++) {
      ClothDesc d = hanging();
      d.stretch_compliance = k ? 3.0f : 0.0f;
      ClothSim c(d, 1000);
      c.pin_row(0);
      SimColliders none;
      for (int i = 0; i < 180; i++) c.step(DT, none);
      r[k] = c.max_stretch_ratio();
    }
    CHECK(r[1] > r[0] + 0.03f);
  }
  { /* determinismo e segurar com a mão (partícula presa que se move) */
    Vec3 end[2];
    for (int k = 0; k < 2; k++) {
      ClothSim c(hanging(), 1000);
      c.pin(0, 0);
      c.pin(15, 0);
      SimColliders none;
      for (int i = 0; i < 180; i++) {
        c.set_pinned_position(0, 0, {0.0f + i * 0.005f, 3.0f, 0.0f});
        c.set_pinned_position(15, 0, {1.5f + i * 0.005f, 3.0f, 0.0f});
        c.step(DT, none);
      }
      end[k] = c.positions()[c.index(8, 15)];
    }
    CHECK(end[0].x == end[1].x && end[0].y == end[1].y);
    CHECK(end[0].x > 0.5f);                                  /* seguiu a mão */
  }
}

static void soft_tests()
{
  SoftBodyDesc d;
  d.center = {0, 3, 0};
  d.radius = 0.5f;
  d.subdivisions = 1;
  { /* geometria */
    SoftBodySim s(d, 1000);
    CHECK(s.valid() && s.particle_count() == 42 && s.triangles().size() == 80 * 3);
    const float sphere = 4.0f / 3.0f * 3.14159265f * 0.125f;
    CHECK(s.rest_volume() > 0.85f * sphere && s.rest_volume() < sphere);
    SoftBodyDesc d2 = d;
    d2.subdivisions = 2;
    CHECK(SoftBodySim(d2, 1000).particle_count() == 162);
    CHECK(!SoftBodySim(d2, 100).valid());                   /* limite de partículas */
    d2 = d;
    d2.radius = 0.0f;
    CHECK(!SoftBodySim(d2, 1000).valid());
  }
  { /* queda livre preserva a forma */
    SoftBodySim s(d, 1000);
    const float h0 = s.height();
    SimColliders none;
    for (int i = 0; i < 30; i++) s.step(DT, none);
    NEAR(s.height(), h0, 0.03 * h0);
    NEAR(s.center_of_mass().y, 3.0 - 0.5 * 9.81 * 0.25, 0.15);
  }
  { /* impacto: deforma e se recupera; volume se mantém */
    SoftBodyDesc dd = d;
    dd.center = {0, 2.0f, 0};
    SoftBodySim s(dd, 1000);
    const float h0 = s.height(), v0 = s.rest_volume();
    SimColliders col;
    col.has_ground = true;
    col.ground_y = 0.0f;
    float min_h = h0;
    for (int i = 0; i < 360; i++) {
      s.step(DT, col);
      min_h = std::min(min_h, s.height());
    }
    CHECK(s.all_finite());
    CHECK(min_h < 0.92f * h0);                              /* achatou no impacto */
    CHECK(s.height() > 0.90f * h0);                         /* e voltou perto da forma */
    CHECK(s.volume() > 0.9f * v0 && s.volume() < 1.1f * v0);
  }
  { /* pressão > 1 infla */
    SoftBodyDesc dd = d;
    dd.pressure = 1.5f;
    dd.gravity = {0, 0, 0};
    SoftBodySim s(dd, 1000);
    SimColliders none;
    for (int i = 0; i < 240; i++) s.step(DT, none);
    CHECK(s.all_finite());
    NEAR(s.volume() / s.rest_volume(), 1.5, 0.15);
  }
  { /* mais mole deforma mais */
    float m[2];
    for (int k = 0; k < 2; k++) {
      SoftBodyDesc dd = d;
      dd.center = {0, 1.5f, 0};
      dd.edge_compliance = k ? 5e-3f : 1e-5f;
      SoftBodySim s(dd, 1000);
      SimColliders col;
      col.has_ground = true;
      float mn = s.height();
      for (int i = 0; i < 240; i++) {
        s.step(DT, col);
        mn = std::min(mn, s.height());
      }
      m[k] = mn / s.rest_volume();
      m[k] = mn;
    }
    CHECK(m[1] < m[0]);
  }
  { /* caixa como colisor */
    SoftBodyDesc dd = d;
    dd.center = {0, 2.0f, 0};
    SoftBodySim s(dd, 1000);
    SimColliders col;
    col.boxes.push_back({{-3, 0, -3}, {3, 1, 3}});
    for (int i = 0; i < 300; i++) s.step(DT, col);
    float miny = 1e9f;
    for (const Vec3 &p : s.positions()) miny = std::min(miny, p.y);
    CHECK(miny > 0.99f);                                    /* ficou em cima da caixa */
  }
}

int main()
{
  cloth_tests();
  soft_tests();
  std::printf("%s: %d verificações, %d falhas\n", g_fail ? "FALHOU" : "OK", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
