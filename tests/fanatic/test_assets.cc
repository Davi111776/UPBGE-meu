// Testes do Fanatic Assets (Módulo 6).
#include <cstdio>

#include "FA_Assets.h"

using namespace fanatic::assets;
static int g_fail = 0, g_n = 0;
#define CHECK(c) do { g_n++; if (!(c)) { g_fail++; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static Asset A(const char *id, AssetType t, const char *hash = "", unsigned long long size = 10, bool ex = true)
{
  Asset a;
  a.id = id; a.path = std::string("assets/") + id; a.type = t; a.hash = hash; a.size = size; a.exists = ex;
  return a;
}

int main()
{
  AssetRegistry r;
  r.add(A("level.scene", AssetType::Scene));
  r.add(A("rock.fbx", AssetType::Model));
  r.add(A("rock_a.png", AssetType::Texture, "abc", 100));
  r.add(A("rock_b.png", AssetType::Texture, "abc", 100)); /* duplicado de rock_a */
  r.add(A("old.png", AssetType::Texture, "zzz", 50));
  r.add(A("gone.wav", AssetType::Audio, "", 0, false));
  CHECK(!r.add(A("rock.fbx", AssetType::Model)) && !r.add(A("", AssetType::Model)));
  CHECK(r.add_dependency("level.scene", "rock.fbx") && r.add_dependency("rock.fbx", "rock_b.png"));
  CHECK(r.add_dependency("level.scene", "gone.wav"));
  CHECK(!r.add_dependency("a", "b") && !r.add_dependency("old.png", "old.png"));
  r.add_root("level.scene");
  auto un = r.unused();
  CHECK(un.size() == 2); /* rock_a.png e old.png */
  CHECK(r.missing().size() == 1 && r.broken_refs().size() == 1 && r.broken_refs()[0].second == "gone.wav");
  auto d = r.duplicates();
  CHECK(d.size() == 1 && d[0].canonical == "rock_a.png" && d[0].duplicates[0] == "rock_b.png");
  CHECK(r.merge_duplicates() == 1 && !r.find("rock_b.png"));
  CHECK(r.dependencies("rock.fbx").size() == 1 && r.dependencies("rock.fbx")[0] == "rock_a.png"); /* reapontado */
  CHECK(r.unused().size() == 1); /* só old.png agora */
  r.add_dependency("old.png", "level.scene");
  CHECK(!r.has_cycle());
  r.add_dependency("rock_a.png", "old.png");
  CHECK(r.has_cycle());
  AssetType tex = AssetType::Texture;
  CHECK(r.search("ROCK", &tex).size() == 1 && r.search("rock").size() == 2);

  std::string txt = r.save_manifest(), err;
  AssetRegistry r2;
  CHECK(r2.load_manifest(txt, &err) && r2.save_manifest() == txt);
  CHECK(!r2.load_manifest("asset x Texture 1 5 - p\ndep x y\n", &err) && r2.count() == r.count()); /* inválido: não altera */

  /* Texturas: valores de referência calculados à parte (mesmos do teste Python). */
  CHECK(estimate_bytes(1024, 1024, TexFormat::BC7) == 1398128);
  CHECK(estimate_bytes(1000, 600, TexFormat::ASTC_6x6) == 357248);
  CHECK(estimate_bytes(2048, 2048, TexFormat::RGBA8) == 22369620);
  CHECK(estimate_bytes(512, 512, TexFormat::BC1, false) == 131072);
  CHECK(detect_role("Rock_Normal.png") == TexRole::Normal && detect_role("wood_rough.jpg") == TexRole::Roughness);
  CHECK(detect_role("wall_ao.png") == TexRole::AO && detect_role("wall_color.png") == TexRole::Albedo);
  TexturePlan p = plan_texture("rock_albedo.png", 2048, 1024, false, Profile::Balanced, Platform::Desktop);
  CHECK(p.resized && p.new_w == 1024 && p.new_h == 512 && p.format == TexFormat::BC1);
  CHECK(p.bytes_after < p.bytes_before / 10);
  TexturePlan q = plan_texture("rock_n.png", 512, 512, false, Profile::Quality, Platform::Android);
  CHECK(!q.resized && q.role == TexRole::Normal && q.format == TexFormat::ASTC_4x4);
  TexturePlan s = plan_texture("x.png", 300, 100, true, Profile::Quality, Platform::Desktop, 256);
  CHECK(s.resized && s.new_w == 256 && s.new_h == 84 && s.format == TexFormat::BC7);
  TexturePlan t = plan_texture("x.png", 128, 128, true, Profile::Performance, Platform::Desktop, 2048);
  CHECK(!t.resized && t.new_w == 128); /* nunca amplia */
  std::printf("%d verificações, %d falhas\n", g_n, g_fail);
  return g_fail ? 1 : 0;
}
