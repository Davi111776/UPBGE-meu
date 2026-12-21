// Fluxo Pausa -> Configurações (Eevee para jogos) -> Voltar -> Retomar.
// Usa o Runtime e a UI reais; a tela "Settings" é criada como em KX_FanaticGraphics::setup.
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "FUI_Presets.h"

using namespace fanatic::ui;
namespace rt = fanatic::runtime;

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { g_n++; if (!(c)) { g_fail++; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static Widget *W(UIManager &ui, const char *s, const char *w) { return ui.screen(s)->root->find(w); }

static void gfx_button(Widget *root, const char *name, const char *event, float y)
{
  Widget *b = root->add(WidgetType::Button, name);
  b->click_event = event;
  b->font_size = 22;
  b->set_fixed({0.5f, 0.5f}, {0.5f, 0.5f}, {0.0f, y}, {360.0f, 52.0f});
}

int main()
{
  rt::Runtime r;
  rt::CameraView v;
  r.cameras.add_camera("Main", v);
  r.cameras.set_game_camera("Main");
  CHECK(r.start());
  rt::SceneDesc game;
  game.name = "Gameplay";
  r.scenes.register_scene(game);
  r.scenes.load_initial("Gameplay");

  UIManager ui;
  ui.set_screen_size(1280, 720);
  build_hud(ui);
  build_pause_menu(ui);
  ui.show("HUD");

  /* Igual a KX_FanaticGraphics::setup. */
  Screen *s = ui.create_screen("Settings", 25, true, true);
  CHECK(s != nullptr);
  gfx_button(s->root.get(), "Low", "gfx:low", -130.0f);
  gfx_button(s->root.get(), "Medium", "gfx:medium", -64.0f);
  gfx_button(s->root.get(), "High", "gfx:high", 2.0f);
  gfx_button(s->root.get(), "Fps", "gfx:fps", 90.0f);
  gfx_button(s->root.get(), "Back", "back", 170.0f);

  UIRuntimeGlue glue(ui, r);
  std::vector<std::string> seen;
  auto chained = ui.emit; /* como em KX_FanaticSceneLink: trata gfx:* e repassa o resto */
  ui.emit = [&](const std::string &ev) {
    if (ev.rfind("gfx:", 0) == 0) {
      seen.push_back(ev);
    }
    else if (chained) {
      chained(ev);
    }
  };

  std::vector<rt::Actor> none;
  auto frame = [&](float dt) { r.tick(dt, none, rt::Listener()); glue.update(dt); };
  auto click = [&](Widget *w) {
    ui.pointer_move(w->rect.center());
    ui.pointer_down(w->rect.center());
    ui.pointer_up(w->rect.center());
  };
  auto press = [&](int key) {
    r.input.set_key(key, true);
    frame(0.016f);
    r.input.set_key(key, false);
    frame(0.016f);
  };
  r.input.bind(rt::Runtime::kActionPause, {rt::Device::Key, 'P'});
  for (int i = 0; i < 20; i++) {
    frame(0.05f);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CHECK(r.state() == rt::RuntimeState::Running);

  /* 1. Pausa mostra o botão Configurações. */
  press('P');
  CHECK(r.state() == rt::RuntimeState::Paused && ui.is_visible("Pause"));
  CHECK(W(ui, "Pause", "Settings")->visible);

  /* 2. Clique em Configurações: a tela abre e a pausa NÃO a cobre de volta. */
  click(W(ui, "Pause", "Settings"));
  for (int i = 0; i < 5; i++) frame(0.016f);
  CHECK(ui.is_visible("Settings"));
  CHECK(!ui.is_visible("Pause"));
  CHECK(r.state() == rt::RuntimeState::Paused);

  /* 3. Botões de perfil e FPS chegam como eventos gfx:*. */
  frame(0.016f);
  click(W(ui, "Settings", "Medium"));
  click(W(ui, "Settings", "Low"));
  click(W(ui, "Settings", "High"));
  click(W(ui, "Settings", "Fps"));
  CHECK(seen.size() == 4);
  if (seen.size() == 4) {
    CHECK(seen[0] == "gfx:medium" && seen[1] == "gfx:low" && seen[2] == "gfx:high" && seen[3] == "gfx:fps");
  }
  for (int i = 0; i < 3; i++) frame(0.016f);
  CHECK(ui.is_visible("Settings") && !ui.is_visible("Pause"));

  /* 4. Voltar devolve o menu de pausa. */
  click(W(ui, "Settings", "Back"));
  for (int i = 0; i < 3; i++) frame(0.016f);
  CHECK(!ui.is_visible("Settings") && ui.is_visible("Pause"));

  /* 5. Retomar fecha tudo. */
  press('P');
  CHECK(r.state() == rt::RuntimeState::Running);
  CHECK(!ui.is_visible("Pause") && !ui.is_visible("Settings"));

  /* 6. Retomar com Configurações aberta também não deixa o menu preso na tela. */
  press('P');
  CHECK(r.state() == rt::RuntimeState::Paused);
  click(W(ui, "Pause", "Settings"));
  for (int i = 0; i < 3; i++) frame(0.016f);
  CHECK(ui.is_visible("Settings"));
  press('P');
  for (int i = 0; i < 3; i++) frame(0.016f);
  CHECK(r.state() == rt::RuntimeState::Running);
  CHECK(!ui.is_visible("Settings") && !ui.is_visible("Pause"));
  CHECK(ui.is_visible("HUD"));

  std::printf("%d verificações, %d falhas\n", g_n, g_fail);
  return g_fail ? 1 : 0;
}
