/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Math.h"

namespace fanatic::renderer {

namespace {
struct Row {
  float x, y, z, w;
};
Row row(const float m[16], int i) { return {m[i], m[4 + i], m[8 + i], m[12 + i]}; }
Row add(Row a, Row b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
Row sub(Row a, Row b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
Plane to_plane(Row r)
{
  const float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
  const float inv = l > 1e-12f ? 1.0f / l : 1.0f;
  return {{r.x * inv, r.y * inv, r.z * inv}, r.w * inv};
}
}  // namespace

Frustum frustum_from_view_proj(const float m[16], bool zero_to_one_depth)
{
  const Row r0 = row(m, 0), r1 = row(m, 1), r2 = row(m, 2), r3 = row(m, 3);
  Frustum f;
  f.planes[0] = to_plane(add(r3, r0));
  f.planes[1] = to_plane(sub(r3, r0));
  f.planes[2] = to_plane(add(r3, r1));
  f.planes[3] = to_plane(sub(r3, r1));
  f.planes[4] = to_plane(zero_to_one_depth ? r2 : add(r3, r2));
  f.planes[5] = to_plane(sub(r3, r2));
  return f;
}

bool aabb_in_frustum(const Frustum &f, const AABB &box)
{
  for (const Plane &p : f.planes) {
    /* Vértice da caixa mais adiante na direção da normal. */
    const Vec3 v{p.n.x >= 0 ? box.max.x : box.min.x,
                 p.n.y >= 0 ? box.max.y : box.min.y,
                 p.n.z >= 0 ? box.max.z : box.min.z};
    if (dot(p.n, v) + p.d < 0.0f) {
      return false;
    }
  }
  return true;
}

}  // namespace fanatic::renderer
