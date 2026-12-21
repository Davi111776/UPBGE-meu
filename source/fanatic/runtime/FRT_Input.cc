/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FRT_Input.h"

#include <sstream>

namespace fanatic::runtime {

static long long raw_key(Device d, int code) { return ((long long)(int)d << 32) | (unsigned)code; }

InputManager::Action *InputManager::act(const std::string &n)
{
  auto it = actions_.find(n);
  return it == actions_.end() ? nullptr : &it->second;
}
const InputManager::Action *InputManager::act(const std::string &n) const
{
  auto it = actions_.find(n);
  return it == actions_.end() ? nullptr : &it->second;
}

bool InputManager::define_action(const std::string &name, ActionKind kind)
{
  if (name.empty() || actions_.count(name)) {
    return false;
  }
  actions_[name].kind = kind;
  return true;
}
bool InputManager::has_action(const std::string &n) const { return act(n) != nullptr; }

bool InputManager::bind(const std::string &action, const Binding &b)
{
  Action *a = act(action);
  if (!a) {
    return false;
  }
  a->binds.push_back(b);
  return true;
}
void InputManager::clear_bindings(const std::string &action)
{
  if (Action *a = act(action)) {
    a->binds.clear();
  }
}
const std::vector<Binding> *InputManager::bindings(const std::string &action) const
{
  const Action *a = act(action);
  return a ? &a->binds : nullptr;
}

bool InputManager::capture(Device d, int code, float v)
{
  if (rebind_.empty()) {
    return false;
  }
  /* Eixos analógicos só capturam com deflexão clara; teclas/botões ao apertar. */
  const bool analog = (d == Device::GamepadAxis || d == Device::MouseAxis);
  if ((analog && std::fabs(v) < 0.6f) || (!analog && v < 0.5f)) {
    return false;
  }
  if (Action *a = act(rebind_)) {
    Binding b;
    b.device = d;
    b.code = code;
    b.scale = (analog && v < 0.0f) ? -1.0f : 1.0f;
    a->binds.clear();
    a->binds.push_back(b);
  }
  rebind_.clear();
  return true;
}

void InputManager::set_key(int code, bool down)
{
  if (capture(Device::Key, code, down ? 1.0f : 0.0f)) {
    return;
  }
  raw_[raw_key(Device::Key, code)] = down ? 1.0f : 0.0f;
}
void InputManager::set_mouse_button(int code, bool down)
{
  if (capture(Device::MouseButton, code, down ? 1.0f : 0.0f)) {
    return;
  }
  raw_[raw_key(Device::MouseButton, code)] = down ? 1.0f : 0.0f;
}
void InputManager::add_mouse_delta(float dx, float dy)
{
  mdx_ += dx;
  mdy_ += dy;
  raw_[raw_key(Device::MouseAxis, 0)] += dx;
  raw_[raw_key(Device::MouseAxis, 1)] += dy;
}
void InputManager::set_gamepad_button(int code, bool down)
{
  if (capture(Device::GamepadButton, code, down ? 1.0f : 0.0f)) {
    return;
  }
  raw_[raw_key(Device::GamepadButton, code)] = down ? 1.0f : 0.0f;
}
void InputManager::set_gamepad_axis(int code, float v)
{
  if (capture(Device::GamepadAxis, code, v)) {
    return;
  }
  raw_[raw_key(Device::GamepadAxis, code)] = clampf(v, -1.0f, 1.0f);
}

float InputManager::raw(Device d, int code) const
{
  auto it = raw_.find(raw_key(d, code));
  return it == raw_.end() ? 0.0f : it->second;
}

/* ------------------------------------------------------------------ Touch */

void InputManager::add_virtual_joystick(
    const std::string &ax, const std::string &ay, float cx, float cy, float r)
{
  sticks_.push_back({ax, ay, cx, cy, r});
}
void InputManager::add_virtual_button(const std::string &action, float cx, float cy, float r)
{
  vbuttons_.push_back({action, cx, cy, r});
}
void InputManager::set_swipe_action(SwipeDir d, const std::string &action) { swipe_[(int)d] = action; }

void InputManager::touch_down(int id, float x, float y, float time_s)
{
  for (const Touch &t : touches_) {
    if (t.id == id) {
      return;
    }
  }
  Touch t{id, x, y, x, y, time_s, -1, -1};
  /* Cada controle virtual captura no máximo um dedo (multitouch independente). */
  for (size_t i = 0; i < sticks_.size() && t.stick < 0 && t.button < 0; i++) {
    const Stick &s = sticks_[i];
    const float dx = x - s.cx, dy = y - s.cy;
    bool taken = false;
    for (const Touch &o : touches_) {
      taken |= (o.stick == (int)i);
    }
    if (!taken && dx * dx + dy * dy <= s.r * s.r * 2.25f) {
      t.stick = (int)i;
    }
  }
  for (size_t i = 0; i < vbuttons_.size() && t.stick < 0 && t.button < 0; i++) {
    const VButton &b = vbuttons_[i];
    const float dx = x - b.cx, dy = y - b.cy;
    if (dx * dx + dy * dy <= b.r * b.r) {
      t.button = (int)i;
      if (Action *a = act(b.action)) {
        a->virtual_value = 1.0f;
      }
    }
  }
  touches_.push_back(t);
}

void InputManager::touch_move(int id, float x, float y)
{
  for (Touch &t : touches_) {
    if (t.id == id) {
      t.x = x;
      t.y = y;
    }
  }
}

void InputManager::touch_up(int id, float time_s)
{
  for (size_t i = 0; i < touches_.size(); i++) {
    if (touches_[i].id != id) {
      continue;
    }
    const Touch t = touches_[i];
    touches_.erase(touches_.begin() + i);
    if (t.button >= 0) {
      if (Action *a = act(vbuttons_[t.button].action)) {
        a->virtual_value = 0.0f;
      }
    }
    if (t.stick >= 0) {
      if (Action *a = act(sticks_[t.stick].ax)) {
        a->virtual_value = 0.0f;
      }
      if (Action *a = act(sticks_[t.stick].ay)) {
        a->virtual_value = 0.0f;
      }
    }
    if (t.stick < 0 && t.button < 0) { /* swipe só em dedos livres */
      const float dx = t.x - t.x0, dy = t.y - t.y0;
      const float dist = std::sqrt(dx * dx + dy * dy);
      if (dist >= swipe_min_ && (time_s - t.t0) <= swipe_max_t_) {
        SwipeDir d = std::fabs(dx) > std::fabs(dy) ? (dx > 0 ? SwipeDir::Right : SwipeDir::Left)
                                                   : (dy > 0 ? SwipeDir::Down : SwipeDir::Up);
        if (Action *a = act(swipe_[(int)d])) {
          a->pulse = 1;
        }
      }
    }
    return;
  }
}

/* ------------------------------------------------------------------ Quadro */

void InputManager::begin_frame()
{
  for (Touch &t : touches_) {
    if (t.stick >= 0) {
      const Stick &s = sticks_[t.stick];
      float dx = clampf((t.x - s.cx) / s.r, -1.0f, 1.0f);
      float dy = clampf((t.y - s.cy) / s.r, -1.0f, 1.0f);
      const float l = std::sqrt(dx * dx + dy * dy);
      if (l > 1.0f) {
        dx /= l;
        dy /= l;
      }
      if (Action *a = act(s.ax)) {
        a->virtual_value = dx;
      }
      if (Action *a = act(s.ay)) {
        a->virtual_value = -dy; /* tela: y cresce para baixo; "frente" = para cima */
      }
    }
  }
  for (auto &kv : actions_) {
    Action &a = kv.second;
    a.prev = a.value;
    a.was_down = a.down;
    float v = 0.0f;
    for (const Binding &b : a.binds) {
      float r = raw(b.device, b.code);
      if (b.device == Device::GamepadAxis && std::fabs(r) < b.deadzone) {
        r = 0.0f;
      }
      v += r * b.scale;
    }
    v += a.virtual_value;
    if (a.pulse) {
      v += 1.0f;
    }
    a.value = a.kind == ActionKind::Button ? (std::fabs(v) >= press_threshold_ ? 1.0f : 0.0f) : clampf(v, -1.0f, 1.0f);
    a.down = std::fabs(a.value) >= press_threshold_;
  }
}

void InputManager::end_frame()
{
  mdx_ = mdy_ = 0.0f;
  raw_[raw_key(Device::MouseAxis, 0)] = 0.0f;
  raw_[raw_key(Device::MouseAxis, 1)] = 0.0f;
  for (auto &kv : actions_) {
    kv.second.pulse = 0;
  }
}

bool InputManager::down(const std::string &n) const
{
  const Action *a = act(n);
  return a && a->down;
}
bool InputManager::pressed(const std::string &n) const
{
  const Action *a = act(n);
  return a && a->down && !a->was_down;
}
bool InputManager::released(const std::string &n) const
{
  const Action *a = act(n);
  return a && !a->down && a->was_down;
}
float InputManager::value(const std::string &n) const
{
  const Action *a = act(n);
  return a ? a->value : 0.0f;
}

bool InputManager::begin_rebind(const std::string &action)
{
  if (!act(action)) {
    return false;
  }
  rebind_ = action;
  return true;
}

/* ------------------------------------------------------------ Persistência */

std::string InputManager::serialize() const
{
  std::ostringstream o;
  o << "# fanatic input v1\n";
  for (const auto &kv : actions_) {
    o << "action " << kv.first << ' ' << (kv.second.kind == ActionKind::Axis ? "axis" : "button") << '\n';
    for (const Binding &b : kv.second.binds) {
      o << "bind " << kv.first << ' ' << (int)b.device << ' ' << b.code << ' ' << b.scale << ' ' << b.deadzone
        << '\n';
    }
  }
  return o.str();
}

bool InputManager::deserialize(const std::string &text)
{
  std::map<std::string, Action> out;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    std::string cmd, name;
    ls >> cmd >> name;
    if (cmd == "action") {
      std::string k;
      ls >> k;
      if (name.empty() || (k != "axis" && k != "button")) {
        return false;
      }
      out[name].kind = k == "axis" ? ActionKind::Axis : ActionKind::Button;
    }
    else if (cmd == "bind") {
      int dev, code;
      float sc, dz;
      if (!(ls >> dev >> code >> sc >> dz) || dev < 0 || dev > (int)Device::GamepadAxis || !out.count(name)) {
        return false;
      }
      out[name].binds.push_back({(Device)dev, code, sc, dz});
    }
    else {
      return false;
    }
  }
  /* Só aplica se tudo estiver válido; preserva estado de execução das ações existentes. */
  for (auto &kv : out) {
    Action &dst = actions_[kv.first];
    dst.kind = kv.second.kind;
    dst.binds = kv.second.binds;
  }
  return true;
}

}  // namespace fanatic::runtime
