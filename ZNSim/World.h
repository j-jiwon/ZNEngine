#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include "ZNFramework/Math/ZNQuaternion.h"
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// ZNSim: the simulated world. No OS, window or graphics API in here, so it runs headless.
// Units are SI: metres, seconds, kilograms.
namespace ZNSim
{
	using ZNFramework::ZNQuaternion;
	using ZNFramework::ZNVector3;

	struct Shape
	{
		enum class Type { Sphere, Box, Capsule, Cylinder, Mesh };

		Type      type = Type::Sphere;
		float     radius = 0.5f;                                     // Sphere, Capsule, Cylinder
		float     halfLength = 0.5f;                                 // Capsule: along x, centre to the middle of an end
		                                                             // Cylinder: along y, half its height
		ZNVector3 halfExtents = ZNVector3(0.5f, 0.5f, 0.5f);         // Box
		std::shared_ptr<const std::vector<ZNVector3>> triangles;     // Mesh: three corners each, counterclockwise
		                                                             // from outside. Cannot be moved by physics.
		                                                             // Shared by all objects of the same shape
	};

	struct Pose
	{
		ZNVector3    position;
		ZNQuaternion rotation;
	};

	// Moves an object between its starting pose and a driven one while a control is on, whatever is in
	// the way: a flipper, a plunger, a door. See DriveRule.
	struct Drive
	{
		std::string control;
		ZNVector3   pivot;                                  // turn around this point...
		ZNVector3   axis = ZNVector3(0.0f, 1.0f, 0.0f);
		float       degrees = 0.0f;                         // ...by this much, right-hand rule
		ZNVector3   slide;                                  // and move by this much
		float       pressSeconds = 0.1f;                    // time to get all the way there
		float       releaseSeconds = 0.1f;                  // time back, from wherever it was: like a
		                                                    // spring, a longer pull returns faster
	};

	// Throws off whatever moving object touches it: a bumper, a slingshot, a spring. See KickRule.
	struct Kick
	{
		float     speed = 0.0f;         // leaves at least this fast
		ZNVector3 direction;            // zero: straight away from the surface that was hit
		float     minHitSpeed = 0.0f;   // softer touches do not set it off
		float     restSeconds = 0.0f;   // after a kick it is an ordinary object for this long
	};

	// Takes whatever moving object touches it somewhere else. See PortalRule.
	struct Portal
	{
		ZNVector3 to;                   // must not touch another portal
		ZNVector3 velocity;             // on the way out
		float     holdSeconds = 0.0f;   // spent inside
	};

	// How an object starts out. `look` is only a name: whoever draws the world decides what it means.
	struct ObjectDesc
	{
		std::string name;
		Shape       shape;
		bool        moves = false;        // by physics
		std::optional<Drive> drive;       // or by a control; not both
		Pose        pose;
		ZNVector3   velocity;
		float       density  = 1000.0f;   // kg/m3, water is 1000
		float       bounce   = 0.3f;      // 0 stops dead, 1 loses nothing. The livelier of two objects counts
		float       friction = 0.5f;      // 0 is ice. Two objects combine as sqrt(a * b)
		std::string look;
		std::string group;                // also only a name, to show or hide what belongs together
		std::optional<Kick>      kick;
		std::optional<ZNVector3> oneWay;  // moving objects pass through this way and are stopped the other way
		std::optional<Portal>    portal;
		bool        solid = true;         // false: moving objects pass through it, but touching it still counts
	};

	// A region where things are different: other gravity, water, slime. What is left out stays as it is
	// outside; where volumes overlap, the later one counts. See VolumeRule.
	struct Volume
	{
		std::string name;
		Shape       shape;                  // anything but Mesh
		Pose        pose;
		std::optional<ZNVector3> gravity;   // instead of the environment's
		std::optional<float>     density;   // of what fills it, kg/m3: lighter objects float. Water is 1000
		std::optional<float>     viscosity; // stickiness, Pa s: water 0.001, honey 10
		std::string look;
		bool        on = true;              // off: as if it were not there
		std::optional<float>     waves;     // its top moves like water, see WaveRule. This far between the points
		                                    // that are followed, m. Needs an upright Box
	};

	// The moving top of a volume with waves: heights over its resting level, on a grid from edge to
	// edge, x first. Empty when it does not move.
	struct Surface
	{
		int countX = 0, countZ = 0;
		std::vector<float> height;
		std::vector<float> previousHeight;   // one step earlier, for drawing between steps

		// At a place in the volume's own frame.
		float At(float x, float z, const ZNVector3& halfExtents) const;
	};

	// One part of the electricity, between two points. Points are only names: parts that name the same one
	// are joined there. A part with the name of an object is that object; a wire is also the objects with
	// its name and a number, as in "cable_1". See CircuitRule.
	struct CircuitPart
	{
		enum class Type
		{
			Source,   // mains, a battery: pushes `volts` from `from` to `to`, through `ohms` of its own
			Switch,   // connects while its control is on
			Load,     // a lamp, a heater: made to use `watts` at `volts`
			Wire,     // `ohms` from end to end. Made for `amps`, if that is given
			Breaker,  // connects until more than `amps` flow for too long, or far more at once. Then it turns
			          // its control on, and connects again when someone turns that off
		};

		std::string name;
		Type        type = Type::Wire;
		std::string from, to;
		float       volts = 0.0f;
		float       ohms = 0.0f;
		float       watts = 0.0f;
		float       amps = 0.0f;
		bool        trips = true;   // Breaker. false: too much current does nothing to it
		std::string control;
	};

	// What goes on in a part right now.
	struct CircuitFlow
	{
		float amps = 0.0f;    // through it, from `from` to `to`
		float volts = 0.0f;   // of `from`, compared to `to`
		float heat = 0.0f;    // Breaker: how close it is to letting go, which it does at 1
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
		std::vector<Volume>     volumes;
		std::vector<CircuitPart> circuit;
	};

	struct Object
	{
		std::string name;
		Shape       shape;
		bool        moves = false;
		std::optional<Drive> drive;
		Pose        pose;
		Pose        previousPose;   // one step earlier, for drawing between steps
		ZNVector3   velocity;
		ZNVector3   spin;           // rad/s around each axis, right-hand rule
		float       density  = 1000.0f;
		float       bounce   = 0.3f;
		float       friction = 0.5f;
		std::string look;
		std::string group;
		std::optional<Kick>      kick;
		std::optional<ZNVector3> oneWay;
		std::optional<Portal>    portal;
		bool                     hidden = false;   // inside a portal: not to be drawn
		bool                     solid = true;
		float                    sinceTouch = 1e6f;   // seconds since a moving object touched it, see TouchRule
		ZNVector3                touchPoint;          // and where
		float                    power = 0.0f;        // electricity it gets, or carries, 1 is what it was made for: see CircuitRule

		// For one step: rules before PhysicsRule add to these, PhysicsRule applies and clears them.
		ZNVector3   force;             // N, at the centre
		ZNVector3   torque;            // N m
		float       drag = 0.0f;       // part of the velocity lost per second...
		float       spinDrag = 0.0f;   // ...and of the spin
	};

	// Two objects that began to touch during the last step. Objects that stay in touch are not repeated.
	struct Contact
	{
		size_t    a = 0, b = 0;   // indices into World::GetObjects()
		ZNVector3 point;
		ZNVector3 normal;         // from a to b
		float     speed = 0.0f;   // how fast they came together, along the normal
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

		std::vector<Volume>&       GetVolumes()       { return volumes; }
		const std::vector<Volume>& GetVolumes() const { return volumes; }

		// Same order as the volumes.
		std::vector<Surface>&       GetSurfaces()       { return surfaces; }
		const std::vector<Surface>& GetSurfaces() const { return surfaces; }

		std::vector<CircuitPart>&       GetCircuit()       { return circuit; }
		const std::vector<CircuitPart>& GetCircuit() const { return circuit; }

		// Same order as the circuit.
		std::vector<CircuitFlow>&       GetFlows()       { return flows; }
		const std::vector<CircuitFlow>& GetFlows() const { return flows; }

		// Named switches that people or programs flip and rules read. All off in a new world.
		void SetControl(const std::string& name, bool on);
		bool IsControlOn(const std::string& name) const { return controls.count(name) != 0; }
		const std::unordered_set<std::string>& GetControlsOn() const { return controls; }

		// Found by PhysicsRule, for the rules after it.
		void SetContacts(std::vector<Contact> found) { contacts = std::move(found); }
		const std::vector<Contact>& GetContacts() const { return contacts; }

		// Null when there is no object with that name.
		Object*       Find(const std::string& name);
		const Object* Find(const std::string& name) const;

	private:
		Environment         environment;
		std::vector<Object> objects;
		std::vector<Volume> volumes;
		std::vector<Surface> surfaces;
		std::vector<Contact> contacts;
		std::vector<CircuitPart> circuit;
		std::vector<CircuitFlow> flows;
		std::unordered_set<std::string> controls;   // the ones that are on
	};
}
