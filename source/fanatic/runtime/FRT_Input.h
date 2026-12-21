/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Input Manager: ações abstratas (MoveForward, Jump, Interact, Pause...) ligadas
 * a teclado, mouse, gamepad e controles touch (joystick virtual, botões, swipe,
 * multitouch). A lógica de ações é a mesma em todas as plataformas; a camada de
 * plataforma só alimenta os métodos `set_*`/`touch_*`.
 */

#include <map>
#include <string>
#include <vector>

#include "FRT_Math.h"

namespace fanatic::runtime {

enum class Device : unsigned char { Key, MouseButton, MouseAxis, GamepadButton, GamepadAxis };

struct Binding {
  Device device = Device::Key;
  int code = 0;       /* tecla (ASCII/código da plataforma), botão ou eixo */
  float scale = 1.0f; /* -1 inverte; teclas: +1/-1 formam eixo (W/S) */
  float deadzone = 0.15f; /* só eixos analógicos */
};

enum class ActionKind : unsigned char { Button, Axis };

enum class SwipeDir : unsigned char { None, Left, Right, Up, Down };

class InputManager {
 public:
  /* --- Ações e bindings --- */
  bool define_action(const std::string &name, ActionKind kind = ActionKind::Button);
  bool has_action(const std::string &name) const;
  bool bind(const std::string &action, const Binding &b);
  void clear_bindings(const std::string &action);
  const std::vector<Binding> *bindings(const std::string &action) const;

  /* --- Entrada bruta (plataforma) --- */
  void set_key(int code, bool down);
  void set_mouse_button(int code, bool down);
  void add_mouse_delta(float dx, float dy);
  void set_gamepad_button(int code, bool down);
  void set_gamepad_axis(int code, float value);

  /* --- Touch (Android): multitouch por id --- */
  void set_screen_size(float w, float h) { sw_ = w; sh_ = h; }
  void touch_down(int id, float x, float y, float time_s);
  void touch_move(int id, float x, float y);
  void touch_up(int id, float time_s);
  int touch_count() const { return (int)touches_.size(); }

  /* Controles virtuais (coordenadas em pixels). */
  void add_virtual_joystick(const std::string &axis_x, const std::string &axis_y, float cx, float cy, float radius);
  void add_virtual_button(const std::string &action, float cx, float cy, float radius);
  void set_swipe_action(SwipeDir d, const std::string &action);
  void set_swipe_params(float min_dist, float max_time) { swipe_min_ = min_dist; swipe_max_t_ = max_time; }

  /* --- Quadro --- */
  void begin_frame();  /* chamar antes de ler; calcula pressed/released */
  void end_frame();    /* zera deltas e pulsos */

  /* --- Consulta --- */
  bool down(const std::string &action) const;
  bool pressed(const std::string &action) const;   /* subiu neste quadro */
  bool released(const std::string &action) const;
  float value(const std::string &action) const;    /* [-1,1] (botão: 0/1) */
  Vec3 mouse_delta() const { return {mdx_, mdy_, 0.0f}; }

  /* --- Reconfiguração --- */
  bool begin_rebind(const std::string &action);    /* próximo input bruto vira o binding */
  bool rebinding() const { return !rebind_.empty(); }
  void cancel_rebind() { rebind_.clear(); }

  /* --- Persistência (texto simples, uma linha por binding) --- */
  std::string serialize() const;
  bool deserialize(const std::string &text);

 private:
  struct Action {
    ActionKind kind = ActionKind::Button;
    std::vector<Binding> binds;
    float value = 0.0f, prev = 0.0f;
    float virtual_value = 0.0f; /* touch */
    int pulse = 0;              /* swipe: 1 quadro */
    bool down = false, was_down = false;
  };
  struct Touch {
    int id;
    float x0, y0, x, y, t0;
    int stick = -1, button = -1;
  };
  struct Stick {
    std::string ax, ay;
    float cx, cy, r;
  };
  struct VButton {
    std::string action;
    float cx, cy, r;
  };

  bool capture(Device d, int code, float axis_value);
  float raw(Device d, int code) const;
  Action *act(const std::string &n);
  const Action *act(const std::string &n) const;

  std::map<std::string, Action> actions_;
  std::map<long long, float> raw_; /* (device<<32|code) -> valor */
  std::string rebind_;
  float mdx_ = 0, mdy_ = 0, sw_ = 1280, sh_ = 720;
  std::vector<Touch> touches_;
  std::vector<Stick> sticks_;
  std::vector<VButton> vbuttons_;
  std::string swipe_[5];
  float swipe_min_ = 80.0f, swipe_max_t_ = 0.5f;
  float press_threshold_ = 0.5f;
};

}  // namespace fanatic::runtime
