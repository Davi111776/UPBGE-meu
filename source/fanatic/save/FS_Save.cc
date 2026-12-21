/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FS_Save.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#if defined(_WIN32)
#  include <io.h>
#else
#  include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace fanatic::save {

const char *error_name(SaveError e)
{
  switch (e) {
    case SaveError::Ok: return "Ok";
    case SaveError::NotFound: return "NotFound";
    case SaveError::IoError: return "IoError";
    case SaveError::NotASave: return "NotASave";
    case SaveError::Corrupt: return "Corrupt";
    case SaveError::TooNew: return "TooNew";
    case SaveError::MigrationFailed: return "MigrationFailed";
    case SaveError::BadSlotId: return "BadSlotId";
  }
  return "?";
}

/* ---------------------------------------------------------------- SlotMeta */

Value SlotMeta::to_value() const
{
  Value v = Value::object();
  v.set("kind", "save");
  v.set("slot_id", slot_id);
  v.set("name", name);
  v.set("scene", scene);
  v.set("checkpoint", checkpoint);
  v.set("timestamp", (long long)timestamp);
  v.set("playtime_s", playtime_s);
  v.set("progress", progress);
  v.set("data_version", data_version);
  v.set("autosave", autosave);
  if (!extra.is_null()) v.set("extra", extra);
  return v;
}

SlotMeta SlotMeta::from_value(const Value &v)
{
  SlotMeta m;
  m.slot_id = v.get("slot_id").as_string();
  m.name = v.get("name").as_string();
  m.scene = v.get("scene").as_string();
  m.checkpoint = v.get("checkpoint").as_string();
  m.timestamp = v.get("timestamp").as_int();
  m.playtime_s = v.get("playtime_s").as_double();
  m.progress = std::min(1.0, std::max(0.0, v.get("progress").as_double()));
  m.data_version = (int)v.get("data_version").as_int(1);
  m.autosave = v.get("autosave").as_bool();
  m.extra = v.get("extra");
  return m;
}

/* ------------------------------------------------------------------- CRC32 */

uint32_t crc32(const void *data, size_t n, uint32_t seed)
{
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = true;
  }
  const unsigned char *p = (const unsigned char *)data;
  uint32_t c = ~seed;
  for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return ~c;
}

/* --------------------------------------------------------------- Contêiner */

std::string encode_container(const Value &meta, const Value &data)
{
  std::string payload = meta.to_json() + "\n" + data.to_json() + "\n";
  char head[96];
  std::snprintf(head, sizeof head, "FSAVE %d %08x %zu\n", kFormatVersion, crc32(payload.data(), payload.size()),
                payload.size());
  return std::string(head) + payload;
}

SaveError decode_container(const std::string &bytes, Value *meta, Value *data, std::string *msg, bool verify_crc)
{
  auto bad = [&](SaveError e, const char *m) {
    if (msg) *msg = m;
    return e;
  };
  if (bytes.compare(0, 6, "FSAVE ") != 0) return bad(SaveError::NotASave, "não é um arquivo de save do Fanatic");
  size_t nl = bytes.find('\n');
  if (nl == std::string::npos || nl > 80) return bad(SaveError::Corrupt, "cabeçalho incompleto");
  int fmt = 0;
  unsigned crc = 0;
  unsigned long long len = 0;
  if (std::sscanf(bytes.substr(0, nl).c_str(), "FSAVE %d %x %llu", &fmt, &crc, &len) != 3 || fmt < 1)
    return bad(SaveError::Corrupt, "cabeçalho inválido");
  if (fmt > kFormatVersion) return bad(SaveError::TooNew, "save criado por uma versão mais nova do formato");
  if (bytes.size() - nl - 1 != len) return bad(SaveError::Corrupt, "tamanho não confere (arquivo truncado?)");
  const char *pl = bytes.data() + nl + 1;
  if (verify_crc && crc32(pl, (size_t)len) != crc) return bad(SaveError::Corrupt, "CRC não confere");
  std::string payload(pl, (size_t)len);
  size_t a = payload.find('\n');
  if (a == std::string::npos) return bad(SaveError::Corrupt, "payload incompleto");
  std::string perr;
  Value m;
  if (!Value::parse(payload.substr(0, a), &m, &perr) || !m.is_object())
    return bad(SaveError::Corrupt, "metadados inválidos");
  Value d;
  if (data) {
    size_t b = payload.find('\n', a + 1);
    if (b == std::string::npos || !Value::parse(payload.substr(a + 1, b - a - 1), &d, &perr))
      return bad(SaveError::Corrupt, "dados inválidos");
  }
  if (meta) *meta = std::move(m);
  if (data) *data = std::move(d);
  return SaveError::Ok;
}

bool read_file(const std::string &path, std::string *out)
{
  std::ifstream f(fs::u8path(path), std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  if (f.bad()) return false;
  *out = ss.str();
  return true;
}

bool atomic_write(const std::string &path, const std::string &bytes, std::string *error)
{
  auto fail = [&](const std::string &m) {
    if (error) *error = m;
    return false;
  };
  std::error_code ec;
  fs::path p = fs::u8path(path);
  if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
  const std::string tmp = path + ".tmp", bak = path + ".bak";

  /* 1) grava o temporário e força para o disco */
  #if defined(_WIN32)
  FILE *f = _wfopen(fs::u8path(tmp).c_str(), L"wb");
#else
  FILE *f = std::fopen(tmp.c_str(), "wb");
#endif
  if (!f) return fail("não foi possível criar " + tmp);
  bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && std::fflush(f) == 0;
#if defined(_WIN32)
  if (ok) ok = _commit(_fileno(f)) == 0;
#else
  if (ok) ok = fsync(fileno(f)) == 0;
#endif
  if (std::fclose(f) != 0) ok = false;
  if (!ok) {
    fs::remove(fs::u8path(tmp), ec);
    return fail("falha ao gravar (disco cheio ou sem permissão?)");
  }
  /* 2) relê e confere antes de tocar no save atual */
  std::string back;
  if (!read_file(tmp, &back) || back != bytes) {
    fs::remove(fs::u8path(tmp), ec);
    return fail("verificação de leitura falhou; o save anterior foi mantido");
  }
  /* 3) o save atual, se válido, vira .bak (um principal inválido NUNCA substitui um .bak bom) */
  bool moved = false;
  std::string cur;
  if (fs::exists(fs::u8path(path), ec)) {
    if (read_file(path, &cur) && decode_container(cur, nullptr, nullptr, nullptr) == SaveError::Ok) {
      fs::rename(fs::u8path(path), fs::u8path(bak), ec);
      if (ec) {
        fs::remove(fs::u8path(tmp), ec);
        return fail("não foi possível criar o backup: " + ec.message());
      }
      moved = true;
    }
  }
  /* 4) troca */
  fs::rename(fs::u8path(tmp), fs::u8path(path), ec);
  if (ec) {
    std::string m = ec.message();
    if (moved) fs::rename(fs::u8path(bak), fs::u8path(path), ec); /* desfaz */
    fs::remove(fs::u8path(tmp), ec);
    return fail("não foi possível substituir o save: " + m);
  }
  return true;
}

/* ---------------------------------------------------------------- Manager */

SaveManager::SaveManager(std::string directory) : dir_(std::move(directory))
{
  while (dir_.size() > 1 && (dir_.back() == '/' || dir_.back() == '\\')) dir_.pop_back();
}

int64_t SaveManager::now() const { return clock ? clock() : (int64_t)std::time(nullptr); }

bool SaveManager::valid_slot_id(const std::string &id)
{
  if (id.empty() || id.size() > 64) return false;
  for (char c : id) {
    if (!(std::isalnum((unsigned char)c) || c == '_' || c == '-')) return false;
  }
  return true;
}

SaveResult SaveManager::save(const std::string &slot, SlotMeta meta, const Value &data)
{
  SaveResult r;
  if (!valid_slot_id(slot)) {
    r.error = SaveError::BadSlotId;
    r.message = "id de slot inválido";
  }
  else {
    meta.slot_id = slot;
    meta.data_version = data_version;
    if (meta.timestamp == 0) meta.timestamp = now();
    if (meta.name.empty()) meta.name = slot;
    std::string err;
    if (!atomic_write(slot_path(slot), encode_container(meta.to_value(), data), &err)) {
      r.error = SaveError::IoError;
      r.message = err;
    }
  }
  if (on_saved) on_saved(slot, r);
  return r;
}

LoadResult SaveManager::load(const std::string &slot)
{
  LoadResult r;
  auto finish = [&]() -> LoadResult {
    if (on_loaded) on_loaded(slot, r);
    return r;
  };
  if (!valid_slot_id(slot)) {
    r.error = SaveError::BadSlotId;
    r.message = "id de slot inválido";
    return finish();
  }
  const std::string path = slot_path(slot);
  Value meta, data;
  std::string bytes, msg;
  SaveError e = SaveError::NotFound;
  if (read_file(path, &bytes)) e = decode_container(bytes, &meta, &data, &msg);
  else if (fs::exists(fs::u8path(path))) {
    e = SaveError::IoError;
    msg = "não foi possível ler o arquivo";
  }
  /* TooNew NÃO cai para o backup: o jogador precisa saber que é versão mais nova. */
  if (e != SaveError::Ok && e != SaveError::TooNew) {
    std::string b2, m2;
    Value meta2, data2;
    if (read_file(path + ".bak", &b2) && decode_container(b2, &meta2, &data2, &m2) == SaveError::Ok) {
      meta = std::move(meta2);
      data = std::move(data2);
      r.from_backup = true;
      e = SaveError::Ok;
    }
  }
  if (e != SaveError::Ok) {
    r.error = e;
    r.message = e == SaveError::NotFound ? "slot vazio" : msg;
    return finish();
  }
  r.meta = SlotMeta::from_value(meta);
  r.file_data_version = r.meta.data_version;
  if (r.meta.data_version > data_version) {
    r.error = SaveError::TooNew;
    r.message = "save de uma versão mais nova do jogo (v" + std::to_string(r.meta.data_version) + ", este jogo é v" +
                std::to_string(data_version) + ")";
    return finish();
  }
  /* migração em cópia: só vale se TODOS os passos funcionarem */
  Value work = data;
  for (int v = r.meta.data_version; v < data_version; v++) {
    auto it = migrations_.find(v);
    std::string me;
    if (it == migrations_.end()) {
      r.error = SaveError::MigrationFailed;
      r.message = "sem migração de v" + std::to_string(v) + " para v" + std::to_string(v + 1);
      return finish();
    }
    if (!it->second(work, &me)) {
      r.error = SaveError::MigrationFailed;
      r.message = "migração de v" + std::to_string(v) + " falhou: " + me;
      return finish();
    }
    r.migrated = true;
  }
  r.meta.data_version = data_version;
  r.meta.slot_id = slot;
  r.data = std::move(work);
  r.error = SaveError::Ok;
  return finish();
}

bool SaveManager::remove(const std::string &slot)
{
  if (!valid_slot_id(slot)) return false;
  std::error_code ec;
  const std::string p = slot_path(slot);
  bool a = fs::remove(fs::u8path(p), ec);
  fs::remove(fs::u8path(p + ".bak"), ec);
  fs::remove(fs::u8path(p + ".tmp"), ec);
  return a;
}

SlotInfo SaveManager::info(const std::string &slot) const
{
  SlotInfo si;
  si.slot_id = slot;
  si.autosave = slot.rfind("auto_", 0) == 0;
  if (!valid_slot_id(slot)) {
    si.status = SaveError::BadSlotId;
    return si;
  }
  si.path = slot_path(slot);
  auto probe = [&](const std::string &path, SlotInfo &o) -> SaveError {
    /* leitura rápida: cabeçalho + conferência de tamanho; o CRC completo é checado no load() */
    std::string bytes;
    if (!read_file(path, &bytes)) return SaveError::NotFound;
    Value m;
    std::string msg;
    SaveError e = decode_container(bytes, &m, nullptr, &msg, false);
    o.message = msg;
    if (e == SaveError::Ok) {
      o.meta = SlotMeta::from_value(m);
      if (o.meta.data_version > data_version) {
        o.message = "save de uma versão mais nova do jogo";
        return SaveError::TooNew;
      }
    }
    return e;
  };
  si.status = probe(si.path, si);
  if (si.status != SaveError::Ok && si.status != SaveError::TooNew) {
    SlotInfo b;
    if (probe(si.path + ".bak", b) == SaveError::Ok) {
      si.meta = b.meta;
      si.status = SaveError::Ok;
      si.from_backup = true;
      si.message = "principal inválido; backup disponível";
    }
  }
  si.meta.slot_id = slot;
  return si;
}

std::vector<SlotInfo> SaveManager::list_slots() const
{
  std::vector<SlotInfo> out;
  std::set<std::string> seen;
  auto add = [&](const std::string &id) {
    if (seen.insert(id).second) out.push_back(info(id));
  };
  for (int i = 1; i <= manual_slots; i++) add(manual_id(i));
  for (int i = 1; i <= autosave_slots; i++) add(auto_id(i));
  std::error_code ec;
  std::vector<std::string> extra;
  for (auto &e : fs::directory_iterator(fs::u8path(dir_), ec)) {
    if (e.path().extension() == ".fsav") {
      std::string id = e.path().stem().u8string();
      if (valid_slot_id(id)) extra.push_back(id);
    }
  }
  std::sort(extra.begin(), extra.end());
  for (auto &id : extra) add(id);
  return out;
}

std::string SaveManager::next_autosave_slot() const
{
  std::string best;
  int64_t best_t = INT64_MAX;
  for (int i = 1; i <= std::max(1, autosave_slots); i++) {
    SlotInfo si = info(auto_id(i));
    int64_t t = si.status == SaveError::Ok ? si.meta.timestamp : -1; /* vazio/inválido primeiro */
    if (si.status == SaveError::TooNew) t = INT64_MAX - 1;           /* não destruir saves de versão nova */
    if (t < best_t) {
      best_t = t;
      best = auto_id(i);
    }
  }
  return best;
}

std::string SaveManager::latest_slot() const
{
  std::string best;
  int64_t bt = -1;
  for (auto &si : list_slots()) {
    if (si.status == SaveError::Ok && si.meta.timestamp > bt) {
      bt = si.meta.timestamp;
      best = si.slot_id;
    }
  }
  return best;
}

int SaveManager::remove_stale_temp_files()
{
  int n = 0;
  std::error_code ec;
  for (auto &e : fs::directory_iterator(fs::u8path(dir_), ec)) {
    if (e.path().extension() == ".tmp" && e.path().stem().extension() == ".fsav") {
      if (fs::remove(e.path(), ec)) n++;
    }
  }
  return n;
}

/* ---------------------------------------------------------------- AutoSave */

void AutoSave::add_condition(const std::string &name, std::function<bool()> allowed)
{
  for (auto &c : conditions_) {
    if (c.name == name) {
      c.fn = std::move(allowed);
      return;
    }
  }
  conditions_.push_back({name, std::move(allowed)});
}

bool AutoSave::blocked(std::string *why) const
{
  if (is_safe && !is_safe()) {
    *why = "estado inseguro";
    return true;
  }
  for (auto &c : conditions_) {
    if (c.fn && !c.fn()) {
      *why = "condição: " + c.name;
      return true;
    }
  }
  return false;
}

bool AutoSave::try_save(const std::string &reason)
{
  last_save_ = now_; /* conta mesmo em falha: evita martelar o disco */
  since_timer_ = 0;
  history_.push_back(now_);
  bool ok = save_fn ? save_fn() : false;
  if (ok) {
    done_++;
    if (on_saved) on_saved(reason);
  }
  else {
    failed_++;
    if (on_skipped) on_skipped(reason, "falha ao gravar");
  }
  return ok;
}

bool AutoSave::request(const std::string &reason)
{
  if (!config.enabled) return false;
  if (now_ - last_save_ < config.min_gap_s) {
    block_ = "intervalo mínimo";
    if (on_skipped) on_skipped(reason, block_);
    return false;
  }
  if (config.max_per_hour > 0) {
    while (!history_.empty() && now_ - history_.front() > 3600.0) history_.pop_front();
    if ((int)history_.size() >= config.max_per_hour) {
      block_ = "limite por hora";
      if (on_skipped) on_skipped(reason, block_);
      return false;
    }
  }
  std::string why;
  if (blocked(&why)) {
    block_ = why;
    pending_ = true;
    pending_reason_ = reason;
    pending_age_ = 0;
    if (on_skipped) on_skipped(reason, why + " (pendente)");
    return false;
  }
  pending_ = false;
  return try_save(reason);
}

bool AutoSave::event(const std::string &name)
{
  if (!config.enabled) return false;
  for (auto &e : config.events) {
    if (e == name) return request("event:" + name);
  }
  return false;
}

void AutoSave::update(float dt)
{
  if (dt <= 0) return;
  now_ += dt;
  if (!config.enabled) {
    pending_ = false;
    return;
  }
  std::string why;
  bool unsafe = blocked(&why);
  if (pending_) {
    pending_age_ += dt;
    if (pending_age_ > config.retry_window_s) {
      pending_ = false;
      dropped_++;
      if (on_skipped) on_skipped(pending_reason_, "descartado: momento seguro não chegou a tempo");
    }
    else if (!unsafe && now_ - last_save_ >= config.min_gap_s) {
      request(pending_reason_);
    }
  }
  /* o relógio do timer só anda quando seria possível salvar */
  if (config.timed && !unsafe) {
    since_timer_ += dt;
    if (since_timer_ >= config.interval_s && now_ - last_save_ >= config.min_gap_s) request("timer");
  }
}

}  // namespace fanatic::save
