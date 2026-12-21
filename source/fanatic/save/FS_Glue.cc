/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FS_Glue.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace fanatic::save {

GameSystems::GameSystems(runtime::Runtime &rt, ui::UIManager *ui, const std::string &save_dir)
    : saves(save_dir), rt_(rt), ui_(ui)
{
}

bool GameSystems::safe_to_save() const { return unsafe_reason().empty(); }

std::string GameSystems::unsafe_reason() const
{
  if (rt_.state() == runtime::RuntimeState::Stopped) return "o jogo não está em execução";
  if (rt_.scenes.busy()) return "troca de cena em andamento";
  if (rt_.cutscenes.playing()) return "cutscene em andamento";
  if (pending_) return "carregamento em andamento";
  return "";
}

void GameSystems::notify(const std::string &t)
{
  if (ui_) ui_->notify(t);
}

void GameSystems::attach()
{
  for (int t : tokens_) rt_.unsubscribe(t);
  tokens_.clear();

  if (!attached_) {
    attached_ = true;
    /* cenas: encadeia o callback existente */
    auto prev = rt_.scenes.on_scene_activated;
    rt_.scenes.on_scene_activated = [this, prev](const std::string &scene, const runtime::SpawnPoint *sp) {
      if (prev) prev(scene, sp);
      if (pending_) {
        finish_load();
        return;
      }
      if (autosave.config.on_area_change) autosave.request("area_change:" + scene);
    };
    /* checkpoints → evento no barramento + autosave */
    checkpoints.on_activated = [this](const Checkpoint &c) {
      runtime::Vec3 p{c.x, c.y, c.z};
      rt_.emit("checkpoint:" + c.id, &p);
      if (autosave.config.on_checkpoint) autosave.request("checkpoint:" + c.id);
    };
    /* política de autosave */
    autosave.is_safe = [this]() {
      if (!safe_to_save()) return false;
      return states.stack().empty() || states.save_safe();
    };
    autosave.save_fn = [this]() { return save_auto_now().ok(); };
    /* UI: encadeia o emit */
    if (ui_) {
      auto pe = ui_->emit;
      ui_->emit = [this, pe](const std::string &ev) {
        if (!handle_event(ev) && pe) pe(ev);
      };
    }
  }
  for (const std::string &e : autosave.config.events) {
    tokens_.push_back(rt_.subscribe(e, [this, e](const std::string &, const runtime::Vec3 *) { autosave.event(e); }));
  }
}

void GameSystems::tick(float dt)
{
  if (dt <= 0) return;
  states.update(dt);
  if (rt_.state() == runtime::RuntimeState::Running && (states.stack().empty() || states.current() == "Playing")) {
    playtime_s += dt;
  }
  autosave.update(dt);
}

/* --------------------------------------------------------------- Salvar */

Value GameSystems::build_data(SlotMeta *meta, bool autosave_flag)
{
  Value root = Value::object();
  Value f = Value::object();
  f.set("scene", rt_.scenes.current_scene());
  f.set("checkpoints", checkpoints.to_value());
  f.set("playtime_s", playtime_s);
  root.set("fanatic", f);
  Value game = Value::object();
  if (collect) collect(game);
  root.set("game", game);

  meta->scene = rt_.scenes.current_scene();
  if (const Checkpoint *c = checkpoints.current()) meta->checkpoint = c->id;
  meta->playtime_s = playtime_s;
  meta->progress = checkpoints.progress();
  meta->autosave = autosave_flag;
  if (fill_meta) fill_meta(*meta);
  return root;
}

SaveResult GameSystems::write_slot(const std::string &slot, const std::string &name, bool autosave_flag)
{
  SlotMeta meta;
  meta.name = name;
  Value data = build_data(&meta, autosave_flag);
  return saves.save(slot, meta, data);
}

SaveResult GameSystems::save_slot(const std::string &slot, const std::string &name)
{
  SaveResult r;
  std::string why = unsafe_reason();
  if (!why.empty()) {
    r.error = SaveError::IoError;
    r.message = "agora não é seguro salvar: " + why;
    notify("Não é possível salvar agora");
    return r;
  }
  r = write_slot(slot, name, false);
  notify(r.ok() ? "Jogo salvo" : "Falha ao salvar: " + r.message);
  refresh_slot_screens();
  return r;
}

SaveResult GameSystems::save_auto_now()
{
  SaveResult r = write_slot(saves.next_autosave_slot(), "Autosave", true);
  if (r.ok()) notify("Autosave");
  refresh_slot_screens();
  return r;
}

/* -------------------------------------------------------------- Carregar */

LoadResult GameSystems::load_slot(const std::string &slot)
{
  LoadResult r;
  if (pending_ || rt_.scenes.busy()) {
    r.error = SaveError::IoError;
    r.message = "já há uma troca de cena ou carregamento em andamento";
    return r;
  }
  r = saves.load(slot);
  if (!r.ok()) {
    notify("Não foi possível carregar: " + r.message);
    return r;
  }
  const Value &f = r.data.get("fanatic");
  const std::string scene = f.get("scene").as_string();
  if (!scene.empty() && !rt_.scenes.has_scene(scene)) {
    r.error = SaveError::Corrupt;
    r.message = "a cena do save não existe neste jogo: " + scene;
    notify("Save incompatível: " + r.message);
    return r;
  }
  /* A partir daqui nada falha por dados: o estado atual só muda se tudo estiver válido. */
  if (prepare) prepare(r.data);
  checkpoints.from_value(f.get("checkpoints"));
  playtime_s = f.get("playtime_s").as_double();
  pending_game_ = r.data.get("game");
  pending_ = true;
  std::string spawn;
  const Checkpoint *cp = checkpoints.current();
  if (cp && cp->scene == scene) spawn = cp->spawn;

  if (scene.empty() || scene == rt_.scenes.current_scene()) {
    if (cp && cp->scene == scene && rt_.on_spawn) {
      runtime::SpawnPoint sp;
      sp.name = cp->spawn;
      sp.position = {cp->x, cp->y, cp->z};
      sp.yaw_deg = cp->yaw_deg;
      rt_.on_spawn(sp);
    }
    finish_load();
  }
  else if (!rt_.scenes.request_transition(scene, spawn, true)) {
    pending_ = false;
    r.error = SaveError::IoError;
    r.message = "não foi possível iniciar a troca de cena";
    notify(r.message);
  }
  refresh_slot_screens();
  return r;
}

void GameSystems::finish_load()
{
  pending_ = false;
  std::string err;
  if (apply && !apply(pending_game_, &err)) {
    notify("O jogo recusou os dados do save: " + err);
  }
  pending_game_ = Value();
  if (states.has_state("Playing") && states.current() != "Playing") states.change("Playing");
  autosave.reset_timer();
  rt_.emit("save:loaded");
}

LoadResult GameSystems::continue_latest()
{
  std::string id = saves.latest_slot();
  if (id.empty()) {
    LoadResult r;
    r.error = SaveError::NotFound;
    r.message = "nenhum save encontrado";
    return r;
  }
  return load_slot(id);
}

/* -------------------------------------------------------------------- UI */

static std::string fmt_time(int64_t t)
{
  std::time_t tt = (std::time_t)t;
  std::tm tm{};
#if defined(_WIN32)
  gmtime_s(&tm, &tt);
#else
  gmtime_r(&tt, &tm);
#endif
  char b[32];
  std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", &tm);
  return b;
}

std::string GameSystems::format_slot_label(const SlotInfo &si, const std::string &title)
{
  switch (si.status) {
    case SaveError::NotFound: return title + " — vazio";
    case SaveError::TooNew: return title + " — [versão mais nova do jogo]";
    case SaveError::Ok: break;
    default: return title + " — [danificado]";
  }
  const SlotMeta &m = si.meta;
  char b[256];
  int mins = (int)(m.playtime_s / 60.0);
  std::snprintf(b, sizeof b, "%s — %s · %d%% · %dh%02d · %s%s", title.c_str(), m.name.c_str(),
                (int)std::lround(m.progress * 100.0), mins / 60, mins % 60, fmt_time(m.timestamp).c_str(),
                si.from_backup ? " (recuperado)" : "");
  return b;
}

static ui::Widget *add_button(ui::Widget *p, const std::string &n, const std::string &t, const std::string &ev,
                              ui::Vec2 pos, ui::Vec2 size)
{
  ui::Widget *w = p->add(ui::WidgetType::Button, n);
  w->text = t;
  w->click_event = ev;
  w->font_size = 20;
  w->set_fixed({0.5f, 0.5f}, {0.5f, 0.5f}, pos, size);
  return w;
}

void GameSystems::build_slot_screens()
{
  if (!ui_) return;
  struct Mode {
    const char *screen, *title, *prefix;
    bool autos;
  };
  const Mode modes[2] = {{"SaveSlots", "Salvar jogo", "save:do:", false}, {"LoadSlots", "Carregar jogo", "save:load:", true}};
  for (const Mode &m : modes) {
    if (ui_->screen(m.screen)) continue;
    ui::Screen *s = ui_->create_screen(m.screen, 25, true, true);
    if (!s) continue;
    ui::Widget *r = s->root.get();
    ui::Widget *bg = r->add(ui::WidgetType::Panel, "Background");
    bg->set_stretch(0, 0, 0, 0);
    bg->bg = {0.04f, 0.04f, 0.07f, 0.95f};
    ui::Widget *t = r->add(ui::WidgetType::Text, "Title");
    t->text = m.title;
    t->font_size = 48;
    t->set_fixed({0.5f, 0}, {0.5f, 0}, {0, 50}, {800, 60});
    std::vector<std::string> ids;
    if (m.autos) for (int i = 1; i <= saves.autosave_slots; i++) ids.push_back(saves.auto_id(i));
    for (int i = 1; i <= saves.manual_slots; i++) ids.push_back(saves.manual_id(i));
    const int rows = ((int)ids.size() + 1) / 2;
    const float y0 = -((rows - 1) * 56.0f) / 2.0f + 20.0f;
    for (size_t i = 0; i < ids.size(); i++) {
      float x = (i % 2 == 0) ? -300.0f : 300.0f;
      float y = y0 + (float)(i / 2) * 56.0f;
      add_button(r, "Slot_" + ids[i], ids[i], m.prefix + ids[i], {x, y}, {580, 48});
    }
    ui::Widget *b = r->add(ui::WidgetType::Button, "Back");
    b->text = "Voltar";
    b->click_event = "back";
    b->set_fixed({0.5f, 1}, {0.5f, 1}, {0, -30}, {240, 48});
  }
  refresh_slot_screens();
}

void GameSystems::refresh_slot_screens()
{
  if (!ui_) return;
  for (const char *scr : {"SaveSlots", "LoadSlots"}) {
    ui::Screen *s = ui_->screen(scr);
    if (!s) continue;
    const bool saving = std::string(scr) == "SaveSlots";
    for (auto &c : s->root->children) {
      if (c->name.rfind("Slot_", 0) != 0) continue;
      const std::string id = c->name.substr(5);
      SlotInfo si = saves.info(id);
      std::string title = id.rfind("auto_", 0) == 0 ? "Auto " + id.substr(5) : "Slot " + id.substr(id.find('_') + 1);
      c->text = format_slot_label(si, title);
      c->enabled = saving ? true : (si.status == SaveError::Ok);
    }
  }
  /* botão Continuar do menu principal */
  if (ui::Screen *mm = ui_->screen("MainMenu")) {
    if (ui::Widget *cb = mm->root->find("Continue")) cb->enabled = !saves.latest_slot().empty();
    if (ui::Widget *lb = mm->root->find("Load")) lb->enabled = !saves.latest_slot().empty();
  }
}

void GameSystems::add_menu_buttons()
{
  if (!ui_) return;
  build_slot_screens();
  if (ui::Screen *mm = ui_->screen("MainMenu")) {
    if (!mm->root->find("Continue")) add_button(mm->root.get(), "Continue", "Continuar", "save:continue", {0, -126}, {320, 52});
    if (!mm->root->find("Load")) add_button(mm->root.get(), "Load", "Carregar jogo", "goto:LoadSlots", {0, 204}, {320, 52});
  }
  if (ui::Screen *pm = ui_->screen("Pause")) {
    if (!pm->root->find("Save")) add_button(pm->root.get(), "Save", "Salvar jogo", "goto:SaveSlots", {0, 204}, {320, 52});
    if (!pm->root->find("Load")) add_button(pm->root.get(), "Load", "Carregar jogo", "goto:LoadSlots", {0, 270}, {320, 52});
  }
  refresh_slot_screens();
}

bool GameSystems::handle_event(const std::string &ev)
{
  if (ev.rfind("save:", 0) != 0) return false;
  if (ev == "save:continue") {
    LoadResult r = continue_latest();
    if (r.ok() && ui_) ui_->close_menus();
    return true;
  }
  auto slot_of = [&](const char *p) { return ev.substr(std::char_traits<char>::length(p)); };
  if (ev.rfind("save:do:", 0) == 0) {
    save_slot(slot_of("save:do:"));
    return true;
  }
  if (ev.rfind("save:load:", 0) == 0) {
    LoadResult r = load_slot(slot_of("save:load:"));
    if (r.ok() && ui_) ui_->close_menus();
    return true;
  }
  if (ev.rfind("save:delete:", 0) == 0) {
    saves.remove(slot_of("save:delete:"));
    refresh_slot_screens();
    return true;
  }
  return false; /* "save:loaded" etc. não são comandos */
}

}  // namespace fanatic::save
