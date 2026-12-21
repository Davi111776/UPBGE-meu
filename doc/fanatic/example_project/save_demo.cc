// Demo do Save System (Módulo 9): jogo de console mínimo, sem janela.
// Compilar (na raiz do código-fonte):
//   g++ -std=c++17 -pthread -Isource/fanatic/runtime -Isource/fanatic/ui -Isource/fanatic/save (uma linha só)
//     source/fanatic/runtime/FRT_*.cc source/fanatic/ui/FUI_*.cc source/fanatic/save/FS_*.cc
//     doc/fanatic/example_project/save_demo.cc -o save_demo
// Uso: ./save_demo [pasta_dos_saves]     (padrão: ./demo_saves)   Rode 2x para ver o "Continuar".
#include <cstdio>
#include <iostream>

#include "FS_Glue.h"
#include "FUI_Presets.h"

using namespace fanatic;

int main(int argc, char **argv)
{
  runtime::Runtime rt;
  runtime::CameraView cam;
  rt.cameras.add_camera("Jogo", cam);
  rt.cameras.set_game_camera("Jogo");
  rt.start();
  for (const char *n : {"MainMenu", "Vila", "Caverna"}) {
    runtime::SceneDesc s;
    s.name = n;
    s.small_area = true;
    rt.scenes.register_scene(s);
  }
  rt.scenes.load_initial("MainMenu");

  ui::UIManager ui;
  ui::build_main_menu(ui, "Demo Save");
  ui::build_pause_menu(ui);
  ui.emit = [](const std::string &e) { std::printf("  [ui] %s\n", e.c_str()); };

  save::GameSystems gs(rt, &ui, argc > 1 ? argv[1] : "demo_saves");
  gs.saves.data_version = 2;
  /* migração v1 -> v2: "gold" passou a se chamar "coins" */
  gs.saves.add_migration(1, [](save::Value &d, std::string *) {
    if (d.has("gold")) { d.set("coins", d.get("gold")); d.erase("gold"); }
    return true;
  });
  int coins = 0, hp = 100;
  gs.collect = [&](save::Value &g) { g.set("coins", coins); g.set("hp", hp); };
  gs.apply = [&](const save::Value &g, std::string *) { coins = (int)g.get("coins").as_int(); hp = (int)g.get("hp").as_int(); return true; };
  save::Checkpoint a{"vila_praca", "Vila", 0, 0, 0, 0, ""}, b{"caverna_entrada", "Caverna", 10, 0, 0, 90, ""};
  gs.checkpoints.add(a);
  gs.checkpoints.add(b);
  gs.autosave.config.enabled = true;
  gs.autosave.config.timed = false;
  gs.autosave.config.min_gap_s = 0;
  gs.add_menu_buttons();
  gs.attach();

  std::printf("Comandos: coin | hurt | cp1 | cp2 | save N | load N | continue | go Vila|Caverna | list | quit\n");
  if (!gs.saves.latest_slot().empty()) std::printf("Há saves. Use 'continue'.\n");
  std::string cmd;
  while (std::printf("> "), std::getline(std::cin, cmd) && cmd != "quit") {
    char arg[64] = {0};
    int n = 0;
    if (cmd == "coin") coins++;
    else if (cmd == "hurt") hp -= 10;
    else if (cmd == "cp1") gs.checkpoints.activate("vila_praca");
    else if (cmd == "cp2") gs.checkpoints.activate("caverna_entrada");
    else if (std::sscanf(cmd.c_str(), "save %d", &n) == 1) { auto r = gs.save_manual(n, "Demo"); std::printf("%s %s\n", save::error_name(r.error), r.message.c_str()); }
    else if (std::sscanf(cmd.c_str(), "load %d", &n) == 1) { auto r = gs.load_slot(gs.saves.manual_id(n)); std::printf("%s %s\n", save::error_name(r.error), r.message.c_str()); }
    else if (cmd == "continue") { auto r = gs.continue_latest(); std::printf("%s %s\n", save::error_name(r.error), r.message.c_str()); }
    else if (std::sscanf(cmd.c_str(), "go %63s", arg) == 1) rt.scenes.request_transition(arg, "", false);
    else if (cmd == "list") { for (auto &s : gs.saves.list_slots()) std::printf("  %s\n", save::GameSystems::format_slot_label(s, s.slot_id).c_str()); }
    std::vector<runtime::Actor> none;
    for (int i = 0; i < 3; i++) { rt.tick(0.05f, none, runtime::Listener()); gs.tick(0.05f); }
    std::printf("cena=%s moedas=%d hp=%d\n", rt.scenes.current_scene().c_str(), coins, hp);
  }
  return 0;
}
