/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Fanatic Assets (Módulo 6, lado de exportação/runtime): registro de assets,
 * dependências, duplicados, não usados e referências quebradas, mais as tabelas de
 * formatos de textura e a estimativa de memória.
 *
 * NÃO comprime texturas: só PLANEJA o formato (BC/ASTC/ETC2) e estima o tamanho.
 * Um encoder real (ex.: astcenc, etcpak, bc7enc) ainda não foi integrado.
 * O editor (addon Python) grava o manifesto de texto lido por `load_manifest`.
 */

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fanatic::assets {

enum class AssetType : unsigned char { Model, Texture, Material, Audio, Scene, Script, Other };
const char *asset_type_name(AssetType t);
bool parse_asset_type(const std::string &s, AssetType &out);

struct Asset {
  std::string id;   /* único; normalmente o caminho relativo */
  std::string path;
  AssetType type = AssetType::Other;
  std::string category;
  std::vector<std::string> collections, tags;
  uint64_t size = 0;
  std::string hash; /* hex do conteúdo; "" = desconhecido */
  bool exists = true;
};

struct DuplicateGroup {
  std::string canonical; /* menor id (estável) */
  std::vector<std::string> duplicates;
};

class AssetRegistry {
 public:
  bool add(const Asset &a); /* false: id vazio/duplicado */
  bool remove(const std::string &id);
  const Asset *find(const std::string &id) const;
  size_t count() const { return assets_.size(); }
  std::vector<std::string> ids() const;

  bool add_dependency(const std::string &from, const std::string &to); /* false: desconhecido/ciclo trivial */
  void add_root(const std::string &id) { roots_.insert(id); }
  std::vector<std::string> dependencies(const std::string &id) const;
  std::vector<std::string> dependents(const std::string &id) const;
  bool has_cycle() const;

  /** Busca: texto (id/path/tags, sem caixa), tipo e coleção opcionais. */
  std::vector<std::string> search(const std::string &text, const AssetType *type = nullptr,
                                  const std::string &collection = "") const;

  /** Não alcançáveis a partir das raízes (cenas/projeto). Sem raízes: tudo é "não usado". */
  std::vector<std::string> unused() const;
  std::vector<std::string> missing() const;
  /** Dependências cujo destino não existe em disco: pares (de, para). */
  std::vector<std::pair<std::string, std::string>> broken_refs() const;
  std::vector<DuplicateGroup> duplicates() const;
  /** Aponta as dependências dos duplicados para o canônico e remove os duplicados. */
  size_t merge_duplicates();

  /* Manifesto de texto (uma linha por item):
   *   asset <id> <Tipo> <existe 0|1> <tamanho> <hash|-> <path>
   *   dep <de> <para>        root <id>
   * ids não podem ter espaço. */
  bool load_manifest(const std::string &text, std::string *error = nullptr);
  std::string save_manifest() const;

 private:
  std::map<std::string, Asset> assets_;
  std::map<std::string, std::set<std::string>> deps_, rdeps_;
  std::set<std::string> roots_;
};

/* ------------------------------------------------------------------ Texturas */

enum class Platform : unsigned char { Desktop, Android };
enum class Profile : unsigned char { Performance, Balanced, Quality };
enum class TexRole : unsigned char { Albedo, Normal, Roughness, Metallic, AO, Emission, Alpha };
enum class TexFormat : unsigned char {
  RGBA8, R8, BC1, BC3, BC4, BC5, BC7, ETC2_RGB, ETC2_RGBA, EAC_R11, EAC_RG11, ASTC_4x4, ASTC_6x6, ASTC_8x8
};

const char *tex_format_name(TexFormat f);
TexRole detect_role(const std::string &name); /* por sufixo/palavra (_n, normal, rough, ao...) */
/** Bytes (com blocos alinhados) de toda a cadeia de mipmaps, ou só do nível 0. */
uint64_t estimate_bytes(int w, int h, TexFormat f, bool mips = true);
TexFormat choose_format(TexRole r, bool has_alpha, Profile p, Platform pl);

struct TexturePlan {
  TexRole role = TexRole::Albedo;
  int new_w = 0, new_h = 0;
  bool resized = false;
  TexFormat format = TexFormat::RGBA8;
  uint64_t bytes_before = 0; /* RGBA8 + mips no tamanho original */
  uint64_t bytes_after = 0;  /* formato planejado + mips no tamanho novo */
};

/** `target_res` 0 = limite do perfil; senão 256/512/1024/2048. Nunca amplia. */
TexturePlan plan_texture(const std::string &name, int w, int h, bool has_alpha, Profile p, Platform pl,
                         int target_res = 0);

}  // namespace fanatic::assets
