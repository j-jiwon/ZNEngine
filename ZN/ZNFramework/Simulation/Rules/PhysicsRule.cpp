#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include "PhysicsRule.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace ZNSim;

namespace
{
	constexpr JPH::ObjectLayer     kFixed = 0, kMoving = 1;
	constexpr JPH::BroadPhaseLayer kFixedTree(0), kMovingTree(1);
	constexpr JPH::uint            kLayerCount = 2;

	JPH::Vec3 ToJolt(const ZNVector3& v)    { return JPH::Vec3(v.x, v.y, v.z); }
	JPH::Quat ToJolt(const ZNQuaternion& q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
	ZNVector3    FromJolt(JPH::Vec3Arg v)   { return ZNVector3(v.GetX(), v.GetY(), v.GetZ()); }
	ZNQuaternion FromJolt(JPH::QuatArg q)   { return ZNQuaternion(q.GetX(), q.GetY(), q.GetZ(), q.GetW()); }

	bool SameVector(const ZNVector3& a, const ZNVector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
	bool SameRotation(const ZNQuaternion& a, const ZNQuaternion& b)
	{
		return a.x == b.x && a.y == b.y && a.z == b.z && a.w == b.w;
	}

#ifdef JPH_ENABLE_ASSERTS
	bool OnAssertFailed(const char* expression, const char* message, const char* file, JPH::uint line)
	{
		std::fprintf(stderr, "%s:%u: %s %s\n", file, line, expression, message ? message : "");
		return true;   // break into the debugger
	}
#endif

	// Process-wide setup. Never undone: a rule may still be alive while statics are destroyed.
	void InitJoltOnce()
	{
		static const bool done = [] {
			JPH::RegisterDefaultAllocator();
			JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = OnAssertFailed;)
			JPH::Factory::sInstance = new JPH::Factory();
			JPH::RegisterTypes();
			return true;
		}();
		(void)done;
	}

	JPH::Ref<JPH::Shape> MakeShape(const Object& object)
	{
		if (object.shape.type == Shape::Type::Mesh)
		{
			JPH::TriangleList triangles;
			const std::vector<ZNVector3>& corners = *object.shape.triangles;
			for (size_t i = 0; i + 2 < corners.size(); i += 3)
				triangles.push_back(JPH::Triangle(ToJolt(corners[i]), ToJolt(corners[i + 1]), ToJolt(corners[i + 2])));
			const JPH::ShapeSettings::ShapeResult result = JPH::MeshShapeSettings(triangles).Create();
			JPH_ASSERT(result.IsValid());
			return result.Get();
		}

		JPH::ConvexShape* shape;
		if (object.shape.type == Shape::Type::Sphere)
			shape = new JPH::SphereShape(object.shape.radius);
		else if (object.shape.type == Shape::Type::Capsule)
			shape = new JPH::CapsuleShape(object.shape.halfLength, object.shape.radius);
		else if (object.shape.type == Shape::Type::Cylinder)
			shape = new JPH::CylinderShape(object.shape.halfLength, object.shape.radius,
				(std::min)(0.02f, 0.1f * (std::min)(object.shape.halfLength, object.shape.radius)));
		else
		{
			// Jolt rounds box edges by this radius. Kept small, so thin boxes stay boxes.
			const JPH::Vec3 half = ToJolt(object.shape.halfExtents);
			shape = new JPH::BoxShape(half, (std::min)(0.02f, 0.1f * half.ReduceMin()));
		}
		shape->SetDensity(object.density);
		if (object.shape.type == Shape::Type::Capsule)   // Jolt's stand along y, ours lie along x
			return new JPH::RotatedTranslatedShape(JPH::Vec3::sZero(), JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 0.5f * JPH::JPH_PI), shape);
		return shape;
	}

	// Collects the contacts of one step. Jolt runs on this thread only, so nothing needs locking.
	class ContactRecorder : public JPH::ContactListener
	{
	public:
		const World*         world = nullptr;
		float                dt = 0.0f;
		std::vector<Contact> began;

		void BeginStep(const World& stepped, float stepSeconds)
		{
			world = &stepped;
			dt = stepSeconds;
			began.clear();
			before.swap(touching);
			touching.clear();
		}

		JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg, const JPH::CollideShapeResult&) override
		{
			return PassesThrough(a, b) || PassesThrough(b, a)
				? JPH::ValidateResult::RejectAllContactsForThisBodyPair : JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
		}
		void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override { Record(a, b, m); }
		void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override { Record(a, b, m); }

	private:
		std::set<std::pair<size_t, size_t>> touching, before;

		bool PassesThrough(const JPH::Body& gate, const JPH::Body& other) const
		{
			const std::optional<ZNVector3>& way = world->GetObjects()[gate.GetUserData()].oneWay;
			if (!way || !other.IsDynamic())
				return false;
			// Still behind it, or on the way out of it.
			const JPH::Vec3 direction = ToJolt(*way);
			return direction.Dot(other.GetPosition() - gate.GetPosition()) < 0.0f || direction.Dot(other.GetLinearVelocity()) > 0.0f;
		}

		void Record(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m)
		{
			const std::pair<size_t, size_t> pair(a.GetUserData(), b.GetUserData());
			const JPH::RVec3 point = m.GetWorldSpaceContactPointOn1(0);
			const float speed = (a.GetPointVelocity(point) - b.GetPointVelocity(point)).Dot(m.mWorldSpaceNormal);

			// Jolt also reports pairs that are only close. Count those that meet within this step,
			// and keep a pair until it is clearly apart, so that resting objects do not flicker.
			const bool touched = before.count(pair) != 0;
			if (touched ? m.mPenetrationDepth < -0.01f : m.mPenetrationDepth + speed * dt < -0.001f)
				return;
			if (touching.insert(pair).second && !touched)
				began.push_back({ pair.first, pair.second, FromJolt(point), FromJolt(m.mWorldSpaceNormal), (std::max)(0.0f, speed) });
		}
	};
}

struct PhysicsRule::Impl
{
	// What the body looked like when we last wrote it to the world.
	struct Link
	{
		JPH::BodyID  body;
		Pose         pose;
		ZNVector3    velocity;
		ZNVector3    spin;
	};

	// Single-threaded: the worlds are small, and nothing here depends on the machine's core count.
	JPH::JobSystemSingleThreaded              jobs{ JPH::cMaxPhysicsJobs };
	JPH::TempAllocatorImplWithMallocFallback  scratch{ 4 * 1024 * 1024 };
	JPH::BroadPhaseLayerInterfaceTable        trees{ kLayerCount, kLayerCount };
	JPH::ObjectLayerPairFilterTable           pairs{ kLayerCount };
	std::unique_ptr<JPH::ObjectVsBroadPhaseLayerFilterTable> pairsWithTrees;

	ContactRecorder                     contacts;
	std::unique_ptr<JPH::PhysicsSystem> system;   // recreated by Begin(), so every run starts alike
	std::vector<Link>                   links;    // same order as World::GetObjects()

	// People have no body: they are moved step by step instead, by looking for what is in the way.
	struct Walker
	{
		size_t                          object;
		JPH::Ref<JPH::CharacterVirtual> character;
		bool                            pushes = false;   // against something that can move: no step to climb
	};
	std::vector<Walker> walkers;
	// Making the shape of a mesh takes a while. The same triangles keep it from run to run.
	std::unordered_map<std::shared_ptr<const std::vector<ZNVector3>>, JPH::Ref<JPH::Shape>> meshes;

	Impl()
	{
		trees.MapObjectToBroadPhaseLayer(kFixed, kFixedTree);
		trees.MapObjectToBroadPhaseLayer(kMoving, kMovingTree);
		pairs.EnableCollision(kFixed, kMoving);
		pairs.EnableCollision(kMoving, kMoving);
		pairsWithTrees = std::make_unique<JPH::ObjectVsBroadPhaseLayerFilterTable>(trees, kLayerCount, pairs, kLayerCount);
	}

	void Create(const World& world)
	{
		const JPH::uint count = static_cast<JPH::uint>(world.GetObjects().size());
		// Fixed ones never meet each other. Room that is not needed costs time in every step, a lot of it in Debug.
		const JPH::uint moving = static_cast<JPH::uint>(std::count_if(world.GetObjects().begin(), world.GetObjects().end(),
			[](const Object& object) { return object.moves || object.carried; }));
		const JPH::uint maxPairs = (std::max)(1024u, (std::min)(count, moving * 64u) * 16u);

		links.clear();
		walkers.clear();   // before the system they are in
		contacts = {};
		system = std::make_unique<JPH::PhysicsSystem>();
		system->Init((std::max)(count, 1u), 0, maxPairs, maxPairs, trees, *pairsWithTrees, pairs);

		JPH::PhysicsSettings settings = system->GetPhysicsSettings();
		settings.mPenetrationSlop = 0.005f;           // default 2 cm: resting balls visibly sink in
		settings.mMinVelocityForRestitution = 0.2f;   // default 1 m/s: small bounces stop abruptly
		settings.mSpeculativeContactDistance = 0.002f; // default 2 cm: balls bounce off corners they only pass
		settings.mLinearCastThreshold = 0.25f;        // default 0.75: sweep sooner, now that contacts are found later
		system->SetPhysicsSettings(settings);
		system->SetContactListener(&contacts);

		for (const Object& object : world.GetObjects())
		{
			if (object.walk)
			{
				AddWalker(object, links.size());
				links.push_back({ JPH::BodyID(), object.pose, object.velocity, object.spin });
				continue;
			}
			JPH::Ref<JPH::Shape> shape;
			if (object.shape.type == Shape::Type::Mesh)
			{
				JPH::Ref<JPH::Shape>& known = meshes[object.shape.triangles];
				if (!known)
					known = MakeShape(object);
				shape = known;
			}
			else
				shape = MakeShape(object);
			JPH::BodyCreationSettings body(shape, ToJolt(object.pose.position), ToJolt(object.pose.rotation),
				object.moves ? JPH::EMotionType::Dynamic : object.carried ? JPH::EMotionType::Kinematic : JPH::EMotionType::Static,
				object.moves || object.carried ? kMoving : kFixed);
			body.mUserData = links.size();            // index into World::GetObjects()
			body.mFriction = object.friction;
			body.mRestitution = object.bounce;
			body.mIsSensor = !object.solid;
			// Drag comes from other rules, step by step. Not a constant hidden in here.
			body.mLinearDamping = 0.0f;
			body.mAngularDamping = 0.0f;
			body.mMaxAngularVelocity = 1000.0f;       // default 47 rad/s: too slow for a small fast ball
			// Sleeping objects would not notice that gravity changed.
			body.mAllowSleeping = false;
			// Sweep along the path, so that fast objects do not skip through thin ones.
			body.mMotionQuality = JPH::EMotionQuality::LinearCast;
			// Without this, slow balls stop at the seams between the triangles of a mesh.
			body.mEnhancedInternalEdgeRemoval = true;
			if (object.carried && object.shape.type == Shape::Type::Mesh)
			{
				// Jolt cannot tell the mass of a mesh, and does not need it for what nothing can push.
				body.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
				body.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(JPH::Vec3::sReplicate(1.0f), 1000.0f);
			}
			if (object.moves)
			{
				body.mLinearVelocity = ToJolt(object.velocity);
				body.mAngularVelocity = ToJolt(object.spin);
			}

			const JPH::BodyID id = system->GetBodyInterfaceNoLock().CreateAndAddBody(
				body, object.moves || object.carried ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
			links.push_back({ id, object.pose, object.velocity, object.spin });
		}
		system->OptimizeBroadPhase();
	}

	void AddWalker(const Object& object, size_t index)
	{
		const float radius = object.shape.radius, half = object.shape.halfLength;
		JPH::CharacterVirtualSettings settings;
		settings.mShape = new JPH::CapsuleShape(half - radius, radius);   // round below, so that it does not catch on edges
		settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), half - radius);   // stands on what is below it, not beside
		settings.mMass = 70.0f;
		settings.mMaxStrength = 250.0f;   // N, to push things
		settings.mEnhancedInternalEdgeRemoval = true;
		walkers.push_back({ index, new JPH::CharacterVirtual(&settings, ToJolt(object.pose.position), JPH::Quat::sIdentity(), system.get()) });
	}

	void MoveWalkers(World& world, float dt)
	{
		for (Walker& walker : walkers)
		{
			Object& object = world.GetObjects()[walker.object];
			Walk& walk = *object.walk;
			JPH::CharacterVirtual& character = *walker.character;
			const ZNVector3 before = object.pose.position;
			const JPH::DefaultBroadPhaseLayerFilter trees(*pairsWithTrees, kMoving);
			const JPH::DefaultObjectLayerFilter layers(pairs, kMoving);
			JPH::CharacterVirtual::ExtendedUpdateSettings settings;
			settings.mWalkStairsMinStepForward = 0.001f;   // default 2 cm: with steps this short, stairs would be faster than the floor
			settings.mWalkStairsStepUp = JPH::Vec3(0.0f, walker.pushes ? 0.0f : 0.35f, 0.0f);
			settings.mStickToFloorStepDown = JPH::Vec3(0.0f, walk.submerged > 0.6f ? 0.0f : -0.35f, 0.0f);
			character.SetPosition(ToJolt(before));
			character.SetLinearVelocity(ToJolt(walk.trying));
			character.ExtendedUpdate(dt, ToJolt(world.GetEnvironment().gravity), settings, trees, layers, {}, {}, scratch);

			object.pose.position = FromJolt(character.GetPosition());
			// On steep ground too: that is what the edge of a step is on the way up.
			walk.onGround = character.IsSupported();
			walk.groundVelocity = walk.onGround ? FromJolt(character.GetGroundVelocity()) : ZNVector3();
			walk.atWall = walker.pushes = false;
			for (const JPH::CharacterContact& contact : character.GetActiveContacts())
				if (contact.mHadCollision && !contact.mIsSensorB && std::fabs(contact.mContactNormal.GetY()) < 0.5f
					&& contact.mContactNormal.Dot(ToJolt(walk.wish)) < -0.3f)
				{
					walk.atWall = true;
					walker.pushes |= contact.mMotionTypeB == JPH::EMotionType::Dynamic;
				}
			// What was really covered, so that running into a wall or a ceiling ends there. A step up is no jump.
			const ZNVector3 covered = (object.pose.position - before) * (1.0f / dt);
			const float up = walk.trying.y;
			object.velocity = ZNVector3(covered.x, walk.onGround ? walk.groundVelocity.y
				: up > 0.0f ? std::clamp(covered.y, 0.0f, up) : std::clamp(covered.y, up, 0.0f), covered.z);
		}
	}

	// Pick up what others changed in the world since our last step.
	void ReadWorld(const World& world, float dt)
	{
		JPH::BodyInterface& bodies = system->GetBodyInterfaceNoLock();
		for (size_t i = 0; i < links.size(); ++i)
		{
			const Object& object = world.GetObjects()[i];
			Link& link = links[i];
			if (object.walk)
				continue;
			if (object.carried)
			{
				// Reach the new pose by moving through the step, so that it hits things at full speed.
				bodies.MoveKinematic(link.body, ToJolt(object.pose.position), ToJolt(object.pose.rotation), dt);
				continue;
			}
			if (!SameVector(object.pose.position, link.pose.position) || !SameRotation(object.pose.rotation, link.pose.rotation))
			{
				bodies.SetPositionAndRotation(link.body, ToJolt(object.pose.position), ToJolt(object.pose.rotation),
					JPH::EActivation::DontActivate);
				link.pose = object.pose;
			}
			if (object.moves && (!SameVector(object.velocity, link.velocity) || !SameVector(object.spin, link.spin)))
				bodies.SetLinearAndAngularVelocity(link.body, ToJolt(object.velocity), ToJolt(object.spin));
			if (object.moves)
			{
				bodies.AddForceAndTorque(link.body, ToJolt(object.force), ToJolt(object.torque), JPH::EActivation::DontActivate);
				JPH::MotionProperties* motion = system->GetBodyLockInterfaceNoLock().TryGetBody(link.body)->GetMotionProperties();
				motion->SetLinearDamping(object.drag);
				motion->SetAngularDamping(object.spinDrag);
			}
		}
	}

	void WriteWorld(World& world)
	{
		const JPH::BodyInterface& bodies = system->GetBodyInterfaceNoLock();
		for (size_t i = 0; i < links.size(); ++i)
		{
			Object& object = world.GetObjects()[i];
			if (!object.moves)
				continue;

			JPH::RVec3 position;
			JPH::Quat  rotation;
			JPH::Vec3  velocity, spin;
			bodies.GetPositionAndRotation(links[i].body, position, rotation);
			bodies.GetLinearAndAngularVelocity(links[i].body, velocity, spin);
			object.pose = { FromJolt(position), FromJolt(rotation) };
			object.velocity = FromJolt(velocity);
			object.spin = FromJolt(spin);
			object.force = object.torque = ZNVector3();
			object.drag = object.spinDrag = 0.0f;

			links[i].pose = object.pose;
			links[i].velocity = object.velocity;
			links[i].spin = object.spin;
		}
	}
};

PhysicsRule::PhysicsRule()
{
	InitJoltOnce();
	impl = std::make_unique<Impl>();
}

PhysicsRule::~PhysicsRule() = default;

void PhysicsRule::Begin(World& world)
{
	impl->Create(world);
}

void PhysicsRule::Step(World& world, float dt)
{
	impl->ReadWorld(world, dt);
	impl->contacts.BeginStep(world, dt);
	impl->system->SetGravity(ToJolt(world.GetEnvironment().gravity));
	[[maybe_unused]] const JPH::EPhysicsUpdateError error = impl->system->Update(dt, 1, &impl->scratch, &impl->jobs);
	JPH_ASSERT(error == JPH::EPhysicsUpdateError::None);
	impl->WriteWorld(world);
	impl->MoveWalkers(world, dt);
	world.SetContacts(impl->contacts.began);
}
