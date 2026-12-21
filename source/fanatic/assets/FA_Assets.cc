/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FA_Assets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <functional>
#include <sstream>

namespace fanatic::assets {

static const char *kTypeNames[] = {"Model", "Texture", "Material", "Audio", "Scene", "Script", "Other"};
const char *asset_type_name(AssetType t) { return kTypeNames[(int)t]; }
bool parse_asset_type(const std::string &s, AssetType &out)
{
  for (int i = 0; i < 7; i++) {
    if (s == kTypeNames[i]) {
      out = (AssetType)i;
      return true;
    }
  }
  return false;
}

static std::string lower(std::string s)
{
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

/* ----------------------------------------------------------------- Registro */

bool AssetRegistry::add(const Asset &a)
{
  if (a.id.empty() || assets_.count(a.id)) return false;
  assets_[a.id] = a;
  return true;
}

bool AssetRegistry::remove(const std::string &id)
{
  if (!assets_.erase(id)) return false;
  roots_.erase(id);
  deps_.erase(id);
  for (auto &kv : deps_) kv.second.erase(id);
  rdeps_.erase(id);
  for (auto &kv : rdeps_) kv.second.erase(id);
  return true;
}

const Asset *AssetRegistry::find(const std::string &id) const
{
  auto it = assets_.find(id);
  return it == assets_.end() ? nullptr : &it->second;
}

std::vector<std::string> AssetRegistry::ids() const
{
  std::vector<std::string> v;
  for (auto &kv : assets_) v.push_back(kv.first);
  return v;
}

bool AssetRegistry::add_dependency(const std::string &from, const std::string &to)
{
  if (from == to || !assets_.count(from) || !assets_.count(to)) return false;
  deps_[from].insert(to);
  rdeps_[to].insert(from);
  return true;
}

std::vector<std::string> AssetRegistry::dependencies(const std::string &id) const
{
  auto it = deps_.find(id);
  return it == deps_.end() ? std::vector<std::string>() : std::vector<std::string>(it->second.begin(), it->second.end());
}
std::vector<std::string> AssetRegistry::dependents(const std::string &id) const
{
  auto it = rdeps_.find(id);
  return it == rdeps_.end() ? std::vector<std::string>() : std::vector<std::string>(it->second.begin(), it->second.end());
}

bool AssetRegistry::has_cycle() const
{
  std::map<std::string, int> state; /* 1 = visitando, 2 = pronto */
  std::function<bool(const std::string &)> dfs = [&](const std::string &n) {
    state[n] = 1;
    auto it = deps_.find(n);
    if (it != deps_.end()) {
      for (const std::string &m : it->second) {
        if (state[m] == 1) return true;
        if (state[m] == 0 && dfs(m)) return true;
      }
    }
    state[n] = 2;
    return false;
  };
  for (auto &kv : assets_) {
    if (state[kv.first] == 0 && dfs(kv.first)) return true;
  }
  return false;
}

std::vector<std::string> AssetRegistry::search(const std::string &text, const AssetType *type,
                                               const std::string &collection) const
{
  const std::string q = lower(text);
  std::vector<std::string> out;
  for (auto &kv : assets_) {
    const Asset &a = kv.second;
    if (type && a.type != *type) continue;
    if (!collection.empty() && std::find(a.collections.begin(), a.collections.end(), collection) == a.collections.end()) continue;
    if (!q.empty()) {
      bool hit = lower(a.id).find(q) != std::string::npos || lower(a.path).find(q) != std::string::npos;
      for (const std::string &t : a.tags) hit |= lower(t).find(q) != std::string::npos;
      if (!hit) continue;
    }
    out.push_back(kv.first);
  }
  return out;
}

std::vector<std::string> AssetRegistry::unused() const
{
  std::set<std::string> seen;
  std::vector<std::string> st(roots_.begin(), roots_.end());
  while (!st.empty()) {
    std::string n = st.back();
    st.pop_back();
    if (!assets_.count(n) || !seen.insert(n).second) continue;
    auto it = deps_.find(n);
    if (it != deps_.end()) st.insert(st.end(), it->second.begin(), it->second.end());
  }
  std::vector<std::string> out;
  for (auto &kv : assets_) {
    if (!seen.count(kv.first)) out.push_back(kv.first);
  }
  return out;
}

std::vector<std::string> AssetRegistry::missing() const
{
  std::vector<std::string> out;
  for (auto &kv : assets_) {
    if (!kv.second.exists) out.push_back(kv.first);
  }
  return out;
}

std::vector<std::pair<std::string, std::string>> AssetRegistry::broken_refs() const
{
  std::vector<std::pair<std::string, std::string>> out;
  for (auto &kv : deps_) {
    for (const std::string &to : kv.second) {
      const Asset *a = find(to);
      if (a && !a->exists) out.push_back({kv.first, to});
    }
  }
  return out;
}

std::vector<DuplicateGroup> AssetRegistry::duplicates() const
{
  std::map<std::pair<uint64_t, std::string>, std::vector<std::string>> g;
  for (auto &kv : assets_) {
    const Asset &a = kv.second;
    if (a.hash.empty() || !a.exists) continue; /* sem hash: não afirma duplicidade */
    g[{a.size, a.hash}].push_back(kv.first);
  }
  std::vector<DuplicateGroup> out;
  for (auto &kv : g) {
    if (kv.second.size() < 2) continue;
    std::vector<std::string> v = kv.second; /* já ordenado pelo map de ids */
    DuplicateGroup d;
    d.canonical = v.front();
    d.duplicates.assign(v.begin() + 1, v.end());
    out.push_back(d);
  }
  return out;
}

size_t AssetRegistry::merge_duplicates()
{
  size_t n = 0;
  for (const DuplicateGroup &g : duplicates()) {
    for (const std::string &d : g.duplicates) {
      for (const std::string &from : dependents(d)) {
        if (from != g.canonical) add_dependency(from, g.canonical);
      }
      for (const std::string &to : dependencies(d)) {
        if (to != g.canonical) add_dependency(g.canonical, to);
      }
      if (roots_.count(d)) roots_.insert(g.canonical);
      remove(d);
      n++;
    }
  }
  return n;
}

bool AssetRegistry::load_manifest(const std::string &text, std::string *error)
{
  AssetRegistry tmp;
  std::vector<std::pair<std::string, std::string>> deps;
  std::vector<std::string> roots;
  std::istringstream in(text);
  std::string line;
  int ln = 0;
  auto fail = [&](const std::string &m) {
    if (error) *error = "linha " + std::to_string(ln) + ": " + m;
    return false;
  };
  while (std::getline(in, line)) {
    ln++;
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ls(line);
    std::string cmd;
    ls >> cmd;
    if (cmd == "asset") {
      Asset a;
      std::string type, hash;
      int ex = 1;
      if (!(ls >> a.id >> type >> ex >> a.size >> hash)) return fail("asset incompleto");
      if (!parse_asset_type(type, a.type)) return fail("tipo desconhecido: " + type);
      a.hash = hash == "-" ? "" : hash;
      a.exists = ex != 0;
      std::getline(ls, a.path);
      if (!a.path.empty() && a.path[0] == ' ') a.path.erase(0, 1);
      if (!tmp.add(a)) return fail("id vazio ou duplicado: " + a.id);
    }
    else if (cmd == "dep") {
      std::string a, b;
      if (!(ls >> a >> b)) return fail("dep incompleto");
      deps.push_back({a, b});
    }
    else if (cmd == "root") {
      std::string r;
      if (!(ls >> r)) return fail("root incompleto");
      roots.push_back(r);
    }
    else {
      return fail("comando desconhecido: " + cmd);
    }
  }
  for (auto &d : deps) {
    if (!tmp.add_dependency(d.first, d.second)) return fail("dependência inválida: " + d.first + " -> " + d.second);
  }
  for (auto &r : roots) {
    if (!tmp.find(r)) return fail("raiz desconhecida: " + r);
    tmp.add_root(r);
  }
  *this = std::move(tmp);
  return true;
}

std::string AssetRegistry::save_manifest() const
{
  std::ostringstream o;
  o << "# fanatic assets v1\n";
  for (auto &kv : assets_) {
    const Asset &a = kv.second;
    o << "asset " << a.id << ' ' << asset_type_name(a.type) << ' ' << (a.exists ? 1 : 0) << ' ' << a.size << ' '
      << (a.hash.empty() ? "-" : a.hash) << ' ' << a.path << '\n';
  }
  for (auto &kv : deps_) {
    for (const std::string &to : kv.second) o << "dep " << kv.first << ' ' << to << '\n';
  }
  for (const std::string &r : roots_) o << "root " << r << '\n';
  return o.str();
}

/* ------------------------------------------------------------------ Texturas */

static const char *kFmtNames[] = {"RGBA8", "R8", "BC1", "BC3", "BC4", "BC5", "BC7", "ETC2_RGB", "ETC2_RGBA",
                                  "EAC_R11", "EAC_RG11", "ASTC_4x4", "ASTC_6x6", "ASTC_8x8"};
const char *tex_format_name(TexFormat f) { return kFmtNames[(int)f]; }

struct BlockInfo {
  int bw, bh, bytes;
};
static BlockInfo block_info(TexFormat f)
{
  switch (f) {
    case TexFormat::RGBA8: return {1, 1, 4};
    case TexFormat::R8: return {1, 1, 1};
    case TexFormat::BC1: case TexFormat::BC4: case TexFormat::ETC2_RGB: case TexFormat::EAC_R11: return {4, 4, 8};
    case TexFormat::BC3: case TexFormat::BC5: case TexFormat::BC7: case TexFormat::ETC2_RGBA:
    case TexFormat::EAC_RG11: case TexFormat::ASTC_4x4: return {4, 4, 16};
    case TexFormat::ASTC_6x6: return {6, 6, 16};
    default: return {8, 8, 16};
  }
}

uint64_t estimate_bytes(int w, int h, TexFormat f, bool mips)
{
  if (w < 1 || h < 1) return 0;
  const BlockInfo b = block_info(f);
  uint64_t total = 0;
  for (;;) {
    const uint64_t bx = (uint64_t)(w + b.bw - 1) / b.bw, by = (uint64_t)(h + b.bh - 1) / b.bh;
    total += bx * by * b.bytes;
    if (!mips || (w == 1 && h == 1)) break;
    w = std::max(1, w / 2);
    h = std::max(1, h / 2);
  }
  return total;
}

TexRole detect_role(const std::string &name)
{
  const std::string n = lower(name);
  auto has = [&](const char *s) { return n.find(s) != std::string::npos; };
  auto ends = [&](const char *s) {
    const std::string x = s;
    return n.size() >= x.size() && n.compare(n.size() - x.size(), x.size(), x) == 0;
  };
  /* ignora extensão */
  std::string base = n;
  const size_t dot = base.rfind('.');
  if (dot != std::string::npos) base = base.substr(0, dot);
  auto bends = [&](const char *s) {
    const std::string x = s;
    return base.size() >= x.size() && base.compare(base.size() - x.size(), x.size(), x) == 0;
  };
  (void)ends;
  if (has("normal") || bends("_n") || bends("_nrm") || bends("_nor")) return TexRole::Normal;
  if (has("rough") || bends("_r")) return TexRole::Roughness;
  if (has("metal") || bends("_m")) return TexRole::Metallic;
  if (has("ambientocclusion") || has("_ao") || bends("ao")) return TexRole::AO;
  if (has("emi") || bends("_e")) return TexRole::Emission;
  if (has("opacity") || has("alpha") || bends("_a")) return TexRole::Alpha;
  return TexRole::Albedo;
}

TexFormat choose_format(TexRole r, bool alpha, Profile p, Platform pl)
{
  const bool desk = pl == Platform::Desktop;
  const int pi = (int)p; /* 0 perf, 1 bal, 2 qual */
  switch (r) {
    case TexRole::Normal:
      if (desk) return TexFormat::BC5;
      return pi == 0 ? TexFormat::EAC_RG11 : TexFormat::ASTC_4x4;
    case TexRole::Roughness: case TexRole::Metallic: case TexRole::AO: case TexRole::Alpha:
      if (desk) return TexFormat::BC4;
      return pi == 2 ? TexFormat::ASTC_4x4 : TexFormat::EAC_R11;
    default: /* Albedo, Emission */
      if (r == TexRole::Emission) alpha = false;
      if (desk) {
        if (alpha) return pi == 0 ? TexFormat::BC3 : TexFormat::BC7;
        return pi == 2 ? TexFormat::BC7 : TexFormat::BC1;
      }
      if (pi == 0) return alpha ? TexFormat::ETC2_RGBA : TexFormat::ETC2_RGB;
      return pi == 1 ? TexFormat::ASTC_6x6 : TexFormat::ASTC_4x4;
  }
}

static int profile_cap(Profile p, TexRole r)
{
  const bool primary = r == TexRole::Albedo || r == TexRole::Normal;
  switch (p) {
    case Profile::Performance: return primary ? 512 : 256;
    case Profile::Balanced: return primary ? 1024 : 512;
    default: return 2048;
  }
}

TexturePlan plan_texture(const std::string &name, int w, int h, bool has_alpha, Profile p, Platform pl, int target_res)
{
  TexturePlan t;
  t.role = detect_role(name);
  const int cap = target_res > 0 ? target_res : profile_cap(p, t.role);
  t.new_w = w;
  t.new_h = h;
  const int longest = std::max(w, h);
  if (longest > cap) {
    const double s = (double)cap / longest;
    t.new_w = std::max(4, (int)std::lround(w * s / 4.0) * 4);
    t.new_h = std::max(4, (int)std::lround(h * s / 4.0) * 4);
    t.new_w = std::min(t.new_w, w);
    t.new_h = std::min(t.new_h, h);
    t.resized = true;
  }
  t.format = choose_format(t.role, has_alpha, p, pl);
  t.bytes_before = estimate_bytes(w, h, TexFormat::RGBA8, true);
  t.bytes_after = estimate_bytes(t.new_w, t.new_h, t.format, true);
  return t;
}

}  // namespace fanatic::assets
