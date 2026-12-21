/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Save System do Fanatic (Módulo 9): formato de arquivo, gravação segura, slots
 * manuais e automáticos, migração de versão e política de autosave.
 * Não depende de runtime/UI/física: só C++17 (std::filesystem).
 *
 * Arquivo .fsav (texto):  linha 1  "FSAVE <formato> <crc32 hex> <tamanho>\n"
 *                         depois   metadados (JSON, 1 linha) \n dados (JSON, 1 linha) \n
 * O CRC32 e o tamanho cobrem tudo após a linha 1. Detecta truncamento e corrupção
 * ACIDENTAL; NÃO protege contra edição maliciosa (sem assinatura nem criptografia).
 */

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "FS_Value.h"

namespace fanatic::save {

constexpr int kFormatVersion = 1; /* versão do CONTÊINER (linha 1); a dos dados do jogo é separada */

enum class SaveError : unsigned char {
  Ok,
  NotFound,        /* slot vazio / arquivo não existe */
  IoError,         /* disco, permissão, rename falhou */
  NotASave,        /* não é um arquivo .fsav */
  Corrupt,         /* truncado, CRC errado ou JSON inválido */
  TooNew,          /* criado por versão mais nova do jogo/contêiner */
  MigrationFailed, /* faltou migração ou ela falhou */
  BadSlotId,       /* id de slot inválido */
};
const char *error_name(SaveError e);

struct SlotMeta {
  std::string slot_id;
  std::string name;       /* nome mostrado ao jogador */
  std::string scene;      /* cena atual */
  std::string checkpoint; /* último checkpoint */
  int64_t timestamp = 0;  /* segundos Unix (UTC); 0 = preencher ao salvar */
  double playtime_s = 0;
  double progress = 0;    /* 0..1 */
  int data_version = 1;   /* versão do formato de dados do JOGO */
  bool autosave = false;
  Value extra;            /* livre (ex.: nível do jogador, miniatura) */

  Value to_value() const;
  static SlotMeta from_value(const Value &v);
};

struct SaveResult {
  SaveError error = SaveError::Ok;
  std::string message;
  bool ok() const { return error == SaveError::Ok; }
};

struct LoadResult : SaveResult {
  SlotMeta meta;
  Value data;
  bool from_backup = false; /* o principal estava inválido; usou .bak */
  bool migrated = false;
  int file_data_version = 0; /* versão que estava no arquivo, antes da migração */
};

struct SlotInfo {
  std::string slot_id;
  std::string path;
  SaveError status = SaveError::NotFound; /* NotFound = vazio */
  std::string message;
  SlotMeta meta;
  bool from_backup = false; /* o principal está inválido, mas o .bak é bom */
  bool autosave = false;
};

/* ---------------------------------------------------------------- Baixo nível */

uint32_t crc32(const void *data, size_t n, uint32_t seed = 0);

/** Grava `bytes` em `path` por arquivo temporário + verificação + rename. Se o
 *  arquivo atual for um .fsav válido, ele vira `path.bak`. */
bool atomic_write(const std::string &path, const std::string &bytes, std::string *error);
std::string encode_container(const Value &meta, const Value &data);
/** Valida e decodifica. `meta_only` pula o parse dos dados (listagem rápida; ainda checa tamanho). */
SaveError decode_container(const std::string &bytes, Value *meta, Value *data, std::string *msg,
                           bool verify_crc = true);
bool read_file(const std::string &path, std::string *out);

/* ------------------------------------------------------------------- Manager */

class SaveManager {
 public:
  explicit SaveManager(std::string directory);

  int data_version = 1;   /* versão ATUAL do formato de dados do jogo */
  int manual_slots = 10;
  int autosave_slots = 3;
  std::function<int64_t()> clock; /* para testes; padrão: tempo real */

  /** Migra os dados da versão `from` para `from + 1`. Chamadas em sequência. */
  using Migration = std::function<bool(Value &data, std::string *error)>;
  void add_migration(int from, Migration m) { migrations_[from] = std::move(m); }

  const std::string &directory() const { return dir_; }
  static bool valid_slot_id(const std::string &id); /* [A-Za-z0-9_-]{1,64} */
  std::string slot_path(const std::string &id) const { return dir_ + "/" + id + ".fsav"; }
  std::string manual_id(int n) const { return "slot_" + std::to_string(n); }
  std::string auto_id(int n) const { return "auto_" + std::to_string(n); }

  SaveResult save(const std::string &slot, SlotMeta meta, const Value &data);
  LoadResult load(const std::string &slot);
  bool remove(const std::string &slot); /* apaga principal, .bak e .tmp */

  SlotInfo info(const std::string &slot) const;
  /** manual_slots + autosave_slots entradas (vazias incluídas) + outros .fsav da pasta. */
  std::vector<SlotInfo> list_slots() const;
  /** Próximo slot automático: um vazio/inválido, senão o mais antigo. */
  std::string next_autosave_slot() const;
  /** Slot (manual ou automático) com o save válido mais recente; "" se nenhum. */
  std::string latest_slot() const;
  int remove_stale_temp_files(); /* .tmp deixados por falha */

  std::function<void(const std::string &slot, const SaveResult &)> on_saved;
  std::function<void(const std::string &slot, const LoadResult &)> on_loaded;

 private:
  int64_t now() const;
  std::string dir_;
  std::map<int, Migration> migrations_;
};

/* ------------------------------------------------------------------ AutoSave */

struct AutoSaveConfig {
  bool enabled = false;
  bool timed = true;
  float interval_s = 300;       /* a cada X segundos de jogo (só conta quando pode salvar) */
  bool on_checkpoint = true;
  bool on_area_change = true;
  std::vector<std::string> events; /* nomes extras do barramento que disparam autosave */
  float min_gap_s = 30;         /* nunca dois autosaves mais próximos que isso */
  float retry_window_s = 15;    /* momento inseguro: tenta de novo por até X s e desiste */
  int max_per_hour = 0;         /* 0 = sem limite */
};

class AutoSave {
 public:
  AutoSaveConfig config;
  /** Executa o salvamento de fato; devolve true se gravou. */
  std::function<bool()> save_fn;
  /** Se definido e devolver false, o estado é inseguro (loading, cutscene, pausa, ...). */
  std::function<bool()> is_safe;
  std::function<void(const std::string &reason)> on_saved;
  std::function<void(const std::string &reason, const std::string &why)> on_skipped;

  /** Condição extra do jogo: todas precisam devolver true ("pode salvar"). */
  void add_condition(const std::string &name, std::function<bool()> allowed);
  void clear_conditions() { conditions_.clear(); }

  /** `dt` = tempo de jogo real (não escalado). Chame todo quadro. */
  void update(float dt);
  /** true = salvou agora. Se inseguro, fica pendente (retry_window_s). */
  bool request(const std::string &reason);
  /** Evento do barramento: salva se estiver em config.events. */
  bool event(const std::string &name);
  void reset_timer() { since_timer_ = 0; }

  bool pending() const { return pending_; }
  int saves_done() const { return done_; }
  int failures() const { return failed_; }
  int dropped() const { return dropped_; }
  const std::string &last_block() const { return block_; }

 private:
  bool blocked(std::string *why) const;
  bool try_save(const std::string &reason);
  struct Cond {
    std::string name;
    std::function<bool()> fn;
  };
  std::vector<Cond> conditions_;
  double now_ = 0, since_timer_ = 0, last_save_ = -1e12, pending_age_ = 0;
  bool pending_ = false;
  std::string pending_reason_, block_;
  std::deque<double> history_;
  int done_ = 0, failed_ = 0, dropped_ = 0;
};

}  // namespace fanatic::save
