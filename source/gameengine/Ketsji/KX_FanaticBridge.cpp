/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "KX_FanaticBridge.h"

#include <cstdio>
#include <memory>
#include <string>

#include "BLF_api.h"
#include "DRW_render.h"
#include "FRT_Runtime.h"
#include "FUI_Presets.h"
#include "GPU_immediate.h"
#include "GPU_matrix.h"
#include "GPU_state.h"
#include "KX_Camera.h"
#include "KX_FanaticAudio.h"
#include "KX_FanaticScene.h"
#include "KX_Scene.h"
#include "RAS_ICanvas.h"
#include "SCA_IInputDevice.h"
#ifdef WITH_SDL
#  include "DEV_Joystick.h"
#endif

namespace frt = fanatic::runtime;
namespace fui = fanatic::ui;

static std::unique_ptr<frt::Runtime> g_runtime;
static std::unique_ptr<fui::UIManager> g_ui;
static std::unique_ptr<fui::UIRuntimeGlue> g_glue;
static std::unique_ptr<KX_FanaticSceneLink> g_link;
static bool g_exit = false;
static bool g_mouse_was_down = false;
static bool g_was_paused = false;
static RAS_ICanvas::RAS_MouseState g_old_mouse = RAS_ICanvas::MOUSE_INVISIBLE;
static bool g_warned = false;
static float g_elapsed = 0.0f;
static float g_next_report = 5.0f;

static void create_ui()
{
  g_ui = std::make_unique<fui::UIManager>();
  fui::build_hud(*g_ui);
  fui::build_pause_menu(*g_ui);
  if (fui::Screen *menu = g_ui->screen("Pause")) {
    /* Ainda sem destino: ficam escondidos. */
    for (const char *name : {"Settings", "MainMenu"}) {
      if (fui::Widget *button = menu->root->find(name)) {
        button->visible = false;
      }
    }
  }
  if (fui::Screen *hud = g_ui->screen("HUD")) {
    if (fui::Widget *cross = hud->root->find("Crosshair")) {
      cross->set_fixed({0.5f, 0.5f}, {0.5f, 0.5f}, {0, 0}, {32, 32});
    }
  }
  g_ui->vars.set("Health", 100.0);
  g_ui->vars.set("Stamina", 100.0);
  g_ui->vars.set("Ammo", 0.0);
  g_ui->vars.set("MagSize", 0.0);
  g_ui->vars.set("Coins", 0.0);
  g_ui->vars.set("Score", 0.0);
  fui::build_loading_screen(*g_ui, g_runtime->scenes.loading_config);
  g_ui->show("HUD");
}

static bool held(SCA_IInputDevice *device, SCA_IInputDevice::SCA_EnumInputs code)
{
  SCA_InputEvent &event = device->GetInput(code);
  return event.Find(SCA_InputEvent::ACTIVE) || event.Find(SCA_InputEvent::JUSTACTIVATED);
}

/* Ações do jogo e do menu. Esc continua sendo a tecla de saída do UPBGE. */
static void bind_game_keys()
{
  frt::InputManager &in = g_runtime->input;
  in.bind(frt::Runtime::kActionPause, {frt::Device::Key, 'P', 1.0f});
  in.bind(frt::Runtime::kActionPause, {frt::Device::GamepadButton, 6, 1.0f}); /* Start */
}

/* Repassa teclado, mouse e controle do UPBGE para o Fanatic. */
static void feed_input(SCA_IInputDevice *device, RAS_ICanvas *canvas)
{
  frt::InputManager &in = g_runtime->input;
  static const struct {
    SCA_IInputDevice::SCA_EnumInputs engine;
    int code;
  } keys[] = {
      {SCA_IInputDevice::PKEY, 'P'},
      {SCA_IInputDevice::WKEY, 'W'},
      {SCA_IInputDevice::AKEY, 'A'},
      {SCA_IInputDevice::SKEY, 'S'},
      {SCA_IInputDevice::DKEY, 'D'},
      {SCA_IInputDevice::UPARROWKEY, 1001},
      {SCA_IInputDevice::DOWNARROWKEY, 1002},
      {SCA_IInputDevice::LEFTARROWKEY, 1003},
      {SCA_IInputDevice::RIGHTARROWKEY, 1004},
      {SCA_IInputDevice::RETKEY, 13},
      {SCA_IInputDevice::SPACEKEY, 32},
      {SCA_IInputDevice::BACKSPACEKEY, 27},
  };
  for (const auto &key : keys) {
    in.set_key(key.code, held(device, key.engine));
  }

#ifdef WITH_SDL
  DEV_Joystick *joy = DEV_Joystick::GetInstance(0);
  if (joy && joy->Connected()) {
    for (int button : {0, 1, 6, 11, 12, 13, 14}) {
      in.set_gamepad_button(button, joy->aButtonPressIsPositive(button));
    }
  }
#endif

  if (g_runtime->state() == frt::RuntimeState::Paused) {
    const fui::Vec2 mouse = {
        float(device->GetInput(SCA_IInputDevice::MOUSEX).m_values.back()),
        float(device->GetInput(SCA_IInputDevice::MOUSEY).m_values.back())};
    const bool down = held(device, SCA_IInputDevice::LEFTMOUSE);
    g_ui->set_screen_size(float(canvas->GetWidth()), float(canvas->GetHeight()));
    g_ui->pointer_move(mouse);
    if (down && !g_mouse_was_down) {
      g_ui->pointer_down(mouse);
    }
    else if (!down && g_mouse_was_down) {
      g_ui->pointer_up(mouse);
    }
    g_mouse_was_down = down;
  }
  else {
    g_mouse_was_down = false;
  }
}

/* Lê as propriedades de jogo da câmera ativa para alimentar o HUD. */
static void update_ui(KX_Camera *cam, RAS_ICanvas *canvas, float dt)
{
  for (const char *name : {"Health", "Stamina", "Ammo", "MagSize", "Coins", "Score"}) {
    if (EXP_Value *prop = cam->GetProperty(name)) {
      g_ui->vars.set(name, prop->GetNumber());
    }
  }
  g_glue->update(dt); /* menus, pausa, navegação e animações */

  /* Mostra o cursor só enquanto o menu está aberto. */
  const bool paused = g_runtime->state() == frt::RuntimeState::Paused;
  if (paused != g_was_paused) {
    if (paused) {
      g_old_mouse = canvas->GetMouseState();
      canvas->SetMouseState(RAS_ICanvas::MOUSE_NORMAL);
    }
    else {
      canvas->SetMouseState(g_old_mouse);
    }
    g_was_paused = paused;
  }
}

static void fill_rect(unsigned int pos, const fui::Rect &r, const fui::Color &c, int height)
{
  immUniformColor4f(c.r, c.g, c.b, c.a);
  immRectf(pos, r.x, height - (r.y + r.h), r.x + r.w, height - r.y);
}

void KX_FanaticDraw(int width, int height)
{
  if (!g_ui) {
    return;
  }
  g_ui->set_screen_size(float(width), float(height));
  const auto commands = g_ui->build_draw_list();

  DRW_state_reset();
  GPU_matrix_reset();
  GPU_matrix_ortho_set(0, width, 0, height, -100, 100);
  GPU_depth_test(GPU_DEPTH_ALWAYS);
  GPU_face_culling(GPU_CULL_NONE);

  /* Na ordem da lista, para que os textos fiquem sobre os fundos. */
  for (const fui::DrawCmd &cmd : commands) {
    GPU_blend(GPU_BLEND_ALPHA);
    if (cmd.kind == fui::DrawCmd::Text) {
      if (cmd.text.empty()) {
        continue;
      }
      BLF_size(blf_mono_font, cmd.font_size);
      const float w = BLF_width(blf_mono_font, cmd.text.c_str(), cmd.text.size());
      float x = cmd.rect.x;
      if (cmd.align == fui::TextAlign::Center) {
        x += (cmd.rect.w - w) * 0.5f;
      }
      else if (cmd.align == fui::TextAlign::Right) {
        x += cmd.rect.w - w;
      }
      const float y = height - (cmd.rect.y + cmd.rect.h * 0.5f + cmd.font_size * 0.35f);
      BLF_color4f(blf_mono_font, cmd.color.r, cmd.color.g, cmd.color.b, cmd.color.a);
      BLF_position(blf_mono_font, x, y, 0.0f);
      BLF_draw(blf_mono_font, cmd.text.c_str(), cmd.text.size());
    }
    else if (cmd.kind != fui::DrawCmd::Image) { /* imagens: ainda não */
      GPUVertFormat *format = immVertexFormat();
      const unsigned int pos = GPU_vertformat_attr_add(
          format, "pos", GPU_COMP_F32, 2, GPU_FETCH_FLOAT);
      immBindBuiltinProgram(GPU_SHADER_3D_UNIFORM_COLOR);
      const fui::Rect &r = cmd.rect;
      if (cmd.kind == fui::DrawCmd::FillRect) {
        fill_rect(pos, r, cmd.color, height);
      }
      else { /* contorno */
        fill_rect(pos, {r.x, r.y, r.w, 2}, cmd.color, height);
        fill_rect(pos, {r.x, r.y + r.h - 2, r.w, 2}, cmd.color, height);
        fill_rect(pos, {r.x, r.y, 2, r.h}, cmd.color, height);
        fill_rect(pos, {r.x + r.w - 2, r.y, 2, r.h}, cmd.color, height);
      }
      immUnbindProgram();
    }
  }
  GPU_blend(GPU_BLEND_NONE);
}

void KX_FanaticTick(KX_Scene *scene, float dt, SCA_IInputDevice *device, RAS_ICanvas *canvas)
{
  KX_Camera *cam = scene ? scene->GetActiveCamera() : nullptr;
  if (!cam) {
    return;
  }

  const MT_Vector3 pos = cam->NodeGetWorldPosition();
  const MT_Vector3 fwd = cam->NodeGetWorldOrientation() * MT_Vector3(0.0f, 0.0f, -1.0f);
  frt::CameraView view;
  view.position = {float(pos.x()), float(pos.y()), float(pos.z())};
  view.forward = {float(fwd.x()), float(fwd.y()), float(fwd.z())};

  if (!g_runtime) {
    g_runtime = std::make_unique<frt::Runtime>();
    g_runtime->cameras.add_camera("Main", view);
    g_runtime->cameras.set_game_camera("Main");
  }
  g_runtime->cameras.update_camera("Main", view);

  if (g_runtime->state() == frt::RuntimeState::Stopped) {
    std::string warning;
    if (!g_runtime->start(&warning)) {
      if (!g_warned) {
        std::printf("[Fanatic] runtime nao iniciou: %s\n", warning.c_str());
        g_warned = true;
      }
      return;
    }
    std::printf("[Fanatic] runtime iniciado\n");
  }

  frt::Listener listener;
  listener.position = view.position;
  listener.forward = view.forward;
  const MT_Vector3 up = cam->NodeGetWorldOrientation() * MT_Vector3(0.0f, 1.0f, 0.0f);
  listener.up = {float(up.x()), float(up.y()), float(up.z())};
  if (!g_ui) {
    create_ui();
    g_glue = std::make_unique<fui::UIRuntimeGlue>(*g_ui, *g_runtime);
    g_glue->on_exit = []() { g_exit = true; };
    bind_game_keys();
    if (auto audio = KX_FanaticCreateAudio()) {
      g_runtime->audio.set_backend(audio);
    }
    /* Depois da UI e da glue: a ligação encadeia os callbacks delas. */
    g_link = std::make_unique<KX_FanaticSceneLink>(*g_runtime, *g_ui);
  }

  g_link->begin_frame(scene);
  feed_input(device, canvas);
  g_runtime->tick(dt, g_link->actors(), listener);
  g_link->end_frame(dt);
  update_ui(cam, canvas, dt);

  g_elapsed += dt;
  if (g_elapsed >= g_next_report) {
    std::printf("[Fanatic] runtime ativo ha %.0f s\n", g_elapsed);
    g_next_report += 5.0f;
  }
  std::fflush(stdout);
}

bool KX_FanaticPaused()
{
  return g_runtime && g_runtime->state() == frt::RuntimeState::Paused;
}

bool KX_FanaticWantsExit()
{
  return g_exit;
}

void KX_FanaticStop()
{
  g_link.reset();
  g_glue.reset();
  g_exit = false;
  g_mouse_was_down = false;
  g_was_paused = false;
  if (g_runtime) {
    g_runtime->stop();
    g_runtime.reset();
    std::printf("[Fanatic] runtime encerrado\n");
    std::fflush(stdout);
  }
  g_ui.reset();
  g_warned = false;
  g_elapsed = 0.0f;
  g_next_report = 5.0f;
}
