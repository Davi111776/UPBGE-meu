/* SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * Backend Bullet (o `extern/bullet2` do UPBGE, zlib). Compilado só com
 * FANATIC_PHYSICS_BULLET.
 *
 * Diferenças de comportamento tratadas aqui para igualar o Jolt:
 *  - Atrito combinado = sqrt(f1*f2) e restituição = max(r1,r2) (o padrão do Bullet
 *    é o produto), por meio de `gContactAddedCallback` (global do Bullet).
 *  - Limiar/tempo de sono: `gDeactivationTime` é GLOBAL no Bullet; o último mundo
 *    criado define o valor para todos.
 *  - Camadas/máscaras usam só 16 bits (limite do Bullet).
 */

#include <btBulletDynamicsCommon.h>

#include <algorithm>
#include <set>
#include <unordered_map>

#include "FP_Backends.h"

namespace fanatic::physics {
namespace {

bool combine_material(btManifoldPoint &cp, const btCollisionObjectWrapper *w0, int, int,
                      const btCollisionObjectWrapper *w1, int, int)
{
  const btCollisionObject *a = w0->getCollisionObject(), *b = w1->getCollisionObject();
  cp.m_combinedFriction = btSqrt(a->getFriction() * b->getFriction());
  cp.m_combinedRestitution = btMax(a->getRestitution(), b->getRestitution());
  return true;
}

inline btVector3 B(Vec3 v) { return btVector3(v.x, v.y, v.z); }
inline btQuaternion B(Quat q) { return btQuaternion(q.x, q.y, q.z, q.w); }
inline Vec3 F(const btVector3 &v) { return {float(v.x()), float(v.y()), float(v.z())}; }
inline Quat F(const btQuaternion &q)
{
  return {float(q.x()), float(q.y()), float(q.z()), float(q.w())};
}

struct Body {
  btRigidBody *rb = nullptr;
  btCollisionShape *shape = nullptr;
  btDefaultMotionState *ms = nullptr;
  BodyType type = BodyType::Dynamic;
};

class BulletWorld final : public PhysicsWorldBase {
 public:
  explicit BulletWorld(const WorldConfig &cfg) : PhysicsWorldBase(cfg)
  {
    conf_ = new btDefaultCollisionConfiguration();
    disp_ = new btCollisionDispatcher(conf_);
    bp_ = new btDbvtBroadphase();
    solver_ = new btSequentialImpulseConstraintSolver();
    world_ = new btDiscreteDynamicsWorld(disp_, bp_, solver_, conf_);
    world_->setGravity(B(cfg.gravity));
    world_->getSolverInfo().m_numIterations = cfg.velocity_iterations;
    /* ERP das juntas (o dos contatos é m_erp2): sem isso as juntas do Bullet esticam ~9%. */
    world_->getSolverInfo().m_erp = 0.8f;
    /* gDeactivationTime não é alterado: é global e pertence à física do UPBGE. */
    gContactAddedCallback = combine_material;
  }

  ~BulletWorld() override
  {
    for (auto &kv : joints_) {
      world_->removeConstraint(kv.second);
      delete kv.second;
    }
    for (auto &kv : bodies_) {
      world_->removeRigidBody(kv.second.rb);
      delete kv.second.rb;
      delete kv.second.ms;
      delete kv.second.shape;
    }
    delete world_;
    delete solver_;
    delete bp_;
    delete disp_;
    delete conf_;
  }

  const char *backend_name() const override { return "bullet"; }
  std::string backend_version() const override
  {
    return "bullet2 (UPBGE extern), BT_BULLET_VERSION " + std::to_string(btGetVersion());
  }

  bool raycast(Vec3 from, Vec3 to, uint32_t mask, RayHit &out) const override
  {
    out = {};
    btCollisionWorld::ClosestRayResultCallback cb(B(from), B(to));
    cb.m_collisionFilterGroup = 0xFFFF;
    cb.m_collisionFilterMask = static_cast<short>(mask & 0xFFFF);
    /* O callback só filtra pela máscara do raio contra o GRUPO do corpo. */
    world_->rayTest(B(from), B(to), cb);
    if (!cb.hasHit()) {
      return false;
    }
    out.hit = true;
    out.point = F(cb.m_hitPointWorld);
    out.normal = F(cb.m_hitNormalWorld);
    out.distance = length(to - from) * cb.m_closestHitFraction;
    const btRigidBody *rb = btRigidBody::upcast(cb.m_collisionObject);
    out.body = rb ? static_cast<BodyId>(rb->getUserIndex()) : kNoBody;
    return true;
  }

 protected:
  bool do_create_body(BodyId id, const BodyDesc &d) override
  {
    btCollisionShape *shape = nullptr;
    switch (d.shape.type) {
      case ShapeType::Box:
        if (!(std::min({d.shape.half_extents.x, d.shape.half_extents.y, d.shape.half_extents.z}) > 0))
          return false;
        shape = new btBoxShape(B(d.shape.half_extents));
        break;
      case ShapeType::Sphere:
        if (!(d.shape.radius > 0)) return false;
        shape = new btSphereShape(d.shape.radius);
        break;
      case ShapeType::Capsule:
        if (!(d.shape.radius > 0) || !(d.shape.half_height > 0)) return false;
        shape = new btCapsuleShape(d.shape.radius, d.shape.half_height * 2.0f);
        break;
    }
    const bool dyn = d.type == BodyType::Dynamic;
    btVector3 inertia(0, 0, 0);
    if (dyn) {
      shape->calculateLocalInertia(d.mass, inertia);
    }
    auto *ms = new btDefaultMotionState(btTransform(B(d.rotation), B(d.position)));
    btRigidBody::btRigidBodyConstructionInfo ci(dyn ? d.mass : 0.0f, ms, shape, inertia);
    ci.m_friction = d.friction;
    ci.m_restitution = d.restitution;
    ci.m_linearDamping = std::min(d.linear_damping, 1.0f);
    ci.m_angularDamping = std::min(d.angular_damping, 1.0f);
    auto *rb = new btRigidBody(ci);
    rb->setSleepingThresholds(config().sleep_velocity, config().sleep_velocity);
    rb->setUserIndex(static_cast<int>(id));
    int flags = rb->getCollisionFlags() | btCollisionObject::CF_CUSTOM_MATERIAL_CALLBACK;
    if (d.type == BodyType::Static) flags |= btCollisionObject::CF_STATIC_OBJECT;
    if (d.type == BodyType::Kinematic) {
      flags |= btCollisionObject::CF_KINEMATIC_OBJECT;
      rb->setActivationState(DISABLE_DEACTIVATION);
    }
    rb->setCollisionFlags(flags);
    if (d.lock_rotation) rb->setAngularFactor(btVector3(0, 0, 0));
    if (!d.allow_sleep) rb->setActivationState(DISABLE_DEACTIVATION);
    world_->addRigidBody(rb, static_cast<short>(d.layer & 0xFFFF), static_cast<short>(d.mask & 0xFFFF));
    if (dyn) rb->setGravity(B(config().gravity) * d.gravity_scale); /* depois do addRigidBody */
    bodies_[id] = {rb, shape, ms, d.type};
    return true;
  }

  void do_destroy_body(BodyId id) override
  {
    auto it = bodies_.find(id);
    if (it == bodies_.end()) return;
    for (auto p = prev_.begin(); p != prev_.end();) {
      if (p->first == id || p->second == id) {
        ContactEvent e;
        e.kind = ContactEvent::Kind::End;
        e.a = p->first;
        e.b = p->second;
        extra_.push_back(e);
        p = prev_.erase(p);
      }
      else {
        ++p;
      }
    }
    world_->removeRigidBody(it->second.rb);
    delete it->second.rb;
    delete it->second.ms;
    delete it->second.shape;
    bodies_.erase(it);
  }

  void do_get_state(BodyId id, BodyState &out) const override
  {
    const Body &b = bodies_.at(id);
    const btTransform &t = b.rb->getWorldTransform();
    out.position = F(t.getOrigin());
    out.rotation = F(t.getRotation());
    out.linear_velocity = F(b.rb->getLinearVelocity());
    out.angular_velocity = F(b.rb->getAngularVelocity());
    out.active = b.type != BodyType::Static && b.rb->isActive();
  }

  void do_set_transform(BodyId id, Vec3 p, Quat r) override
  {
    Body &b = bodies_.at(id);
    const btTransform t(B(r), B(p));
    b.rb->setWorldTransform(t);
    b.ms->setWorldTransform(t);
    if (b.rb->getBroadphaseHandle()) {
      bp_->getOverlappingPairCache()->cleanProxyFromPairs(b.rb->getBroadphaseHandle(), disp_);
    }
    world_->updateSingleAabb(b.rb);
    b.rb->activate(true);
  }
  void do_move_kinematic(BodyId id, Vec3 p, Quat r, float) override
  {
    bodies_.at(id).ms->setWorldTransform(btTransform(B(r), B(p)));
  }
  void do_set_linear_velocity(BodyId id, Vec3 v) override
  {
    Body &b = bodies_.at(id);
    b.rb->setLinearVelocity(B(v));
    if (v.x != 0 || v.y != 0 || v.z != 0) b.rb->activate(true);
  }
  void do_set_angular_velocity(BodyId id, Vec3 w) override
  {
    bodies_.at(id).rb->setAngularVelocity(B(w));
  }
  void do_set_active(BodyId id, bool active) override
  {
    Body &b = bodies_.at(id);
    if (b.type == BodyType::Static) return;
    if (active) b.rb->activate(true);
    else b.rb->setActivationState(ISLAND_SLEEPING);
  }
  void do_apply_force(BodyId id, Vec3 f, bool at_point, Vec3 pt) override
  {
    Body &b = bodies_.at(id);
    b.rb->activate(true);
    if (at_point) {
      b.rb->applyForce(B(f), B(pt) - b.rb->getCenterOfMassPosition());
    }
    else {
      b.rb->applyCentralForce(B(f));
    }
  }
  void do_apply_impulse(BodyId id, Vec3 i) override
  {
    Body &b = bodies_.at(id);
    b.rb->activate(true);
    b.rb->applyCentralImpulse(B(i));
  }

  bool do_create_joint(JointId jid, BodyId a, BodyId b, Vec3 anchor, bool hinge, Vec3 axis,
                       float min_rad, float max_rad) override
  {
    btRigidBody *ra = bodies_.at(a).rb;
    btRigidBody *rb = b == kNoBody ? nullptr : bodies_.at(b).rb;
    const btVector3 pw = B(anchor);
    const btVector3 pa = ra->getCenterOfMassTransform().inverse() * pw;
    btTypedConstraint *c = nullptr;
    if (!hinge) {
      c = rb ? new btPoint2PointConstraint(*ra, *rb, pa, rb->getCenterOfMassTransform().inverse() * pw) :
               new btPoint2PointConstraint(*ra, pa);
    }
    else {
      const btVector3 ax = B(axis);
      const btVector3 axa = ra->getCenterOfMassTransform().getBasis().inverse() * ax;
      btHingeConstraint *h;
      if (rb) {
        const btVector3 axb = rb->getCenterOfMassTransform().getBasis().inverse() * ax;
        h = new btHingeConstraint(*ra, *rb, pa, rb->getCenterOfMassTransform().inverse() * pw, axa, axb);
      }
      else {
        h = new btHingeConstraint(*ra, pa, axa);
      }
      h->setLimit(min_rad, max_rad);
      c = h;
    }
    world_->addConstraint(c, true /* sem colisão entre os corpos ligados, igual ao uso nos testes */);
    joints_[jid] = c;
    return true;
  }
  void do_destroy_joint(JointId jid) override
  {
    auto it = joints_.find(jid);
    if (it == joints_.end()) return;
    world_->removeConstraint(it->second);
    delete it->second;
    joints_.erase(it);
  }

  void do_simulate(float dt) override { world_->stepSimulation(dt, 0); }

  void do_collect_events(std::vector<ContactEvent> &out) override
  {
    out.insert(out.end(), extra_.begin(), extra_.end());
    extra_.clear();
    std::set<std::pair<BodyId, BodyId>> cur;
    std::vector<ContactEvent> begins;
    const int n = disp_->getNumManifolds();
    for (int i = 0; i < n; i++) {
      btPersistentManifold *m = disp_->getManifoldByIndexInternal(i);
      if (m->getNumContacts() == 0) continue;
      const btRigidBody *ra = btRigidBody::upcast(m->getBody0());
      const btRigidBody *rb = btRigidBody::upcast(m->getBody1());
      if (!ra || !rb) continue;
      BodyId ia = static_cast<BodyId>(ra->getUserIndex()), ib = static_cast<BodyId>(rb->getUserIndex());
      const bool swap = ia > ib;
      const auto key = swap ? std::make_pair(ib, ia) : std::make_pair(ia, ib);
      cur.insert(key);
      if (!prev_.count(key)) {
        ContactEvent e;
        e.kind = ContactEvent::Kind::Begin;
        e.a = ia;
        e.b = ib;
        const btManifoldPoint &p = m->getContactPoint(0);
        e.point = F(p.getPositionWorldOnA());
        e.normal = F(p.m_normalWorldOnB);
        begins.push_back(e);
      }
    }
    for (const auto &k : prev_) {
      if (!cur.count(k)) {
        ContactEvent e;
        e.kind = ContactEvent::Kind::End;
        e.a = k.first;
        e.b = k.second;
        out.push_back(e);
      }
    }
    out.insert(out.end(), begins.begin(), begins.end());
    prev_ = std::move(cur);
  }

 private:
  btDefaultCollisionConfiguration *conf_ = nullptr;
  btCollisionDispatcher *disp_ = nullptr;
  btDbvtBroadphase *bp_ = nullptr;
  btSequentialImpulseConstraintSolver *solver_ = nullptr;
  btDiscreteDynamicsWorld *world_ = nullptr;
  std::unordered_map<BodyId, Body> bodies_;
  std::unordered_map<JointId, btTypedConstraint *> joints_;
  std::set<std::pair<BodyId, BodyId>> prev_;
  std::vector<ContactEvent> extra_;
};

}  // namespace

std::unique_ptr<IPhysicsWorld> make_bullet_world(const WorldConfig &cfg)
{
  return std::make_unique<BulletWorld>(cfg);
}

}  // namespace fanatic::physics
