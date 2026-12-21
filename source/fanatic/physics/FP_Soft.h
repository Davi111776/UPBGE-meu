/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Tecido (cloth) e corpo mole (soft body) por XPBD (Position Based Dynamics
 * estendido): código próprio, independente de Jolt/Bullet, rodando em CPU.
 *
 * Por que próprio: o Jolt 5.7 tem soft body, mas o Bullet do UPBGE (2.89) não
 * tem equivalente prático; manter uma implementação única garante o mesmo
 * comportamento nos dois backends e controle de custo (limite de partículas).
 *
 * LIMITAÇÕES: sem auto-colisão, sem rasgo, colisores só esfera/caixa alinhada
 * aos eixos/plano; o tecido NÃO empurra corpos rígidos (colisão unilateral:
 * os colisores afetam o tecido, não o contrário).
 */

#include <cstdint>
#include <vector>

#include "FP_Forces.h"
#include "FP_Math.h"

namespace fanatic::physics {

struct SphereCollider {
  Vec3 center;
  float radius = 0.5f;
};
struct BoxCollider { /* alinhada aos eixos (AABB) */
  Vec3 min, max;
};
struct SimColliders {
  std::vector<SphereCollider> spheres;
  std::vector<BoxCollider> boxes;
  bool has_ground = false;
  float ground_y = 0.0f;
  float friction = 0.4f; /* 0..1: fração da velocidade tangencial removida no contato */
};

struct ClothDesc {
  int cols = 16, rows = 16;     /* partículas por lado */
  float spacing = 0.1f;         /* m entre partículas */
  Vec3 origin;                  /* canto (col 0, linha 0) */
  Vec3 axis_u{1, 0, 0};         /* direção das colunas */
  Vec3 axis_v{0, 0, 1};         /* direção das linhas */
  float total_mass = 1.0f;
  float stretch_compliance = 0.0f; /* 0 = inextensível; ~0,1 a 10 (m/N) dá tecidos de 0,5 a 5 kg visivelmente elásticos */
  float bend_compliance = 1e-3f;   /* maior = mais mole (dobra com facilidade) */
  float damping = 0.5f;            /* 1/s, amortecimento de velocidade */
  float thickness = 0.01f;         /* folga de colisão (m) */
  float air_drag = 0.3f;           /* força aerodinâmica por m² por m/s */
  Vec3 gravity{0, -9.81f, 0};
  int substeps = 6;                /* subpassos por step */
  int iterations = 4;              /* passadas das restrições por subpasso (custo = substeps*iterations) */
};

class ClothSim {
 public:
  /** Retorna um tecido inválido (`valid()==false`) se cols*rows passar de `max_particles`. */
  ClothSim(const ClothDesc &d, int max_particles);

  bool valid() const { return valid_; }
  int particle_count() const { return static_cast<int>(x_.size()); }
  int index(int col, int row) const { return row * desc_.cols + col; }

  void pin(int col, int row) { w_[index(col, row)] = 0.0f; }
  void pin_row(int row) { for (int c = 0; c < desc_.cols; c++) pin(c, row); }
  void unpin(int col, int row) { w_[index(col, row)] = inv_mass_; }
  /** Move uma partícula presa (ex.: a mão que segura o tecido). */
  void set_pinned_position(int col, int row, Vec3 p) { x_[index(col, row)] = p; }

  void step(float dt, const SimColliders &colliders, const WindField *wind = nullptr, float time = 0.0f);

  const std::vector<Vec3> &positions() const { return x_; }
  const std::vector<uint32_t> &triangles() const { return tris_; }
  std::vector<Vec3> normals() const;
  /** Maior razão comprimento/repouso entre vizinhos diretos (1 = sem esticar). */
  float max_stretch_ratio() const;
  bool all_finite() const;

 private:
  struct Edge { int a, b; float rest; int kind; /* 0 estrutural, 1 cisalhamento, 2 dobra */ };
  void substep(float h, const SimColliders &c, const WindField *wind, float time);

  ClothDesc desc_;
  bool valid_ = false;
  float inv_mass_ = 1.0f;
  std::vector<Vec3> x_, prev_, v_;
  std::vector<float> w_;
  std::vector<Edge> edges_;
  std::vector<uint32_t> tris_;
};

struct SoftBodyDesc {
  Vec3 center;
  float radius = 0.5f;
  int subdivisions = 1;             /* 0: 12 vértices, 1: 42, 2: 162 */
  float total_mass = 1.0f;
  float edge_compliance = 1e-4f;    /* maior = mais mole */
  float volume_compliance = 1e-6f;  /* maior = menos incompressível */
  float pressure = 1.0f;            /* volume alvo = pressure * volume inicial (>1 infla) */
  float damping = 0.3f;
  Vec3 gravity{0, -9.81f, 0};
  int substeps = 10;
};

class SoftBodySim {
 public:
  SoftBodySim(const SoftBodyDesc &d, int max_particles);

  bool valid() const { return valid_; }
  int particle_count() const { return static_cast<int>(x_.size()); }
  void step(float dt, const SimColliders &colliders);

  const std::vector<Vec3> &positions() const { return x_; }
  const std::vector<uint32_t> &triangles() const { return tris_; }
  float volume() const;
  float rest_volume() const { return v0_; }
  /** Altura (extensão em Y) e centro de massa atuais. */
  float height() const;
  Vec3 center_of_mass() const;
  bool all_finite() const;

 private:
  struct Edge { int a, b; float rest; };
  SoftBodyDesc desc_;
  bool valid_ = false;
  float v0_ = 0.0f, inv_mass_ = 1.0f;
  std::vector<Vec3> x_, prev_, v_;
  std::vector<Edge> edges_;
  std::vector<uint32_t> tris_;
};

}  // namespace fanatic::physics
