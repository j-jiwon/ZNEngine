#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include "ZNFramework/Math/ZNQuaternion.h"
#include <string>
#include <vector>

// ZNSim: the simulated world. No OS, window or graphics API in here, so it runs headless.
// Units are SI: metres, seconds, kilograms.
namespace ZNSim
{
	using ZNFramework::ZNQuaternion;
	using ZNFramework::ZNVector3;

	struct Shape
	{
		enum class Type { Sphere, Box };

		Type      type = Type::Sphere;
		float     radius = 0.5f;                                     // Sphere
		ZNVector3 halfExtents = ZNVector3(0.5f, 0.5f, 0.5f);         // Box
	};

	struct Pose
	{
		ZNVector3    position;
		ZNQuaternion rotation;
	};

	// How an object starts out. `look` is only a name: whoever draws the world decides what it means.
	struct ObjectDesc
	{
		std::string name;
		Shape       shape;
		bool        moves = false;
		Pose        pose;
		ZNVector3   velocity;
		float       density  = 1000.0f;   // kg/m3, water is 1000
		float       bounce   = 0.3f;      // 0 stops dead, 1 loses nothing. The livelier of two objects counts
		float       friction = 0.5f;      // 0 is ice. Two objects combine as sqrt(a * b)
		std::string look;
	};

	struct Environment
	{
		ZNVector3 gravity = ZNVector3(0.0f, -9.81f, 0.0f);
	};

	// The initial placement: what a world file describes.
	struct WorldDesc
	{
		Environment             environment;
		std::vector<ObjectDesc> objects;
	};

	struct Object
	{
		std::string name;
		Shape       shape;
		bool        moves = false;
		Pose        pose;
		Pose        previousPose;   // one step earlier, for drawing between steps
		ZNVector3   velocity;
		ZNVector3   spin;           // rad/s around each axis, right-hand rule
		float       density  = 1000.0f;
		float       bounce   = 0.3f;
		float       friction = 0.5f;
		std::string look;
	};

	// The current state. Built from a WorldDesc and changed only by rules, one step at a time.
	class World
	{
	public:
		World() = default;
		explicit World(const WorldDesc& desc);

		Environment&       GetEnvironment()       { return environment; }
		const Environment& GetEnvironment() const { return environment; }

		std::vector<Object>&       GetObjects()       { return objects; }
		const std::vector<Object>& GetObjects() const { return objects; }

		// Null when there is no object with that name.
		Object*       Find(const std::string& name);
		const Object* Find(const std::string& name) const;

	private:
		Environment         environment;
		std::vector<Object> objects;
	};
}
