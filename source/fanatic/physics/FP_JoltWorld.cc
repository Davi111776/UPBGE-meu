/* SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * Backend Jolt Physics (MIT). Compilado só com FANATIC_PHYSICS_JOLT.
 * Camadas/máscaras: cada combinação (layer, mask, estático?) vira um
 * `ObjectLayer` do Jolt por meio de uma tabela; o filtro consulta a tabela.
 */

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <mutex>
#include <unordered_map>

#include "FP_Backends.h"

namespace fanatic::physics {
namespace {

std::once_flag g_init_flag;
void ensure_jolt_init()
{
  std::call_once(g_init_flag, [] {
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
  });
}

struct LayerEntry {
  uint32_t layer, mask;
  bool is_static;
};

struct LayerTable {
  std::vector<LayerEntry> entries;
  JPH::ObjectLayer get_or_add(uint32_t layer, uint32_t mask, bool is_static)
  {
    for (size_t i = 0; i < entries.size(); i++) {
      const LayerEntry &e = entries[i];
      if (e.layer == layer && e.mask == mask && e.is_static == is_static) {
        return static_cast<JPH::ObjectLayer>(i);
      }
    }
    entries.push_back({layer, mask, is_static});
    return static_cast<JPH::ObjectLayer>(entries.size() - 1);
  }
};

class BPLayers final : public JPH::BroadPhaseLayerInterface {
 public:
  explicit BPLayers(const LayerTable *t) : table_(t) {}
  JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
  JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override
  {
    return JPH::BroadPhaseLayer(table_->entries[l].is_static ? 0 : 1);
  }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
  const char *GetBroadPhaseLayerName(JPH::BroadPhaseLayer l) const override
  {
    return l == JPH::BroadPhaseLayer(0) ? "STATIC" : "MOVING";
  }
#endif
 private:
  const LayerTable *table_;
};

class ObjVsBP final : public JPH::ObjectVsBroadPhaseLayerFilter {
 public:
  explicit ObjVsBP(const LayerTable *t) : table_(t) {}
  bool ShouldCollide(JPH::ObjectLayer l1, JPH::BroadPhaseLayer l2) const override
  {
    return table_->entries[l1].is_static ? (l2 == JPH::BroadPhaseLayer(1)) : true;
  }
 private:
  const LayerTable *table_;
};

class ObjPair final : public JPH::ObjectLayerPairFilter {
 public:
  explicit ObjPair(const LayerTable *t) : table_(t) {}
  bool ShouldCollide(JPH::ObjectLayer l1, JPH::ObjectLayer l2) const override
  {
    const LayerEntry &a = table_->entries[l1], &b = table_->entries[l2];
    if (a.is_static && b.is_static) {
      return false;
    }
    return (a.layer & b.mask) != 0 && (b.layer & a.mask) != 0;
  }
 private:
  const LayerTable *table_;
};

class RayMaskFilter final : public JPH::ObjectLayerFilter {
 public:
  RayMaskFilter(const LayerTable *t, uint32_t mask) : table_(t), mask_(mask) {}
  bool ShouldCollide(JPH::ObjectLayer l) const override
  {
    return (table_->entries[l].layer & mask_) != 0;
  }
 private:
  const LayerTable *table_;
  uint32_t mask_;
};

inline JPH::Vec3 J(Vec3 v) { return JPH::Vec3(v.x, v.y, v.z); }
inline JPH::Quat J(Quat q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
inline Vec3 F(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quat F(JPH::Quat q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

class Listener final : public JPH::ContactListener {
 public:
  void OnContactAdded(const JPH::Body &b1, const JPH::Body &b2, const JPH::ContactManifold &m,
                      JPH::ContactSettings &) override
  {
    ContactEvent e;
    e.kind = ContactEvent::Kind::Begin;
    e.a = static_cast<BodyId>(b1.GetUserData());
    e.b = static_cast<BodyId>(b2.GetUserData());
    e.point = F(JPH::Vec3(m.GetWorldSpaceContactPointOn1(0)));
    e.normal = F(m.mWorldSpaceNormal);
    std::lock_guard<std::mutex> lock(mutex);
    events.push_back(e);
  }
  void OnContactRemoved(const JPH::SubShapeIDPair &p) override
  {
    ContactEvent e;
    e.kind = ContactEvent::Kind::End;
    std::lock_guard<std::mutex> lock(mutex);
    auto i1 = ids.find(p.GetBody1ID().GetIndexAndSequenceNumber());
    auto i2 = ids.find(p.GetBody2ID().GetIndexAndSequenceNumber());
    if (i1 == ids.end() || i2 == ids.end()) {
      return; /* corpo já destruído */
    }
    e.a = i1->second;
    e.b = i2->second;
    events.push_back(e);
  }
  std::mutex mutex;
  std::vector<ContactEvent> events;
  std::unordered_map<JPH::uint32, BodyId> ids;
};

class JoltWorld final : public PhysicsWorldBase {
 public:
  explicit JoltWorld(const WorldConfig &cfg)
      : PhysicsWorldBase(cfg),
        bp_(&table_),
        ovb_(&table_),
        pair_(&table_),
        temp_(16 * 1024 * 1024)
  {
    if (cfg.threads > 0) {
      pool_ = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers,
                                                         cfg.threads);
    }
    else {
      single_ = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
    }
    sys_.Init(static_cast<JPH::uint>(cfg.max_bodies), 0, 65536, 10240, bp_, ovb_, pair_);
    JPH::PhysicsSettings s = sys_.GetPhysicsSettings();
    s.mTimeBeforeSleep = cfg.sleep_time;
    s.mPointVelocitySleepThreshold = cfg.sleep_velocity;
    s.mNumVelocitySteps = static_cast<JPH::uint>(cfg.velocity_iterations);
    sys_.SetPhysicsSettings(s);
    sys_.SetGravity(J(cfg.gravity));
    sys_.SetContactListener(&listener_);
  }

  ~JoltWorld() override
  {
    for (auto &kv : joints_) {
      sys_.RemoveConstraint(kv.second);
      kv.second->Release();
    }
    joints_.clear();
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    for (auto &kv : bodies_) {
      bi.RemoveBody(kv.second);
      bi.DestroyBody(kv.second);
    }
  }

  const char *backend_name() const override { return "jolt"; }
  std::string backend_version() const override
  {
    return std::to_string(JPH_VERSION_MAJOR) + "." + std::to_string(JPH_VERSION_MINOR) + "." +
           std::to_string(JPH_VERSION_PATCH);
  }

  bool raycast(Vec3 from, Vec3 to, uint32_t mask, RayHit &out) const override
  {
    out = {};
    const Vec3 d = to - from;
    const float len = length(d);
    if (len < 1e-9f) {
      return false;
    }
    JPH::RRayCast ray(J(from), J(d));
    JPH::RayCastResult hit;
    RayMaskFilter filter(&table_, mask);
    if (!sys_.GetNarrowPhaseQuery().CastRay(ray, hit, JPH::BroadPhaseLayerFilter(), filter)) {
      return false;
    }
    const JPH::RVec3 p = ray.GetPointOnRay(hit.mFraction);
    out.hit = true;
    out.distance = hit.mFraction * len;
    out.point = F(JPH::Vec3(p));
    {
      JPH::BodyLockRead lock(sys_.GetBodyLockInterface(), hit.mBodyID);
      if (lock.Succeeded()) {
        const JPH::Body &b = lock.GetBody();
        out.normal = F(b.GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, p));
        out.body = static_cast<BodyId>(b.GetUserData());
      }
    }
    return true;
  }

 protected:
  bool do_create_body(BodyId id, const BodyDesc &d) override
  {
    JPH::ShapeSettings::ShapeResult res;
    switch (d.shape.type) {
      case ShapeType::Box: {
        const float m = std::min({d.shape.half_extents.x, d.shape.half_extents.y, d.shape.half_extents.z});
        if (!(m > 0.0f)) return false;
        res = JPH::BoxShapeSettings(J(d.shape.half_extents), std::min(0.05f, m * 0.99f)).Create();
        break;
      }
      case ShapeType::Sphere:
        if (!(d.shape.radius > 0.0f)) return false;
        res = JPH::SphereShapeSettings(d.shape.radius).Create();
        break;
      case ShapeType::Capsule:
        if (!(d.shape.radius > 0.0f) || !(d.shape.half_height > 0.0f)) return false;
        res = JPH::CapsuleShapeSettings(d.shape.half_height, d.shape.radius).Create();
        break;
    }
    if (res.HasError()) {
      return false;
    }
    const bool is_static = d.type == BodyType::Static;
    const JPH::EMotionType mt = is_static ? JPH::EMotionType::Static :
                                d.type == BodyType::Kinematic ? JPH::EMotionType::Kinematic :
                                                                JPH::EMotionType::Dynamic;
    JPH::BodyCreationSettings s(res.Get(), JPH::RVec3(d.position.x, d.position.y, d.position.z),
                                J(d.rotation), mt, table_.get_or_add(d.layer, d.mask, is_static));
    s.mFriction = d.friction;
    s.mRestitution = d.restitution;
    s.mLinearDamping = d.linear_damping;
    s.mAngularDamping = d.angular_damping;
    s.mGravityFactor = d.gravity_scale;
    s.mAllowSleeping = d.allow_sleep;
    if (d.type == BodyType::Dynamic) {
      s.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
      s.mMassPropertiesOverride.mMass = d.mass;
      if (d.lock_rotation) {
        s.mAllowedDOFs = JPH::EAllowedDOFs::TranslationX | JPH::EAllowedDOFs::TranslationY |
                         JPH::EAllowedDOFs::TranslationZ;
      }
    }
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    JPH::Body *body = bi.CreateBody(s);
    if (!body) {
      return false;
    }
    body->SetUserData(id);
    bi.AddBody(body->GetID(), is_static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    bodies_[id] = body->GetID();
    std::lock_guard<std::mutex> lock(listener_.mutex);
    listener_.ids[body->GetID().GetIndexAndSequenceNumber()] = id;
    return true;
  }

  void do_destroy_body(BodyId id) override
  {
    auto it = bodies_.find(id);
    if (it == bodies_.end()) return;
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    bi.RemoveBody(it->second);
    bi.DestroyBody(it->second);
    {
      std::lock_guard<std::mutex> lock(listener_.mutex);
      listener_.ids.erase(it->second.GetIndexAndSequenceNumber());
    }
    bodies_.erase(it);
  }

  void do_get_state(BodyId id, BodyState &out) const override
  {
    const JPH::BodyInterface &bi = sys_.GetBodyInterface();
    const JPH::BodyID jid = bodies_.at(id);
    JPH::RVec3 p;
    JPH::Quat q;
    bi.GetPositionAndRotation(jid, p, q);
    out.position = F(JPH::Vec3(p));
    out.rotation = F(q);
    out.linear_velocity = F(bi.GetLinearVelocity(jid));
    out.angular_velocity = F(bi.GetAngularVelocity(jid));
    out.active = bi.IsActive(jid);
  }

  void do_set_transform(BodyId id, Vec3 p, Quat r) override
  {
    sys_.GetBodyInterface().SetPositionAndRotation(bodies_.at(id), JPH::RVec3(p.x, p.y, p.z), J(r),
                                                   JPH::EActivation::Activate);
  }
  void do_move_kinematic(BodyId id, Vec3 p, Quat r, float dt) override
  {
    sys_.GetBodyInterface().MoveKinematic(bodies_.at(id), JPH::RVec3(p.x, p.y, p.z), J(r), dt);
  }
  void do_set_linear_velocity(BodyId id, Vec3 v) override
  {
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    bi.SetLinearVelocity(bodies_.at(id), J(v));
    if (v.x != 0 || v.y != 0 || v.z != 0) bi.ActivateBody(bodies_.at(id));
  }
  void do_set_angular_velocity(BodyId id, Vec3 w) override
  {
    sys_.GetBodyInterface().SetAngularVelocity(bodies_.at(id), J(w));
  }
  void do_set_active(BodyId id, bool active) override
  {
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    if (active) bi.ActivateBody(bodies_.at(id)); else bi.DeactivateBody(bodies_.at(id));
  }
  void do_apply_force(BodyId id, Vec3 f, bool at_point, Vec3 pt) override
  {
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    if (at_point) bi.AddForce(bodies_.at(id), J(f), JPH::RVec3(pt.x, pt.y, pt.z));
    else bi.AddForce(bodies_.at(id), J(f));
  }
  void do_apply_impulse(BodyId id, Vec3 i) override
  {
    sys_.GetBodyInterface().AddImpulse(bodies_.at(id), J(i));
  }

  bool do_create_joint(JointId jid, BodyId a, BodyId b, Vec3 anchor, bool hinge, Vec3 axis,
                       float min_rad, float max_rad) override
  {
    const JPH::BodyID ja = bodies_.at(a);
    const JPH::BodyID jb = b == kNoBody ? JPH::BodyID() : bodies_.at(b);
    JPH::BodyInterface &bi = sys_.GetBodyInterface();
    JPH::TwoBodyConstraint *c = nullptr;
    const JPH::RVec3 pt(anchor.x, anchor.y, anchor.z);
    if (!hinge) {
      JPH::PointConstraintSettings s;
      s.mSpace = JPH::EConstraintSpace::WorldSpace;
      s.mPoint1 = s.mPoint2 = pt;
      c = bi.CreateConstraint(&s, ja, jb);
    }
    else {
      JPH::HingeConstraintSettings s;
      s.mSpace = JPH::EConstraintSpace::WorldSpace;
      s.mPoint1 = s.mPoint2 = pt;
      s.mHingeAxis1 = s.mHingeAxis2 = J(axis);
      s.mNormalAxis1 = s.mNormalAxis2 = J(axis).GetNormalizedPerpendicular();
      s.mLimitsMin = min_rad;
      s.mLimitsMax = max_rad;
      c = bi.CreateConstraint(&s, ja, jb);
    }
    if (!c) return false;
    c->AddRef();
    sys_.AddConstraint(c);
    joints_[jid] = c;
    return true;
  }
  void do_destroy_joint(JointId jid) override
  {
    auto it = joints_.find(jid);
    if (it == joints_.end()) return;
    sys_.RemoveConstraint(it->second);
    it->second->Release();
    joints_.erase(it);
  }

  void do_simulate(float dt) override
  {
    JPH::JobSystem *js = pool_ ? static_cast<JPH::JobSystem *>(pool_.get()) :
                                 static_cast<JPH::JobSystem *>(single_.get());
    sys_.Update(dt, 1, &temp_, js);
  }
  void do_collect_events(std::vector<ContactEvent> &out) override
  {
    std::lock_guard<std::mutex> lock(listener_.mutex);
    out.insert(out.end(), listener_.events.begin(), listener_.events.end());
    listener_.events.clear();
  }

 private:
  /* Deve ser o PRIMEIRO membro: o alocador do Jolt precisa existir antes do TempAllocator. */
  struct InitGuard {
    InitGuard() { ensure_jolt_init(); }
  } init_guard_;
  LayerTable table_;
  BPLayers bp_;
  ObjVsBP ovb_;
  ObjPair pair_;
  JPH::TempAllocatorImpl temp_;
  std::unique_ptr<JPH::JobSystemThreadPool> pool_;
  std::unique_ptr<JPH::JobSystemSingleThreaded> single_;
  JPH::PhysicsSystem sys_;
  Listener listener_;
  std::unordered_map<BodyId, JPH::BodyID> bodies_;
  std::unordered_map<JointId, JPH::TwoBodyConstraint *> joints_;
};

}  // namespace

std::unique_ptr<IPhysicsWorld> make_jolt_world(const WorldConfig &cfg)
{
  return std::make_unique<JoltWorld>(cfg);
}

}  // namespace fanatic::physics
