/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Water.h"

#include <algorithm>
#include <cmath>

namespace fanatic::renderer {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr int kMaxSubsteps = 64;
}  // namespace

WaterSurface::WaterSurface(const WaterParams &params) : p_(params)
{
  n_ = std::max(p_.grid, 4);
  dx_ = p_.size / static_cast<float>(n_ - 1);
  h_.assign(static_cast<size_t>(n_) * n_, 0.0f);
  v_.assign(h_.size(), 0.0f);
  tmp_.assign(h_.size(), 0.0f);
}

void WaterSurface::add_disturbance(float x, float z, float radius, float intensity)
{
  if (radius <= 0.0f) {
    return;
  }
  const int i0 = std::max(0, static_cast<int>(std::floor((x - radius) / dx_)));
  const int i1 = std::min(n_ - 1, static_cast<int>(std::ceil((x + radius) / dx_)));
  const int j0 = std::max(0, static_cast<int>(std::floor((z - radius) / dx_)));
  const int j1 = std::min(n_ - 1, static_cast<int>(std::ceil((z + radius) / dx_)));
  for (int j = j0; j <= j1; j++) {
    for (int i = i0; i <= i1; i++) {
      const float dxp = static_cast<float>(i) * dx_ - x;
      const float dzp = static_cast<float>(j) * dx_ - z;
      const float r = std::sqrt(dxp * dxp + dzp * dzp);
      if (r < radius) {
        h_[idx(i, j)] += intensity * 0.5f * (1.0f + std::cos(kPi * r / radius));
      }
    }
  }
}

void WaterSurface::step(float dt)
{
  if (!(dt > 0.0f) || !std::isfinite(dt)) {
    return;
  }
  const float c = std::max(p_.wave_speed, 1e-4f);
  /* Limite de estabilidade (CFL) do esquema explícito 2D: dt <= dx / (c * sqrt(2)). */
  const float dt_max = 0.9f * dx_ / (c * 1.41421356f);
  int sub = static_cast<int>(std::ceil(dt / dt_max));
  sub = std::min(std::max(sub, 1), kMaxSubsteps);
  /* Se o limite de subpassos for atingido, o tempo simulado é reduzido (nunca instável). */
  const float h = std::min(dt / static_cast<float>(sub), dt_max);
  substeps_ = sub;

  const float k = c * c / (dx_ * dx_);
  for (int s = 0; s < sub; s++) {
    for (int j = 0; j < n_; j++) {
      for (int i = 0; i < n_; i++) {
        /* Contorno de Neumann: vizinhos fora da grade repetem a borda (reflexão). */
        const float hc = h_[idx(i, j)];
        const float hl = h_[idx(std::max(i - 1, 0), j)];
        const float hr = h_[idx(std::min(i + 1, n_ - 1), j)];
        const float hd = h_[idx(i, std::max(j - 1, 0))];
        const float hu = h_[idx(i, std::min(j + 1, n_ - 1))];
        const float lap = hl + hr + hd + hu - 4.0f * hc;
        tmp_[idx(i, j)] = v_[idx(i, j)] + (k * lap - p_.damping * v_[idx(i, j)]) * h;
      }
    }
    v_.swap(tmp_);
    for (size_t q = 0; q < h_.size(); q++) {
      h_[q] += v_[q] * h; /* Euler simplético: usa a velocidade já atualizada */
    }
    time_ += h;
  }
}

float WaterSurface::height_at(float x, float z) const
{
  const float fx = std::min(std::max(x / dx_, 0.0f), static_cast<float>(n_ - 1));
  const float fz = std::min(std::max(z / dx_, 0.0f), static_cast<float>(n_ - 1));
  const int i = std::min(static_cast<int>(fx), n_ - 2);
  const int j = std::min(static_cast<int>(fz), n_ - 2);
  const float tx = fx - static_cast<float>(i);
  const float tz = fz - static_cast<float>(j);
  const float a = h_[idx(i, j)] * (1 - tx) + h_[idx(i + 1, j)] * tx;
  const float b = h_[idx(i, j + 1)] * (1 - tx) + h_[idx(i + 1, j + 1)] * tx;
  return a * (1 - tz) + b * tz;
}

float WaterSurface::total_height_at(float x, float z) const
{
  float amb = 0.0f;
  if (p_.ambient_amplitude != 0.0f && p_.ambient_wavelength > 0.0f) {
    const float k = 2.0f * kPi / p_.ambient_wavelength;
    /* Duas senoides em direções diferentes + deslocamento pela correnteza. */
    const float xs = x - p_.flow_x * time_;
    const float zs = z - p_.flow_z * time_;
    const float w = k * p_.ambient_speed;
    amb = p_.ambient_amplitude *
          (0.6f * std::sin(k * xs - w * time_) + 0.4f * std::sin(0.7f * k * (xs + zs) - 1.3f * w * time_));
  }
  return height_at(x, z) + amb;
}

double WaterSurface::energy() const
{
  const double c2 = static_cast<double>(p_.wave_speed) * p_.wave_speed;
  double e = 0.0;
  for (int j = 0; j < n_; j++) {
    for (int i = 0; i < n_; i++) {
      const double vv = v_[idx(i, j)];
      e += 0.5 * vv * vv;
      const double hc = h_[idx(i, j)];
      if (i + 1 < n_) {
        const double d = (h_[idx(i + 1, j)] - hc) / dx_;
        e += 0.5 * c2 * d * d;
      }
      if (j + 1 < n_) {
        const double d = (h_[idx(i, j + 1)] - hc) / dx_;
        e += 0.5 * c2 * d * d;
      }
    }
  }
  return e;
}

}  // namespace fanatic::renderer
