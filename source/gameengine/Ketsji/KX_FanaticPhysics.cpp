/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "KX_FanaticPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "EXP_Value.h"
#include "FP_Backends.h"
#include "KX_GameObject.h"
#include "KX_Globals.h"
#include "KX_Scene.h"

namespace fp = fanatic::physics;

/* O Fanatic usa Y para cima; o Blender, Z. */
static fp::Vec3 to_fp(const MT_Vector3 &v)
{
  return {float(v.x()), float(v.z()), float(-v.y())};
}

static MT_Vector3 to_bl(fp::Vec3 v)
{
  return MT_Vector3(v.x, -v.z, v.y);
}

static float number(KX_GameObject *o, const char *name, float def)
{
  EXP_Value *p = o->GetProperty(name);
  return p ? float(p->GetNumber()) : def;
}

static MT_Vector3 half_size(KX_GameObject *o)
{
  const MT_Vector3 s = o->NodeGetWorldScaling();
  return MT_Vector3(std::fabs(s.x()), std::fabs(s.y()), std::fabs(s.z()));
}

static fp::Quat rotation_of(KX_GameObject *o)
{
  const MT_Quaternion q = o->NodeGetWorldOrientation().getRotation();
  return {float(q.x()), float(q.z()), float(-q.y()), float(q.w())};
}

void KX_FanaticPhysics::add_body(KX_GameObject *o, bool dynamic)
{
  fp::BodyDesc d;
  d.type = dynamic ? fp::BodyType::Dynamic : fp::BodyType::Kinematic;
  const MT_Vector3 h = half_size(o);
  d.shape.type = fp::ShapeType::Box;
  d.shape.half_extents = {float(h.x()), float(h.z()), float(h.y())};
  if (o->GetProperty("Radius")) {
    d.shape.type = fp::ShapeType::Sphere;
    d.shape.radius = number(o, "Radius", 1.0f);
  }
  d.position = to_fp(o->NodeGetWorldPosition());
  d.rotation = rotation_of(o);
  d.mass = number(o, "Mass", 1.0f);
  d.friction = number(o, "Friction", 0.5f);
  d.restitution = number(o, "Bounce", 0.0f);
  const fp::BodyId id = world_->create_body(d);
  if (id == fp::kNoBody) {
    std::printf("[Fanatic] corpo ignorado (tamanho zero?): %s\n", o->GetName().c_str());
    return;
  }
  if (o->GetPhysicsController()) {
    std::printf("[Fanatic] %s: use Physics Type = No Collision\n", o->GetName().c_str());
  }
  (dynamic ? bodies_ : solids_).push_back({o, id});
}

void KX_FanaticPhysics::build(KX_Scene *scene)
{
  world_.reset();
  bodies_.clear();
  solids_.clear();
  ropes_.clear();
  waters_.clear();
  wind_ = fp::WindField();
  has_wind_ = false;
  time_ = 0.0f;

  bool used = false;
  for (KX_GameObject *o : scene->GetObjectList()) {
    used |= o->GetProperty("FanaticBody") || o->GetProperty("Rope");
  }
  if (!used) {
    return;
  }
#ifdef FANATIC_PHYSICS_BULLET
  world_ = fp::make_bullet_world(fp::WorldConfig());
#else
  std::printf("[Fanatic] compilado sem Bullet: fisica desligada\n");
  return;
#endif

  for (KX_GameObject *o : scene->GetObjectList()) {
    if (o->GetProperty("FanaticBody")) {
      add_body(o, true);
    }
    else if (o->GetProperty("FanaticSolid")) {
      add_body(o, false);
    }
    if (o->GetProperty("Water")) {
      const MT_Vector3 p = o->NodeGetWorldPosition(), h = half_size(o);
      waters_.push_back({float(p.x()), float(p.y()), float(h.x()), float(h.y()),
                         float(p.z() + h.z()), number(o, "Density", 1000.0f)});
    }
    if (o->GetProperty("Wind")) { /* sopra no eixo X local do objeto */
      fp::WindDesc wind;
      wind.direction = to_fp(o->NodeGetWorldOrientation() * MT_Vector3(1.0f, 0.0f, 0.0f));
      wind.speed = number(o, "Wind", 5.0f);
      wind.gust_amplitude = number(o, "Gust", 0.0f);
      wind_.set_desc(wind);
      has_wind_ = true;
    }
  }

  /* Cordas depois dos corpos, para poder pendurá-los. */
  for (KX_GameObject *o : scene->GetObjectList()) {
    EXP_Value *end_name = o->GetProperty("RopeEnd");
    if (!o->GetProperty("Rope")) {
      continue;
    }
    fp::RopeDesc d;
    d.start = to_fp(o->NodeGetWorldPosition());
    d.end = d.start + fp::Vec3{0.0f, -number(o, "Length", 3.0f), 0.0f};
    d.segments = std::clamp(int(number(o, "Segments", 12.0f)), 1, 100);
    d.total_mass = number(o, "Mass", 1.0f);
    KX_GameObject *end = nullptr;
    if (end_name) {
      for (KX_GameObject *other : scene->GetObjectList()) {
        if (other->GetName() == end_name->GetText()) {
          end = other;
        }
      }
      if (end) {
        d.end = to_fp(end->NodeGetWorldPosition());
      }
      else {
        std::printf("[Fanatic] RopeEnd nao encontrado: %s\n", end_name->GetText().c_str());
      }
    }
    d.pin_end = number(o, "PinEnd", 0.0f) != 0.0f;
    fp::Rope rope = fp::create_rope(*world_, d);
    if (!rope.valid()) {
      std::printf("[Fanatic] corda ignorada: %s\n", o->GetName().c_str());
      continue;
    }
    for (const Link &link : bodies_) {
      if (link.object == end) {
        world_->create_point_joint(rope.segments.back(), link.body, d.end);
      }
    }
    ropes_.push_back(rope);
  }

  world_->add_pre_step_callback([this](float dt) { apply_forces(dt); });
  std::printf("[Fanatic] fisica: %d corpos, %d solidos, %d cordas\n",
              int(bodies_.size()), int(solids_.size()), int(ropes_.size()));
}

void KX_FanaticPhysics::apply_forces(float dt)
{
  time_ += dt;
  auto blow = [&](fp::BodyId id, float area) {
    if (has_wind_) {
      /* 0,5 * densidade do ar (1,2) * área */
      fp::apply_wind_drag(*world_, id, wind_, time_, 0.6f * area, dt);
    }
  };
  for (const Link &link : bodies_) {
    const fp::BodyDesc *d = world_->body_desc(link.body);
    fp::BodyState state;
    if (!d || !world_->get_state(link.body, state)) {
      continue;
    }
    const bool sphere = d->shape.type == fp::ShapeType::Sphere;
    const fp::Vec3 h = d->shape.half_extents;
    const float reach = sphere ? d->shape.radius : fp::length(h);
    blow(link.body, sphere ? 3.14f * reach * reach : 4.0f * h.x * h.y);
    const MT_Vector3 p = to_bl(state.position);
    for (const Water &w : waters_) {
      if (std::fabs(p.x() - w.x) > w.half_x || std::fabs(p.y() - w.y) > w.half_y ||
          p.z() - reach > w.top) {
        continue;
      }
      fp::BuoyancyParams params;
      params.fluid_density = w.density;
      params.samples_per_axis = 4;
      const float top = w.top;
      fp::apply_buoyancy(*world_, link.body, [top](float, float) { return top; }, params, dt);
      break;
    }
  }
  for (const fp::Rope &rope : ropes_) {
    for (fp::BodyId id : rope.segments) {
      blow(id, 0.02f);
    }
  }
}

void KX_FanaticPhysics::update(KX_Scene *scene, float dt, bool running)
{
  if (!world_) {
    return;
  }
  /* Objetos podem ser apagados pelo jogo: solta o corpo antes de usar o ponteiro. */
  std::set<KX_GameObject *> alive;
  for (KX_GameObject *o : scene->GetObjectList()) {
    alive.insert(o);
  }
  for (std::vector<Link> *list : {&bodies_, &solids_}) {
    for (auto it = list->begin(); it != list->end();) {
      if (alive.count(it->object)) {
        ++it;
      }
      else {
        world_->destroy_body(it->body);
        it = list->erase(it);
      }
    }
  }

  if (running) {
    for (const Link &link : solids_) {
      world_->move_kinematic(link.body, to_fp(link.object->NodeGetWorldPosition()),
                             rotation_of(link.object), dt);
    }
    world_->step(dt);
    world_->take_events(); /* ainda sem uso: descarta para não acumular */
    for (const Link &link : bodies_) {
      fp::BodyState s;
      if (!world_->get_state(link.body, s)) {
        continue;
      }
      const MT_Quaternion q(s.rotation.x, -s.rotation.z, s.rotation.y, s.rotation.w);
      link.object->NodeSetWorldPosition(to_bl(s.position));
      link.object->NodeSetGlobalOrientation(MT_Matrix3x3(q));
      link.object->NodeUpdateGS(0.0);
    }
  }

  /* As cordas são desenhadas como linhas. */
  const MT_Vector4 color(0.9f, 0.75f, 0.4f, 1.0f);
  for (const fp::Rope &rope : ropes_) {
    fp::BodyState prev, cur;
    for (size_t i = 0; i < rope.segments.size(); i++) {
      if (world_->get_state(rope.segments[i], cur) && i > 0) {
        KX_RasterizerDrawDebugLine(to_bl(prev.position), to_bl(cur.position), color);
      }
      prev = cur;
    }
  }
}
