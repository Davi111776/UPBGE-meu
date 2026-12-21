// Testes do Fanatic Runtime (Módulo 4). Compilar: ver run_all.sh.
#include <chrono>
#include <cstdio>
#include <thread>

#include "FRT_Runtime.h"

using namespace fanatic::runtime;

static int g_fail = 0, g_n = 0;
#define CHECK(c) do { g_n++; if (!(c)) { g_fail++; std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

static CameraView cam(float x, float fov = 60.0f)
{
  CameraView v;
  v.position = {x, 0, 0};
  v.fov_deg = fov;
  return v;
}

static void test_camera()
{
  CameraManager m;
  CameraView bad = cam(0, 200);
  CHECK(!m.add_camera("bad", bad));
  CHECK(m.add_camera("A", cam(0, 60)));
  CHECK(m.add_camera("B", cam(10, 90)));
  CHECK(!m.add_camera("A", cam(1)));
  CameraView v;
  std::string w;
  CHECK(!m.resolve_play_view(v, &w) && !w.empty()); /* sem Game Camera: nunca usa o editor */
  m.set_editor_view(cam(999));
  CHECK(!m.resolve_play_view(v));
  CHECK(m.set_game_camera("A") && m.resolve_play_view(v) && near(v.position.x, 0));
  CHECK(m.transition_to("B", 1.0f, Ease::Linear));
  m.update(0.5f);
  m.game_view(v);
  CHECK(near(v.position.x, 5) && near(v.fov_deg, 75));
  m.transition_to("A", 1.0f, Ease::Linear); /* interrompe a partir do que está na tela */
  m.game_view(v);
  CHECK(near(v.position.x, 5));
  m.update(1.1f);
  CHECK(m.game_camera_name() == "A" && !m.in_transition());
  CHECK(m.set_preview_camera("B") && m.game_camera_name() == "A"); /* independentes */
  CameraAnimation an;
  an.add_key({0.0f, cam(0)});
  an.add_key({2.0f, cam(20)});
  CHECK(m.play_animation("A", an) && m.animating());
  m.update(1.0f);
  m.game_view(v);
  CHECK(near(v.position.x, 10));
  m.update(5.0f);
  CHECK(!m.animating());
  m.remove_camera("A");
  CHECK(!m.resolve_play_view(v));
}

static void test_triggers()
{
  TriggerSystem ts;
  TriggerDesc t;
  t.id = "t1";
  t.half_extents = {1, 1, 1};
  t.filter_tag = "player";
  t.cooldown = 1.0f;
  CHECK(ts.add(t) && !ts.add(t));
  int enter = 0, exit = 0, stay = 0;
  auto fire = [&](const TriggerDesc &, const TriggerContext &c) {
    enter += c.event == TriggerEvent::Enter;
    exit += c.event == TriggerEvent::Exit;
    stay += c.event == TriggerEvent::Stay;
  };
  std::vector<Actor> in{{"p", "player", {0, 0, 0}}, {"npc", "npc", {0, 0, 0}}}, out{{"p", "player", {9, 0, 0}}};
  ts.update(0.1f, "", in, fire);
  ts.update(0.1f, "", in, fire);  /* permanecer não repete Enter */
  CHECK(enter == 1);
  ts.update(0.1f, "", out, fire);
  CHECK(exit == 1);
  ts.update(0.1f, "", in, fire);  /* reentra dentro do cooldown: recusado */
  CHECK(enter == 1);
  ts.update(2.0f, "", out, fire);
  ts.update(0.1f, "", in, fire);
  CHECK(enter == 2);

  TriggerSystem t2;
  TriggerDesc o;
  o.id = "once";
  o.once = true;
  o.fire_stay = true;
  o.stay_interval = 0.5f;
  o.scene = "S";
  bool allow = false;
  o.condition = [&](const TriggerContext &) { return allow; };
  t2.add(o);
  enter = exit = stay = 0;
  std::vector<Actor> a{{"p", "player", {0, 0, 0}}};
  t2.update(0.1f, "outra", a, fire);
  CHECK(enter == 0);               /* cena errada */
  t2.update(0.1f, "S", a, fire);
  CHECK(enter == 0);               /* condição recusou */
  allow = true;
  t2.update(0.1f, "S", a, fire);
  CHECK(enter == 0);               /* recusado até sair */
  t2.update(0.1f, "S", {}, fire);
  t2.update(0.1f, "S", a, fire);
  CHECK(enter == 1);
  t2.update(0.6f, "S", a, fire);
  CHECK(stay >= 1);
  t2.update(0.1f, "S", {}, fire);
  t2.update(0.1f, "S", a, fire);
  CHECK(enter == 1);               /* once */
}

static void test_scenes()
{
  SceneManager sm;
  int activated = 0;
  std::string last_spawn;
  sm.on_scene_activated = [&](const std::string &, const SpawnPoint *sp) {
    activated++;
    last_spawn = sp ? sp->name : "";
  };
  SceneDesc a;
  a.name = "A";
  SceneDesc b;
  b.name = "B";
  b.spawns = {{"porta", {1, 2, 3}, 90.0f}};
  b.make_tasks = [] {
    return std::vector<LoadTask>{{"x", 1.0f, [] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); return true; }},
                                 {"y", 3.0f, [] { return true; }}};
  };
  SceneDesc small;
  small.name = "S";
  small.small_area = true;
  SceneDesc fail;
  fail.name = "F";
  fail.make_tasks = [] { return std::vector<LoadTask>{{"ruim", 1.0f, [] { return false; }}}; };
  SceneDesc pre;
  pre.name = "P";
  pre.make_tasks = [] { return std::vector<LoadTask>{{"p", 1.0f, [] { return true; }}}; };
  for (auto *s : {&a, &b, &small, &fail, &pre}) {
    CHECK(sm.register_scene(*s));
  }
  CHECK(!sm.register_scene(a));
  CHECK(sm.load_initial("A") && sm.current_scene() == "A");
  CHECK(!sm.request_transition("nao_existe", ""));
  CHECK(sm.request_transition("B", "porta"));
  CHECK(!sm.request_transition("S", ""));  /* ocupada */
  bool saw_loading = false;
  for (int i = 0; i < 400 && sm.busy(); i++) {
    sm.update(0.05f);
    saw_loading |= sm.state() == TransitionState::Loading && sm.loading_state().visible;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CHECK(saw_loading && sm.current_scene() == "B" && last_spawn == "porta" && !sm.busy());
  CHECK(sm.request_transition("S", "") && sm.current_scene() == "S" && !sm.busy()); /* sem tela */
  /* falha: permanece na cena atual */
  bool failed = false;
  sm.on_load_failed = [&](const std::string &) { failed = true; };
  sm.request_transition("F", "");
  for (int i = 0; i < 400 && sm.busy(); i++) {
    sm.update(0.05f);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CHECK(failed && sm.current_scene() == "S" && !sm.last_error().empty());
  /* pré-carga: troca instantânea */
  CHECK(sm.preload("P"));
  for (int i = 0; i < 400 && !sm.is_preloaded("P"); i++) {
    sm.update(0.01f);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CHECK(sm.is_preloaded("P"));
  CHECK(sm.request_transition("P", "") && sm.current_scene() == "P" && !sm.busy());
  CHECK(activated >= 4);
}

static void test_input()
{
  InputManager in;
  in.define_action("MoveForward", ActionKind::Axis);
  in.define_action("MoveRight", ActionKind::Axis);
  in.define_action("Jump");
  in.define_action("Dash");
  in.bind("MoveForward", {Device::Key, 'W', 1.0f});
  in.bind("MoveForward", {Device::Key, 'S', -1.0f});
  in.bind("MoveForward", {Device::GamepadAxis, 1, 1.0f, 0.2f});
  in.bind("Jump", {Device::Key, ' '});
  in.bind("Jump", {Device::GamepadButton, 0});
  in.set_key('W', true);
  in.begin_frame();
  CHECK(near(in.value("MoveForward"), 1.0f));
  in.end_frame();
  in.set_key('S', true); /* W+S se anulam */
  in.begin_frame();
  CHECK(near(in.value("MoveForward"), 0.0f));
  in.end_frame();
  in.set_key('W', false); in.set_key('S', false);
  in.set_gamepad_axis(1, 0.1f); /* dentro da deadzone */
  in.begin_frame();
  CHECK(near(in.value("MoveForward"), 0.0f));
  in.end_frame();
  in.set_gamepad_button(0, true);
  in.begin_frame();
  CHECK(in.pressed("Jump") && in.down("Jump"));
  in.end_frame();
  in.begin_frame();
  CHECK(!in.pressed("Jump") && in.down("Jump"));
  in.end_frame();
  in.set_gamepad_button(0, false);
  in.begin_frame();
  CHECK(in.released("Jump"));
  in.end_frame();

  /* Touch: joystick + botão + swipe, ao mesmo tempo (multitouch). */
  in.add_virtual_joystick("MoveRight", "MoveForward", 100, 600, 80);
  in.add_virtual_button("Jump", 1100, 600, 60);
  in.set_swipe_action(SwipeDir::Up, "Dash");
  in.touch_down(1, 100, 600, 0.0f);
  in.touch_move(1, 180, 600);
  in.touch_down(2, 1100, 600, 0.0f);
  in.touch_down(3, 600, 400, 0.0f);
  in.touch_move(3, 600, 250);
  CHECK(in.touch_count() == 3);
  in.begin_frame();
  CHECK(near(in.value("MoveRight"), 1.0f) && in.down("Jump"));
  in.end_frame();
  in.touch_up(3, 0.2f);
  in.begin_frame();
  CHECK(in.pressed("Dash"));
  in.end_frame();
  in.begin_frame();
  CHECK(!in.down("Dash")); /* swipe é pulso de 1 quadro */
  in.end_frame();
  in.touch_up(1, 1.0f); in.touch_up(2, 1.0f);
  in.begin_frame();
  CHECK(!in.down("Jump") && near(in.value("MoveRight"), 0.0f));
  in.end_frame();

  /* Reconfiguração e persistência. */
  CHECK(in.begin_rebind("Jump"));
  in.set_key('J', true);
  in.set_key('J', false);
  CHECK(!in.rebinding() && in.bindings("Jump")->size() == 1 && in.bindings("Jump")->at(0).code == 'J');
  const std::string saved = in.serialize();
  InputManager in2;
  CHECK(in2.deserialize(saved) && in2.bindings("Jump")->at(0).code == 'J');
  CHECK(!in2.deserialize("bind X 0 1 1 0\n")); /* ação inexistente */
}

static void test_audio()
{
  CHECK(near(distance_gain(Rolloff::Linear, 5, 1, 11), 0.6f));
  CHECK(near(distance_gain(Rolloff::Inverse, 100, 1, 30), 0.0f));
  AudioSystem au;
  au.set_max_voices(2);
  SoundDesc s;
  s.name = "passo";
  s.spatial = true;
  s.duration = 1.0f;
  SoundDesc m;
  m.name = "musica";
  m.group = "music";
  m.loop = true;
  m.stream = true;
  m.priority = 90;
  SoundDesc u;
  u.name = "clique";
  u.group = "ui";
  u.priority = 10;
  CHECK(au.register_sound(s) && au.register_sound(m) && au.register_sound(u));
  SoundDesc bad;
  bad.name = "x";
  bad.group = "naoexiste";
  CHECK(!au.register_sound(bad));
  Listener l;
  au.set_listener(l); /* olhando +Y, up +Z → direita = +X */
  Vec3 right{5, 0, 0};
  int v1 = au.play("passo", &right);
  float g, p;
  CHECK(v1 && au.voice_state(v1, g, p) && p > 0.9f && g < 1.0f && g > 0.0f);
  int mus = au.play("musica");
  CHECK(mus);
  CHECK(au.play("clique") == 0 && au.rejected_count == 1); /* prioridade baixa não rouba */
  SoundDesc hi = s;
  hi.name = "alerta";
  hi.priority = 80;
  au.register_sound(hi);
  CHECK(au.play("alerta") != 0 && au.stolen_count == 1 && !au.is_playing(v1)); /* rouba a de menor prioridade */
  au.set_group_mute("music", true);
  au.update(0.016f);
  CHECK(au.voice_state(mus, g, p) && near(g, 0.0f));
  au.set_group_mute("music", false);
  au.set_group_volume("master", 0.5f);
  au.update(0.016f);
  CHECK(au.voice_state(mus, g, p) && near(g, 0.5f));
  au.update(5.0f);
  CHECK(au.voice_count() == 1); /* só a música em loop sobrou */
  au.bind_event("porta", "alerta");
  CHECK(au.on_event("porta") != 0 && au.on_event("nada") == 0);
}

static void test_runtime_integrado()
{
  Runtime rt;
  std::string w;
  CHECK(!rt.start(&w) && !w.empty());  /* sem Game Camera: não inicia */
  rt.cameras.add_camera("Jogo", cam(0));
  rt.cameras.add_camera("Cinema", cam(50, 40));
  rt.cameras.set_game_camera("Jogo");
  CHECK(rt.start());

  SceneDesc a, b;
  a.name = "Vila";
  b.name = "Caverna";
  b.small_area = true;
  b.spawns = {{"entrada", {7, 7, 0}, 0.0f}};
  b.default_spawn = "entrada";
  rt.scenes.register_scene(a);
  rt.scenes.register_scene(b);
  rt.scenes.load_initial("Vila");
  SpawnPoint got;
  rt.on_spawn = [&](const SpawnPoint &sp) { got = sp; };

  CutsceneDesc cs;
  cs.name = "intro";
  cs.duration = 2.0f;
  CutsceneKey k1;
  k1.time = 0.0f; k1.action = CutsceneAction::CameraCut; k1.target = "Cinema";
  CutsceneKey k2;
  k2.time = 1.0f; k2.action = CutsceneAction::Event; k2.target = "intro:meio";
  cs.keys = {k2, k1};
  rt.cutscenes.define(cs);
  SoundDesc snd;
  snd.name = "portal";
  rt.audio.register_sound(snd);

  TriggerDesc tr;
  tr.id = "porta";
  tr.scene = "Vila";
  tr.filter_tag = "player";
  tr.target_scene = "Caverna";
  tr.cutscene = "intro";
  tr.sound = "portal";
  tr.event_name = "porta:aberta";
  rt.triggers.add(tr);

  int ev = 0, meio = 0;
  rt.subscribe("porta:aberta", [&](const std::string &, const Vec3 *) { ev++; });
  rt.subscribe("intro:meio", [&](const std::string &, const Vec3 *) { meio++; });
  bool ctrl_off = false;
  rt.on_player_control = [&](bool on) { ctrl_off |= !on; };

  std::vector<Actor> pl{{"p", "player", {0, 0, 0}}};
  rt.tick(0.016f, pl, Listener());
  CHECK(ev == 1 && rt.audio.voice_count() == 1);
  CHECK(rt.scenes.current_scene() == "Caverna" && got.name == "entrada");
  CHECK(rt.cutscenes.playing() && !rt.player_control() && ctrl_off);
  CHECK(rt.cameras.game_camera_name() == "Cinema");
  rt.tick(1.2f, pl, Listener());
  CHECK(meio == 1);
  rt.tick(1.2f, pl, Listener());
  CHECK(!rt.cutscenes.playing() && rt.player_control() && rt.cameras.game_camera_name() == "Jogo");

  /* pausa por ação; cutscene pula por ação */
  rt.input.bind(Runtime::kActionPause, {Device::Key, 27});
  rt.input.set_key(27, true);
  rt.tick(0.016f, pl, Listener());
  CHECK(rt.state() == RuntimeState::Paused);
  rt.input.set_key(27, false);
  rt.tick(0.016f, pl, Listener());
  rt.input.set_key(27, true);
  rt.tick(0.016f, pl, Listener());
  CHECK(rt.state() == RuntimeState::Running);
  rt.input.set_key(27, false);

  rt.cutscenes.define({"longa", 10.0f, true, true, "", {}});
  rt.cutscenes.start("longa");
  rt.cutscenes.pause();
  rt.cutscenes.update(20.0f);
  CHECK(rt.cutscenes.playing()); /* pausada não avança */
  CHECK(rt.cutscenes.skip() && rt.player_control());
}

int main()
{
  test_camera();
  test_triggers();
  test_scenes();
  test_input();
  test_audio();
  test_runtime_integrado();
  std::printf("%d verificações, %d falhas\n", g_n, g_fail);
  return g_fail ? 1 : 0;
}
