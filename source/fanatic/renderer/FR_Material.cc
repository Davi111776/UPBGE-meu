/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Material.h"

#include <cmath>

namespace fanatic::renderer {

namespace {
bool finite(float v) { return std::isfinite(v) != 0; }
bool finite3(Vec3 v) { return finite(v.x) && finite(v.y) && finite(v.z); }
}  // namespace

std::vector<MaterialIssue> validate_material(const MaterialDesc &m)
{
  std::vector<MaterialIssue> out;
  auto err = [&](const char *msg) { out.push_back({Severity::Error, msg}); };
  auto warn = [&](const char *msg) { out.push_back({Severity::Warning, msg}); };
  auto info = [&](const char *msg) { out.push_back({Severity::Info, msg}); };

  if (!finite3(m.base_color) || !finite3(m.emission) || !finite(m.alpha) || !finite(m.roughness) ||
      !finite(m.metallic) || !finite(m.emission_strength) || !finite(m.alpha_cutoff))
  {
    err("Valor não finito (NaN/Inf) no material.");
    return out;
  }
  if (m.alpha < 0.0f || m.alpha > 1.0f) {
    err("alpha fora de [0,1].");
  }
  if (m.roughness < 0.0f || m.roughness > 1.0f) {
    err("roughness fora de [0,1].");
  }
  if (m.metallic < 0.0f || m.metallic > 1.0f) {
    err("metallic fora de [0,1].");
  }
  if (m.emission_strength < 0.0f) {
    err("emission_strength negativa.");
  }
  if (m.alpha_mode == AlphaMode::Clip && (m.alpha_cutoff <= 0.0f || m.alpha_cutoff > 1.0f)) {
    err("alpha_cutoff precisa estar em (0,1] no modo Clip.");
  }
  if (m.emission_strength > 0.0f && m.emission.x == 0.0f && m.emission.y == 0.0f &&
      m.emission.z == 0.0f && m.emission_tex < 0)
  {
    warn("emission_strength > 0 mas a cor de emissão é preta e não há textura: sem efeito.");
  }
  if (m.alpha_mode == AlphaMode::Blend && m.alpha >= 1.0f && m.base_color_tex < 0) {
    info("Modo Blend com alpha 1 e sem textura: use Opaque (evita ordenação e overdraw).");
  }
  if (m.alpha_mode == AlphaMode::Opaque && m.alpha < 1.0f) {
    warn("alpha < 1 será ignorado no modo Opaque.");
  }
  if ((m.kind == MaterialKind::Glass || m.kind == MaterialKind::Water ||
       m.kind == MaterialKind::Translucent) &&
      m.alpha_mode == AlphaMode::Opaque)
  {
    warn("Vidro/água/translúcido em modo Opaque não será transparente.");
  }
  if (m.alpha_mode == AlphaMode::Blend && m.two_sided) {
    warn("Blend de duas faces tende a ter erro de ordenação e overdraw alto.");
  }
  return out;
}

bool material_is_usable(const std::vector<MaterialIssue> &issues)
{
  for (const MaterialIssue &i : issues) {
    if (i.severity == Severity::Error) {
      return false;
    }
  }
  return true;
}

uint64_t pipeline_key(const MaterialDesc &m)
{
  uint64_t k = 0;
  k |= static_cast<uint64_t>(m.alpha_mode);              /* bits 0-1 */
  k |= static_cast<uint64_t>(m.two_sided ? 1 : 0) << 2;  /* bit 2 */
  k |= static_cast<uint64_t>(m.kind) << 3;               /* bits 3-5 */
  k |= static_cast<uint64_t>(m.base_color_tex >= 0) << 6;
  k |= static_cast<uint64_t>(m.normal_tex >= 0) << 7;
  k |= static_cast<uint64_t>(m.metallic_roughness_tex >= 0) << 8;
  k |= static_cast<uint64_t>(m.emission_tex >= 0) << 9;
  return k;
}

}  // namespace fanatic::renderer
