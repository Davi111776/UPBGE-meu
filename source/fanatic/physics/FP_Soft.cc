/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FP_Soft.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace fanatic::physics {

namespace {

/* Empurra `x` para fora dos colisores. Devolve a normal do contato (ou zero). */
Vec3 collide_point(Vec3 &x, float margin, const SimColliders &c)
{
  Vec3 normal{};
  for (const SphereCollider &s : c.spheres) {
    const Vec3 d = x - s.center;
    const float r = s.radius + margin;
    const float l = length(d);
    if (l < r) {
      const Vec3 n = l > 1e-9f ? d * (1.0f / l) : Vec3{0, 1, 0};
      x = s.center + n * r;
      normal = n;
    }
  }
  for (const BoxCollider &b : c.boxes) {
    if (x.x > b.min.x - margin && x.x < b.max.x + margin && x.y > b.min.y - margin &&
        x.y < b.max.y + margin && x.z > b.min.z - margin && x.z < b.max.z + margin)
    {
      /* Sai pela face mais próxima. */
      const float dx0 = x.x - (b.min.x - margin), dx1 = (b.max.x + margin) - x.x;
      const float dy0 = x.y - (b.min.y - margin), dy1 = (b.max.y + margin) - x.y;
      const float dz0 = x.z - (b.min.z - margin), dz1 = (b.max.z + margin) - x.z;
      const float m = std::min({dx0, dx1, dy0, dy1, dz0, dz1});
      if (m == dx0) { x.x = b.min.x - margin; normal = {-1, 0, 0}; }
      else if (m == dx1) { x.x = b.max.x + margin; normal = {1, 0, 0}; }
      else if (m == dy0) { x.y = b.min.y - margin; normal = {0, -1, 0}; }
      else if (m == dy1) { x.y = b.max.y + margin; normal = {0, 1, 0}; }
      else if (m == dz0) { x.z = b.min.z - margin; normal = {0, 0, -1}; }
      else { x.z = b.max.z + margin; normal = {0, 0, 1}; }
    }
  }
  if (c.has_ground && x.y < c.ground_y + margin) {
    x.y = c.ground_y + margin;
    normal = {0, 1, 0};
  }
  return normal;
}

/* Atrito simplificado: a parte da velocidade que entra no colisor é descartada e
 * uma fração `friction` da velocidade tangencial é removida. */
void apply_contact_friction(Vec3 &v, Vec3 n, float friction)
{
  const float vn = dot(v, n);
  const Vec3 vt = (v - n * vn) * (1.0f - friction);
  v = vn < 0.0f ? vt : vt + n * vn;
}

}  // namespace

/* ------------------------------------------------------------------ cloth */

ClothSim::ClothSim(const ClothDesc &d, int max_particles) : desc_(d)
{
  if (d.cols < 2 || d.rows < 2 || d.cols * d.rows > max_particles || !(d.spacing > 0.0f) ||
      !(d.total_mass > 0.0f))
  {
    return;
  }
  desc_.substeps = std::max(d.substeps, 1);
  const int n = d.cols * d.rows;
  inv_mass_ = static_cast<float>(n) / d.total_mass;
  const Vec3 u = normalized(d.axis_u), v = normalized(d.axis_v);
  x_.resize(n);
  for (int r = 0; r < d.rows; r++)
    for (int c = 0; c < d.cols; c++)
      x_[index(c, r)] = d.origin + u * (c * d.spacing) + v * (r * d.spacing);
  prev_ = x_;
  v_.assign(n, Vec3{});
  w_.assign(n, inv_mass_);

  auto add = [&](int c0, int r0, int c1, int r1, int kind) {
    if (c1 >= d.cols || r1 >= d.rows) return;
    const int a = index(c0, r0), b = index(c1, r1);
    edges_.push_back({a, b, length(x_[a] - x_[b]), kind});
  };
  for (int r = 0; r < d.rows; r++)
    for (int c = 0; c < d.cols; c++) {
      add(c, r, c + 1, r, 0);
      add(c, r, c, r + 1, 0);
      add(c, r, c + 1, r + 1, 1);
      if (c + 1 < d.cols && r + 1 < d.rows) {
        const int a = index(c + 1, r), b = index(c, r + 1);
        edges_.push_back({a, b, length(x_[a] - x_[b]), 1});
      }
      add(c, r, c + 2, r, 2);
      add(c, r, c, r + 2, 2);
    }
  for (int r = 0; r + 1 < d.rows; r++)
    for (int c = 0; c + 1 < d.cols; c++) {
      const uint32_t a = index(c, r), b = index(c + 1, r), cc = index(c, r + 1), dd = index(c + 1, r + 1);
      tris_.insert(tris_.end(), {a, b, cc, b, dd, cc});
    }
  valid_ = true;
}

void ClothSim::substep(float h, const SimColliders &col, const WindField *wind, float time)
{
  const int n = static_cast<int>(x_.size());
  std::vector<Vec3> accel(n, desc_.gravity);

  /* Vento: força aerodinâmica por triângulo, dividida entre os 3 vértices. */
  if (wind && desc_.air_drag > 0.0f) {
    for (size_t t = 0; t + 2 < tris_.size(); t += 3) {
      const uint32_t a = tris_[t], b = tris_[t + 1], c = tris_[t + 2];
      const Vec3 nrm = cross(x_[b] - x_[a], x_[c] - x_[a]);
      const float area2 = length(nrm);
      if (area2 < 1e-9f) continue;
      const Vec3 un = nrm * (1.0f / area2);
      const Vec3 centroid = (x_[a] + x_[b] + x_[c]) * (1.0f / 3.0f);
      const Vec3 vt = (v_[a] + v_[b] + v_[c]) * (1.0f / 3.0f);
      const Vec3 rel = wind->velocity_at(centroid, time) - vt;
      const float f = desc_.air_drag * 0.5f * area2 * dot(rel, un);
      const Vec3 force = un * f;
      const float per_vertex_mass = 1.0f / inv_mass_;
      for (uint32_t i : {a, b, c}) accel[i] += force * (1.0f / (3.0f * per_vertex_mass));
    }
  }

  for (int i = 0; i < n; i++) {
    prev_[i] = x_[i];
    if (w_[i] > 0.0f) {
      v_[i] += accel[i] * h;
      x_[i] += v_[i] * h;
    }
  }

  /* Restrições de distância (XPBD, 1 iteração por subpasso). */
  const float a_stretch = desc_.stretch_compliance / (h * h);
  const float a_bend = desc_.bend_compliance / (h * h);
  for (int it = 0; it < std::max(desc_.iterations, 1); it++) {
    for (const Edge &e : edges_) {
      const float wa = w_[e.a], wb = w_[e.b];
      if (wa + wb == 0.0f) continue;
      Vec3 d = x_[e.a] - x_[e.b];
      const float l = length(d);
      if (l < 1e-9f) continue;
      const float alpha = e.kind == 2 ? a_bend : a_stretch;
      const float dl = (e.rest - l) / (wa + wb + alpha); /* lambda = -C/(w+alpha), C = l - rest */
      d = d * (1.0f / l);
      x_[e.a] += d * (dl * wa);
      x_[e.b] += d * (-dl * wb);
    }
  }

  /* Colisões e atrito. */
  std::vector<Vec3> normals(n);
  for (int i = 0; i < n; i++) {
    if (w_[i] > 0.0f) normals[i] = collide_point(x_[i], desc_.thickness, col);
  }
  const float damp = std::exp(-desc_.damping * h);
  for (int i = 0; i < n; i++) {
    if (w_[i] == 0.0f) {
      v_[i] = Vec3{};
      continue;
    }
    v_[i] = (x_[i] - prev_[i]) * (1.0f / h) * damp;
    if (length(normals[i]) > 0.0f) apply_contact_friction(v_[i], normals[i], col.friction);
  }
}

void ClothSim::step(float dt, const SimColliders &col, const WindField *wind, float time)
{
  if (!valid_ || !(dt > 0.0f)) return;
  const float h = dt / static_cast<float>(desc_.substeps);
  for (int s = 0; s < desc_.substeps; s++) substep(h, col, wind, time + h * s);
}

std::vector<Vec3> ClothSim::normals() const
{
  std::vector<Vec3> n(x_.size());
  for (size_t t = 0; t + 2 < tris_.size(); t += 3) {
    const Vec3 f = cross(x_[tris_[t + 1]] - x_[tris_[t]], x_[tris_[t + 2]] - x_[tris_[t]]);
    for (int k = 0; k < 3; k++) n[tris_[t + k]] += f;
  }
  for (Vec3 &v : n) v = normalized(v);
  return n;
}

float ClothSim::max_stretch_ratio() const
{
  float worst = 1.0f;
  for (const Edge &e : edges_) {
    if (e.kind != 0) continue;
    worst = std::max(worst, length(x_[e.a] - x_[e.b]) / e.rest);
  }
  return worst;
}

bool ClothSim::all_finite() const
{
  for (const Vec3 &p : x_)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
  return true;
}

/* -------------------------------------------------------------- soft body */

namespace {
void make_icosphere(int subdiv, float radius, std::vector<Vec3> &verts, std::vector<uint32_t> &tris)
{
  const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
  verts = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
           {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  tris = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
          3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
  for (Vec3 &v : verts) v = normalized(v);
  for (int s = 0; s < subdiv; s++) {
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> cache;
    auto mid = [&](uint32_t a, uint32_t b) {
      const auto key = std::make_pair(std::min(a, b), std::max(a, b));
      auto it = cache.find(key);
      if (it != cache.end()) return it->second;
      verts.push_back(normalized((verts[a] + verts[b]) * 0.5f));
      return cache[key] = static_cast<uint32_t>(verts.size() - 1);
    };
    std::vector<uint32_t> next;
    for (size_t i = 0; i < tris.size(); i += 3) {
      const uint32_t a = tris[i], b = tris[i + 1], c = tris[i + 2];
      const uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
      next.insert(next.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
    }
    tris.swap(next);
  }
  for (Vec3 &v : verts) v = v * radius;
}

float mesh_volume(const std::vector<Vec3> &x, const std::vector<uint32_t> &t)
{
  float v = 0.0f;
  for (size_t i = 0; i + 2 < t.size(); i += 3) v += dot(x[t[i]], cross(x[t[i + 1]], x[t[i + 2]]));
  return v / 6.0f;
}
}  // namespace

SoftBodySim::SoftBodySim(const SoftBodyDesc &d, int max_particles) : desc_(d)
{
  if (d.subdivisions < 0 || d.subdivisions > 3 || !(d.radius > 0.0f) || !(d.total_mass > 0.0f)) return;
  make_icosphere(d.subdivisions, d.radius, x_, tris_);
  if (static_cast<int>(x_.size()) > max_particles) {
    x_.clear();
    tris_.clear();
    return;
  }
  if (mesh_volume(x_, tris_) < 0.0f) { /* garante triângulos para fora */
    for (size_t i = 0; i + 2 < tris_.size(); i += 3) std::swap(tris_[i + 1], tris_[i + 2]);
  }
  v0_ = mesh_volume(x_, tris_);
  std::map<std::pair<uint32_t, uint32_t>, bool> seen;
  for (size_t i = 0; i + 2 < tris_.size(); i += 3)
    for (int k = 0; k < 3; k++) {
      const uint32_t a = tris_[i + k], b = tris_[i + (k + 1) % 3];
      const auto key = std::make_pair(std::min(a, b), std::max(a, b));
      if (seen.emplace(key, true).second) edges_.push_back({(int)key.first, (int)key.second, length(x_[a] - x_[b])});
    }
  inv_mass_ = static_cast<float>(x_.size()) / d.total_mass;
  for (Vec3 &p : x_) p = p + d.center;
  prev_ = x_;
  v_.assign(x_.size(), Vec3{});
  valid_ = true;
}

void SoftBodySim::step(float dt, const SimColliders &col)
{
  if (!valid_ || !(dt > 0.0f)) return;
  const int n = static_cast<int>(x_.size());
  const int sub = std::max(desc_.substeps, 1);
  const float h = dt / static_cast<float>(sub);
  const float a_edge = desc_.edge_compliance / (h * h);
  const float a_vol = desc_.volume_compliance / (h * h);
  const float target = desc_.pressure * v0_;
  const float damp = std::exp(-desc_.damping * h);
  std::vector<Vec3> grad(n);
  std::vector<Vec3> normals(n);

  for (int s = 0; s < sub; s++) {
    for (int i = 0; i < n; i++) {
      prev_[i] = x_[i];
      v_[i] += desc_.gravity * h;
      x_[i] += v_[i] * h;
    }
    for (const Edge &e : edges_) {
      Vec3 d = x_[e.a] - x_[e.b];
      const float l = length(d);
      if (l < 1e-9f) continue;
      const float dl = (e.rest - l) / (2.0f * inv_mass_ + a_edge);
      d = d * (1.0f / l);
      x_[e.a] += d * (dl * inv_mass_);
      x_[e.b] += d * (-dl * inv_mass_);
    }
    /* Volume global: C = V - alvo; gradiente por vértice = soma dos produtos vetoriais. */
    std::fill(grad.begin(), grad.end(), Vec3{});
    for (size_t i = 0; i + 2 < tris_.size(); i += 3) {
      const uint32_t a = tris_[i], b = tris_[i + 1], c = tris_[i + 2];
      grad[a] += cross(x_[b], x_[c]) * (1.0f / 6.0f);
      grad[b] += cross(x_[c], x_[a]) * (1.0f / 6.0f);
      grad[c] += cross(x_[a], x_[b]) * (1.0f / 6.0f);
    }
    float denom = a_vol;
    for (int i = 0; i < n; i++) denom += inv_mass_ * dot(grad[i], grad[i]);
    if (denom > 1e-12f) {
      const float lambda = -(mesh_volume(x_, tris_) - target) / denom;
      for (int i = 0; i < n; i++) x_[i] += grad[i] * (lambda * inv_mass_);
    }
    for (int i = 0; i < n; i++) normals[i] = collide_point(x_[i], 0.0f, col);
    for (int i = 0; i < n; i++) {
      v_[i] = (x_[i] - prev_[i]) * (1.0f / h) * damp;
      if (length(normals[i]) > 0.0f) apply_contact_friction(v_[i], normals[i], col.friction);
    }
  }
}

float SoftBodySim::volume() const { return mesh_volume(x_, tris_); }

float SoftBodySim::height() const
{
  float lo = 1e30f, hi = -1e30f;
  for (const Vec3 &p : x_) {
    lo = std::min(lo, p.y);
    hi = std::max(hi, p.y);
  }
  return hi - lo;
}

Vec3 SoftBodySim::center_of_mass() const
{
  Vec3 c{};
  for (const Vec3 &p : x_) c += p;
  return x_.empty() ? c : c * (1.0f / static_cast<float>(x_.size()));
}

bool SoftBodySim::all_finite() const
{
  for (const Vec3 &p : x_)
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
  return true;
}

}  // namespace fanatic::physics
