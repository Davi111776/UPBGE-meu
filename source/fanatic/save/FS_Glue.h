/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * GameSystems: junta Save System, autosave, estados, checkpoints e preferências ao
 * Fanatic Runtime (cenas, eventos, cutscenes) e à Fanatic UI (telas de slots).
 *
 * Ordem de ligação: configure o runtime e a UI (incluindo `ui.emit`) e SÓ ENTÃO chame
 * `attach()`: ele encadeia (não substitui) `scenes.on_scene_activated` e `ui->emit`.
 */

#include <string>

#include "FS_Game.h"
#include "FS_Save.h"
#include "FRT_Runtime.h"
#include "FUI_UI.h"

namespace fanatic::save {

class GameSystems {
 public:
  GameSystems(runtime::Runtime &rt, ui::UIManager *ui, const std::string &save_dir);

  SaveManager saves;
  AutoSave autosave;
  GameStateMachine states;
  CheckpointManager checkpoints;
  PrefsStore prefs;
  double playtime_s = 0;

  /* --- Ganchos do jogo (dados PERSONALIZADOS são responsabilidade do desenvolvedor) --- */
  std::function<void(Value &game_data)> collect;                          /* preencha o que quer salvar */
  std::function<bool(const Value &game_data, std::string *error)> apply;  /* restaure; chamado com a cena ATIVA */
  std::function<void(const Value &data)> prepare;                        /* antes de restaurar checkpoints */
  std::function<void(SlotMeta &)> fill_meta;                              /* opcional: extra, progress, name */

  /** Liga cenas, checkpoints, eventos e UI. Pode ser chamado de novo (refaz as assinaturas de eventos). */
  void attach();
  /** Todo quadro (dt real). Atualiza autosave, estados e tempo de jogo. */
  void tick(float dt);

  /* --- Salvar / carregar --- */
  /** Manual. Recusa em momento inseguro (loading/transição/cutscene). */
  SaveResult save_slot(const std::string &slot, const std::string &name = "");
  SaveResult save_manual(int n, const std::string &name = "") { return save_slot(saves.manual_id(n), name); }
  /** Grava no próximo slot automático (rodízio). Ignora min_gap/seguro: use autosave.request() para a política completa. */
  SaveResult save_auto_now();
  /** Carrega, troca de cena se preciso e chama `apply` quando a cena fica ativa. */
  LoadResult load_slot(const std::string &slot);
  /** "Continuar": carrega o save mais recente. */
  LoadResult continue_latest();
  bool loading_pending() const { return pending_; }
  bool safe_to_save() const;
  std::string unsafe_reason() const;

  /* --- UI --- */
  static std::string format_slot_label(const SlotInfo &si, const std::string &title);
  /** Cria as telas "SaveSlots" e "LoadSlots" (grade de slots). Existentes não são recriadas. */
  void build_slot_screens();
  /** Adiciona Continuar/Carregar ao MainMenu e Salvar/Carregar ao Pause, se essas telas existem. */
  void add_menu_buttons();
  void refresh_slot_screens();
  /** Eventos: save:do:<slot>, save:load:<slot>, save:delete:<slot>, save:continue. true = tratado. */
  bool handle_event(const std::string &ev);

 private:
  Value build_data(SlotMeta *meta, bool autosave);
  SaveResult write_slot(const std::string &slot, const std::string &name, bool autosave);
  void notify(const std::string &t);
  void finish_load();

  runtime::Runtime &rt_;
  ui::UIManager *ui_;
  std::vector<int> tokens_;
  bool attached_ = false, pending_ = false;
  Value pending_game_;
  bool pending_have_cp_ = false;
};

}  // namespace fanatic::save
