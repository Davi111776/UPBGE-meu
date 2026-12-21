/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Água interativa: protótipo em CPU de uma superfície por campo de alturas
 * (equação de onda 2D amortecida) + ondas ambientes por soma de senoides.
 *
 * É uma técnica candidata (plano, seção 3.E), validada aqui só em CPU e só por
 * testes numéricos. Não há malha, shader nem leitura de colisores ainda.
 */

#include <vector>

namespace fanatic::renderer {

struct WaterParams {
  int grid = 64;              /* N x N células */
  float size = 10.0f;         /* lado da superfície em metros */
  float wave_speed = 2.0f;    /* m/s das ondulações de interação */
  float damping = 0.5f;       /* 1/s; 0 = sem perda de energia */
  /* Ondas ambientes (água parada = amplitude 0; correnteza = flow != 0). */
  float ambient_amplitude = 0.0f;
  float ambient_wavelength = 2.0f;
  float ambient_speed = 1.0f;
  float flow_x = 0.0f;
  float flow_z = 0.0f;
};

class WaterSurface {
 public:
  explicit WaterSurface(const WaterParams &params);

  /**
   * Perturba a superfície em (x, z), coordenadas locais em [0, size].
   * `intensity` é a altura (m) do pico; o perfil é um cosseno suave de raio `radius`.
   * Pode ser chamada várias vezes por quadro (vários pontos de interação).
   */
  void add_disturbance(float x, float z, float radius, float intensity);

  /** Avança `dt` segundos, dividindo em subpassos para respeitar o limite de estabilidade. */
  void step(float dt);

  /** Altura da parte interativa em (x, z), com interpolação bilinear. */
  float height_at(float x, float z) const;

  /** Altura total = interativa + ondas ambientes no tempo atual. */
  float total_height_at(float x, float z) const;

  /** Energia (potencial + cinética, unidades arbitrárias) para testes de estabilidade. */
  double energy() const;

  int substeps_last_step() const { return substeps_; }
  float time() const { return time_; }
  int grid() const { return n_; }
  const std::vector<float> &heights() const { return h_; }

 private:
  int idx(int i, int j) const { return j * n_ + i; }

  WaterParams p_;
  int n_;
  float dx_;
  float time_ = 0.0f;
  int substeps_ = 0;
  std::vector<float> h_, v_, tmp_;
};

}  // namespace fanatic::renderer
