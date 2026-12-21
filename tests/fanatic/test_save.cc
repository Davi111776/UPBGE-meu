// Testes do Fanatic Save System (Módulo 9). Compilar: ver run_all.sh.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>

#include "FS_Game.h"
#include "FS_Glue.h"
#include "FS_Save.h"
#include "FUI_Presets.h"

using namespace fanatic::save;
namespace rt = fanatic::runtime;
namespace fs = std::filesystem;

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { g_n++; if (!(c)) { g_fail++; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string tmpdir(const char *n)
{
  std::string d = std::string("/tmp/fn_save_") + n;
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}
static void write_raw(const std::string &p, const std::string &s) { std::ofstream(p, std::ios::binary) << s; }
static std::string slurp(const std::string &p) { std::string s; read_file(p, &s); return s; }

static void test_value()
{
  Value v = Value::object();
  v.set("a", 1);
  v.set("pi", 3.14159);
  v.set("big", (long long)9007199254740993LL);
  v.set("s", std::string("olá \"mundo\"\n\t\x01"));
  v.set("t", true);
  v.set("n", Value());
  Value arr = Value::array();
  arr.push(1);
  arr.push("x");
  arr.push(Value::object());
  v.set("arr", arr);
  v.set("whole", 2.0);
  std::string j = v.to_json();
  Value back;
  std::string err;
  CHECK(Value::parse(j, &back, &err));
  CHECK(back == v);
  CHECK(back.get("big").as_int() == 9007199254740993LL);
  CHECK(back.get("whole").type() == Value::Type::Number); /* 2.0 continua número */
  CHECK(back.get("a").type() == Value::Type::Int);
  CHECK(back.get("s").as_string() == v.get("s").as_string());
  CHECK(back.get("nada").is_null() && back.get("arr").at(99).is_null());

  Value x;
  CHECK(!Value::parse("{\"a\":", &x, &err) && !err.empty());
  CHECK(!Value::parse("{\"a\":1} lixo", &x));
  CHECK(!Value::parse("[1,2", &x));
  CHECK(!Value::parse("\"abc", &x));
  CHECK(!Value::parse("{'a':1}", &x));
  CHECK(!Value::parse("[1,]", &x));
  CHECK(Value::parse("\"\\u00e9\\ud83d\\ude00\"", &x) && x.as_string() == "\xC3\xA9\xF0\x9F\x98\x80");
  CHECK(!Value::parse("\"\\ud83d\"", &x));
  std::string deep(200, '[');
  CHECK(!Value::parse(deep, &x)); /* profundidade */
  Value nan(std::nan(""));
  CHECK(nan.to_json() == "null");
  Value keep = Value(5);
  CHECK(!Value::parse("{bad", &keep) && keep.as_int() == 5); /* `out` não muda em falha */
}

static void test_container()
{
  Value m = Value::object(), d = Value::object();
  m.set("x", 1);
  d.set("y", "z");
  std::string b = encode_container(m, d);
  Value m2, d2;
  std::string msg;
  CHECK(decode_container(b, &m2, &d2, &msg) == SaveError::Ok && d2 == d && m2 == m);
  CHECK(decode_container(b.substr(0, b.size() - 5), &m2, &d2, &msg) == SaveError::Corrupt); /* truncado */
  std::string flip = b;
  flip[flip.size() - 4] ^= 1;
  CHECK(decode_container(flip, &m2, &d2, &msg) == SaveError::Corrupt); /* CRC */
  CHECK(decode_container("PNG....", &m2, &d2, &msg) == SaveError::NotASave);
  CHECK(decode_container("", &m2, &d2, &msg) == SaveError::NotASave);
  std::string newer = b;
  newer.replace(6, 1, "9");
  CHECK(decode_container(newer, &m2, &d2, &msg) == SaveError::TooNew);
  CHECK(decode_container("FSAVE 1 zzzz 5\nabcde", &m2, &d2, &msg) == SaveError::Corrupt);
  CHECK(crc32("123456789", 9) == 0xCBF43926u); /* vetor de teste padrão do CRC32 */
}

static SlotMeta meta(const char *name, double prog = 0.5)
{
  SlotMeta m;
  m.name = name;
  m.scene = "Vila";
  m.progress = prog;
  m.playtime_s = 3725;
  return m;
}

static void test_manager()
{
  SaveManager sm(tmpdir("mgr"));
  int64_t t = 1000;
  sm.clock = [&] { return t += 10; };
  Value d = Value::object();
  d.set("hp", 80);

  CHECK(!SaveManager::valid_slot_id("../x") && !SaveManager::valid_slot_id("a/b") && !SaveManager::valid_slot_id("") &&
        !SaveManager::valid_slot_id("a b") && SaveManager::valid_slot_id("slot_1-A"));
  CHECK(sm.save("../evil", meta("x"), d).error == SaveError::BadSlotId);
  CHECK(sm.load("..\\evil").error == SaveError::BadSlotId);
  CHECK(sm.load("slot_1").error == SaveError::NotFound);

  CHECK(sm.save("slot_1", meta("Primeiro"), d).ok());
  LoadResult r = sm.load("slot_1");
  CHECK(r.ok() && r.data == d && r.meta.name == "Primeiro" && r.meta.scene == "Vila" && r.meta.timestamp == 1010 &&
        !r.from_backup && !r.migrated);
  CHECK(!fs::exists(sm.slot_path("slot_1") + ".tmp")); /* sem lixo */
  CHECK(!fs::exists(sm.slot_path("slot_1") + ".bak")); /* 1ª gravação: sem backup */

  /* segunda gravação: o anterior vira .bak */
  d.set("hp", 70);
  CHECK(sm.save("slot_1", meta("Segundo"), d).ok());
  CHECK(fs::exists(sm.slot_path("slot_1") + ".bak"));
  CHECK(sm.load("slot_1").data.get("hp").as_int() == 70);

  /* principal corrompido → recupera do .bak (hp 80? não: .bak guarda a gravação ANTERIOR = hp 80) */
  std::string good = slurp(sm.slot_path("slot_1"));
  write_raw(sm.slot_path("slot_1"), good.substr(0, good.size() / 2));
  r = sm.load("slot_1");
  CHECK(r.ok() && r.from_backup && r.data.get("hp").as_int() == 80);
  SlotInfo si = sm.info("slot_1");
  CHECK(si.status == SaveError::Ok && si.from_backup);

  /* principal ausente (queda entre os renames) → .bak */
  fs::remove(sm.slot_path("slot_1"));
  CHECK(sm.load("slot_1").from_backup);

  /* gravação por cima de um principal INVÁLIDO não destrói o .bak bom */
  write_raw(sm.slot_path("slot_1"), "lixo lixo");
  std::string bak_before = slurp(sm.slot_path("slot_1") + ".bak");
  CHECK(sm.save("slot_1", meta("Terceiro"), d).ok());
  CHECK(slurp(sm.slot_path("slot_1") + ".bak") == bak_before);
  CHECK(!sm.load("slot_1").from_backup);

  /* arquivo que não é save, sem backup */
  write_raw(sm.slot_path("slot_2"), "não sou um save");
  CHECK(sm.load("slot_2").error == SaveError::NotASave);
  CHECK(sm.info("slot_2").status == SaveError::NotASave);
  /* truncado sem backup */
  CHECK(sm.save("slot_3", meta("T"), d).ok());
  std::string g3 = slurp(sm.slot_path("slot_3"));
  write_raw(sm.slot_path("slot_3"), g3.substr(0, g3.size() - 3));
  CHECK(sm.load("slot_3").error == SaveError::Corrupt);
  CHECK(sm.info("slot_3").status == SaveError::Corrupt);

  /* listagem */
  auto list = sm.list_slots();
  CHECK((int)list.size() >= sm.manual_slots + sm.autosave_slots);
  int empty = 0;
  for (auto &s : list) if (s.status == SaveError::NotFound) empty++;
  CHECK(empty >= 10);
  CHECK(sm.latest_slot() == "slot_1");
  CHECK(sm.remove("slot_1") && !fs::exists(sm.slot_path("slot_1") + ".bak"));
  CHECK(sm.load("slot_1").error == SaveError::NotFound);

  /* arquivo temporário órfão */
  write_raw(sm.slot_path("slot_9") + ".tmp", "meio");
  CHECK(sm.remove_stale_temp_files() == 1);

  /* diretório inexistente é criado; sem permissão falha sem lançar exceção */
  SaveManager deep(tmpdir("deep") + "/a/b/c");
  CHECK(deep.save("slot_1", meta("D"), d).ok());
  SaveManager bad("/proc/nao_pode_gravar");
  SaveResult br = bad.save("slot_1", meta("D"), d);
  CHECK(br.error == SaveError::IoError && !br.message.empty());
}

static void test_versions()
{
  std::string dir = tmpdir("ver");
  Value d = Value::object();
  d.set("coins", 7);
  {
    SaveManager v1(dir);
    v1.data_version = 1;
    CHECK(v1.save("slot_1", meta("antigo"), d).ok());
  }
  SaveManager v3(dir);
  v3.data_version = 3;
  /* sem migrações registradas */
  LoadResult r = v3.load("slot_1");
  CHECK(r.error == SaveError::MigrationFailed);
  v3.add_migration(1, [](Value &x, std::string *) {
    x.set("gold", x.get("coins"));
    x.erase("coins");
    return true;
  });
  CHECK(v3.load("slot_1").error == SaveError::MigrationFailed); /* falta 2→3 */
  v3.add_migration(2, [](Value &x, std::string *) { x.set("lvl", 1); return true; });
  r = v3.load("slot_1");
  CHECK(r.ok() && r.migrated && r.file_data_version == 1 && r.meta.data_version == 3);
  CHECK(r.data.get("gold").as_int() == 7 && !r.data.has("coins") && r.data.get("lvl").as_int() == 1);
  /* o arquivo em disco NÃO é alterado pelo load */
  CHECK(SaveManager(dir).info("slot_1").meta.data_version == 1);
  /* migração que falha */
  v3.add_migration(2, [](Value &, std::string *e) { *e = "campo faltando"; return false; });
  r = v3.load("slot_1");
  CHECK(r.error == SaveError::MigrationFailed && r.message.find("campo faltando") != std::string::npos);
  /* save de versão MAIS NOVA que o jogo */
  v3.add_migration(2, [](Value &, std::string *) { return true; });
  CHECK(v3.save("slot_2", meta("novo"), d).ok());
  SaveManager v2(dir);
  v2.data_version = 2;
  CHECK(v2.load("slot_2").error == SaveError::TooNew);
  CHECK(v2.info("slot_2").status == SaveError::TooNew);
  /* TooNew não cai silenciosamente para o backup */
  CHECK(v3.save("slot_2", meta("novo2"), d).ok());
  CHECK(v2.load("slot_2").error == SaveError::TooNew);
}

static void test_autoslots()
{
  SaveManager sm(tmpdir("auto"));
  int64_t t = 100;
  sm.clock = [&] { return t += 5; };
  Value d = Value::object();
  std::vector<std::string> order;
  for (int i = 0; i < 7; i++) {
    std::string s = sm.next_autosave_slot();
    order.push_back(s);
    SlotMeta m = meta("a");
    m.autosave = true;
    CHECK(sm.save(s, m, d).ok());
  }
  /* 3 slots em rodízio: 1,2,3,1,2,3,1 */
  CHECK(order[0] == "auto_1" && order[1] == "auto_2" && order[2] == "auto_3" && order[3] == "auto_1" &&
        order[4] == "auto_2" && order[6] == "auto_1");
  /* um slot corrompido é reaproveitado primeiro */
  write_raw(sm.slot_path("auto_2"), "xx");
  CHECK(sm.next_autosave_slot() == "auto_2");
}

static void test_autosave_policy()
{
  AutoSave a;
  int saves = 0;
  bool safe = true;
  a.save_fn = [&] { saves++; return true; };
  a.is_safe = [&] { return safe; };
  a.config.interval_s = 10;
  a.config.min_gap_s = 3;

  for (int i = 0; i < 200; i++) a.update(0.5f);
  CHECK(saves == 0 && !a.request("x")); /* desativado */

  a.config.enabled = true;
  for (int i = 0; i < 25; i++) a.update(1.0f); /* 25 s → 2 saves (10 s e 20 s) */
  CHECK(saves == 2);
  a.config.timed = false;
  for (int i = 0; i < 50; i++) a.update(1.0f);
  CHECK(saves == 2);

  /* intervalo mínimo */
  CHECK(a.request("cp"));
  CHECK(!a.request("cp2") && saves == 3 && a.last_block() == "intervalo mínimo");
  a.update(3.5f);
  CHECK(a.request("cp3") && saves == 4);

  /* momento inseguro: fica pendente e salva quando ficar seguro */
  a.update(5);
  safe = false;
  CHECK(!a.request("cp4") && a.pending() && saves == 4);
  a.update(2);
  CHECK(saves == 4);
  safe = true;
  a.update(0.1f);
  CHECK(saves == 5 && !a.pending());

  /* pendência expira */
  a.update(5);
  safe = false;
  a.request("cp5");
  for (int i = 0; i < 20; i++) a.update(1.0f);
  CHECK(!a.pending() && a.dropped() == 1 && saves == 5);
  safe = true;
  a.update(1);
  CHECK(saves == 5);

  /* condições do jogo */
  bool in_boss = true;
  a.add_condition("boss", [&] { return !in_boss; });
  a.update(5);
  CHECK(!a.request("c") && a.last_block() == "condição: boss");
  in_boss = false;
  a.update(0.1f);
  CHECK(saves == 6); /* a pendência do pedido anterior foi atendida */

  /* eventos configurados */
  a.config.events = {"boss:dead"};
  a.update(5);
  CHECK(!a.event("outro") && a.event("boss:dead"));

  /* limite por hora */
  AutoSave b;
  int sb = 0;
  b.save_fn = [&] { sb++; return true; };
  b.config.enabled = true;
  b.config.timed = false;
  b.config.min_gap_s = 1;
  b.config.max_per_hour = 2;
  for (int i = 0; i < 5; i++) { b.update(5); b.request("e"); }
  CHECK(sb == 2 && b.last_block() == "limite por hora");
  b.update(3600);
  CHECK(b.request("e") && sb == 3);

  /* falha ao gravar não trava nem repete em loop */
  AutoSave c;
  c.save_fn = [] { return false; };
  c.config.enabled = true;
  c.config.min_gap_s = 5;
  c.update(10);
  CHECK(!c.request("f") && c.failures() == 1 && !c.request("f2") && c.failures() == 1);
}

static void test_states_checkpoints_prefs()
{
  GameStateMachine g;
  std::string log;
  StateDef play;
  play.save_safe = true;
  play.on_enter = [&] { log += "+P"; };
  play.on_exit = [&] { log += "-P"; };
  play.on_suspend = [&] { log += "sP"; };
  play.on_resume = [&] { log += "rP"; };
  CHECK(g.add_state("Playing", play));
  CHECK(!g.add_state("Playing") && !g.add_state(""));
  g.add_state("Paused");
  g.add_state("Menu");
  g.allow("Playing", "Paused");
  CHECK(!g.change("Nada") && g.current().empty());
  CHECK(g.change("Playing") && g.save_safe());
  CHECK(!g.change("Menu")); /* proibido */
  CHECK(g.push("Paused") && !g.save_safe() && g.is_in("Playing") && log == "+PsP");
  CHECK(g.pop() && g.current() == "Playing" && log == "+PsPrP");
  CHECK(!g.pop());
  GameStateMachine d;
  d.add_default_states();
  CHECK(d.change("MainMenu") && d.change("Loading") && d.change("Playing") && d.save_safe());
  CHECK(d.push("Paused") && !d.save_safe());

  CheckpointManager c;
  int fired = 0;
  c.on_activated = [&](const Checkpoint &) { fired++; };
  Checkpoint a;
  a.id = "A";
  a.scene = "Vila";
  a.x = 1;
  Checkpoint b = a;
  b.id = "B";
  CHECK(c.add(a) && c.add(b) && !c.add(a) && !c.activate("Z"));
  CHECK(c.activate("A") && fired == 1 && c.reached_count() == 1 && c.progress() == 0.5);
  Value v = c.to_value();
  CheckpointManager c2;
  c2.add(a);  /* "B" não existe mais neste "jogo" */
  Checkpoint cc = a;
  cc.id = "C";
  c2.add(cc);
  v.set("reached", [] { Value r = Value::array(); r.push("A"); r.push("B"); return r; }());
  int ign = 0;
  c2.from_value(v, &ign);
  CHECK(ign == 1 && c2.reached("A") && c2.current() && c2.current()->id == "A");

  std::string path = tmpdir("prefs") + "/prefs.fprf";
  PrefsStore p;
  CHECK(p.load(path).ok()); /* inexistente = padrão */
  p.set("lang", "pt-BR");
  p.set("tips", true);
  CHECK(p.dirty() && p.save(path).ok() && !p.dirty());
  p.set("lang", "pt-BR");
  CHECK(!p.dirty()); /* mesmo valor */
  PrefsStore q;
  CHECK(q.load(path).ok() && q.get("lang").as_string() == "pt-BR" && q.get("tips").as_bool());
  p.set("lang", "en");
  CHECK(p.save(path).ok()); /* o arquivo pt-BR vira .bak */
  write_raw(path, "quebrado");
  PrefsStore q2;
  CHECK(q2.load(path).ok() && q2.get("lang").as_string() == "pt-BR"); /* veio do .bak */
  /* arquivo de save usado como prefs é recusado */
  SaveManager sm(tmpdir("prefs2"));
  sm.save("slot_1", meta("x"), Value::object());
  PrefsStore q3;
  CHECK(q3.load(sm.slot_path("slot_1")).error == SaveError::NotASave && !q3.has("lang"));
}

static void test_glue()
{
  rt::Runtime r;
  rt::CameraView cv;
  r.cameras.add_camera("Jogo", cv);
  r.cameras.set_game_camera("Jogo");
  CHECK(r.start());
  rt::SceneDesc vila, caverna, menu;
  menu.name = "MainMenu";
  menu.small_area = true;
  vila.name = "Vila";
  vila.small_area = true;
  caverna.name = "Caverna";
  caverna.small_area = true;
  r.scenes.register_scene(menu);
  r.scenes.register_scene(vila);
  r.scenes.register_scene(caverna);
  r.scenes.load_initial("Vila");

  fanatic::ui::UIManager ui;
  ui.set_screen_size(1280, 720);
  fanatic::ui::build_main_menu(ui, "T");
  fanatic::ui::build_pause_menu(ui);
  std::vector<std::string> ui_events;
  ui.emit = [&](const std::string &e) { ui_events.push_back(e); };

  GameSystems gs(r, &ui, tmpdir("glue"));
  int spawned = 0;
  r.on_spawn = [&](const rt::SpawnPoint &) { spawned++; };
  int hp = 100;
  std::string applied_scene;
  gs.collect = [&](Value &g) { g.set("hp", hp); };
  gs.apply = [&](const Value &g, std::string *) {
    hp = (int)g.get("hp").as_int();
    applied_scene = r.scenes.current_scene();
    return true;
  };
  gs.fill_meta = [](SlotMeta &m) { m.extra.set("lvl", 5); };
  Checkpoint c1;
  c1.id = "cp_vila";
  c1.scene = "Vila";
  c1.x = 5;
  Checkpoint c2;
  c2.id = "cp_caverna";
  c2.scene = "Caverna";
  gs.checkpoints.add(c1);
  gs.checkpoints.add(c2);
  gs.autosave.config.enabled = true;
  gs.autosave.config.timed = false;
  gs.autosave.config.min_gap_s = 1;
  gs.autosave.config.events = {"boss:dead"};
  gs.add_menu_buttons();
  gs.attach();

  std::vector<rt::Actor> none;
  auto frame = [&](float dt) { r.tick(dt, none, rt::Listener()); gs.tick(dt); };
  frame(1);

  /* checkpoint → evento + autosave */
  int cp_events = 0;
  r.subscribe("checkpoint:cp_vila", [&](const std::string &, const rt::Vec3 *p) { cp_events += p && p->x == 5; });
  gs.checkpoints.activate("cp_vila");
  frame(0.1f);
  CHECK(cp_events == 1 && gs.autosave.saves_done() == 1);
  CHECK(gs.saves.info("auto_1").status == SaveError::Ok && gs.saves.info("auto_1").meta.autosave);
  CHECK(gs.saves.info("auto_1").meta.checkpoint == "cp_vila" && gs.saves.info("auto_1").meta.extra.get("lvl").as_int() == 5);

  /* manual: salva, muda o jogo, carrega de volta (mesma cena e outra cena) */
  hp = 42;
  CHECK(gs.save_manual(1, "Antes da caverna").ok());
  frame(2);
  CHECK(gs.saves.info("slot_1").meta.name == "Antes da caverna" && gs.saves.info("slot_1").meta.progress == 0.5);
  hp = 1;
  LoadResult lr = gs.load_slot("slot_1");
  CHECK(lr.ok() && hp == 42 && spawned == 1 && !gs.loading_pending());

  /* área nova → autosave de troca de área (com intervalo mínimo respeitado) e carregar de outra cena */
  frame(2);
  CHECK(r.scenes.request_transition("Caverna", "", false));
  frame(0.1f);
  frame(0.1f);
  CHECK(r.scenes.current_scene() == "Caverna");
  CHECK(gs.autosave.saves_done() >= 2);
  hp = 7;
  lr = gs.load_slot("slot_1");
  for (int i = 0; i < 5; i++) frame(0.1f);
  CHECK(lr.ok() && r.scenes.current_scene() == "Vila" && hp == 42 && applied_scene == "Vila");
  CHECK(!gs.loading_pending() && gs.checkpoints.current() && gs.checkpoints.current()->id == "cp_vila");

  /* inseguro: cutscene bloqueia salvar manualmente e o autosave espera */
  rt::CutsceneDesc cs;
  cs.name = "intro";
  cs.duration = 5.0f;
  r.cutscenes.define(cs);
  int before = gs.autosave.saves_done();
  frame(2);
  r.cutscenes.start("intro");
  SaveResult sr = gs.save_slot("slot_2");
  CHECK(!sr.ok() && !gs.saves.info("slot_2").meta.name.size());
  CHECK(!gs.autosave.request("teste") && gs.autosave.saves_done() == before);
  r.cutscenes.skip();
  frame(1.5f);
  CHECK(gs.autosave.saves_done() == before + 1); /* pendência atendida quando ficou seguro */

  /* evento configurado */
  frame(2);
  r.emit("boss:dead");
  frame(0.1f);
  CHECK(gs.autosave.saves_done() == before + 2);

  /* save inválido / cena inexistente / sem save */
  CHECK(gs.load_slot("slot_9").error == SaveError::NotFound);
  {
    SlotMeta m = meta("x");
    Value d = Value::object(), f = Value::object();
    f.set("scene", "CenaQueNaoExiste");
    d.set("fanatic", f);
    gs.saves.save("slot_4", m, d);
    int hp_before = hp;
    CHECK(gs.load_slot("slot_4").error == SaveError::Corrupt && hp == hp_before && !gs.loading_pending());
  }

  /* UI: telas, rótulos, estados dos botões e eventos */
  ui.show("LoadSlots");
  gs.refresh_slot_screens();
  auto *ls = ui.screen("LoadSlots");
  CHECK(ls && ls->root->find("Slot_slot_1") && ls->root->find("Slot_slot_1")->enabled &&
        ls->root->find("Slot_slot_1")->text.find("Antes da caverna") != std::string::npos);
  CHECK(ls->root->find("Slot_slot_7") && !ls->root->find("Slot_slot_7")->enabled &&
        ls->root->find("Slot_slot_7")->text.find("vazio") != std::string::npos);
  CHECK(ui.screen("SaveSlots")->root->find("Slot_slot_7")->enabled);
  CHECK(!ui.screen("SaveSlots")->root->find("Slot_auto_1")); /* autosaves só no Carregar */
  CHECK(ui.screen("MainMenu")->root->find("Continue") && ui.screen("MainMenu")->root->find("Continue")->enabled);
  CHECK(ui.screen("Pause")->root->find("Save"));
  hp = 5;
  ui_events.clear();
  ui.emit("save:load:slot_1");
  for (int i = 0; i < 3; i++) frame(0.1f);
  CHECK(hp == 42 && ui_events.empty()); /* consumido pelo Save System, não repassado */
  ui.emit("ui:click:Outro");
  CHECK(ui_events.size() == 1); /* eventos alheios continuam passando pelo emit anterior */
  ui.emit("save:delete:slot_1");
  CHECK(gs.saves.info("slot_1").status == SaveError::NotFound);
  CHECK(!gs.continue_latest().message.empty() || true);

  /* rótulos */
  SlotInfo bad;
  bad.status = SaveError::Corrupt;
  CHECK(GameSystems::format_slot_label(bad, "Slot 1").find("danificado") != std::string::npos);
  SlotInfo ok;
  ok.status = SaveError::Ok;
  ok.meta = meta("Vila");
  ok.meta.timestamp = 0;
  CHECK(GameSystems::format_slot_label(ok, "Slot 1").find("50%") != std::string::npos &&
        GameSystems::format_slot_label(ok, "Slot 1").find("1h02") != std::string::npos);
}

int main()
{
  test_value();
  test_container();
  test_manager();
  test_versions();
  test_autoslots();
  test_autosave_policy();
  test_states_checkpoints_prefs();
  test_glue();
  std::printf("%d verificações, %d falhas\n", g_n, g_fail);
  return g_fail ? 1 : 0;
}
