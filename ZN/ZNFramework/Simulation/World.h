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

	// A person: an upright Cylinder that stays upright, goes where it is told to, climbs steps, is stopped
	// by walls and pushes light things away. See WalkRule.
	struct Walk
	{
		float speed = 1.6f, runSpeed = 4.0f, swimSpeed = 1.2f;   // m/s
		float jumpSpeed = 3.0f;

		// What it wants to do, set by whoever controls it.
		ZNVector3 wish;                 // which way; its length up to 1 is a part of the full speed. Up and down only count in water
		bool      hurry = false;
		bool      up = false;           // jumps, swims up, climbs out of the water

		// What it is doing, from WalkRule and PhysicsRule.
		bool      onGround = false;
		bool      atWall = false;       // something is in the way it wants to go
		bool      climbs = false;
		float     submerged = 0.0f;     // part of it that is in water, 0..1
		ZNVector3 groundVelocity;       // of what it stands on
		ZNVector3 trying;               // the velocity it would have if nothing was in the way; Object::velocity is the real one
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
		std::string room;                 // where it is, for people to read
		std::optional<Kick>      kick;
		std::optional<ZNVector3> oneWay;  // moving objects pass through this way and are stopped the other way
		std::optional<Portal>    portal;
		bool        solid = true;         // false: moving objects pass through it, but touching it still counts
		std::optional<Walk>      walk;    // neither moves nor drive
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

	// One part of the plumbing, between two points like the electricity: parts that name the same point
	// are joined there. See PlumbingRule.
	struct PipePart
	{
		enum class Type
		{
			Main,      // from the street, with a steady pressure of `bar` at `to`
			Heater,    // warms the water on its way from `from` to `to` while enough of it is drawn
			Pipe,      // along `path`. As a drain it carries what taps and cisterns let go to a sewer
			Tap,       // open while its control is on: water from `from` falls into the basin or drain at `to`
			Cistern,   // of a toilet: fills by itself, and empties when its control is turned on
			Basin,     // holds the water that falls in at `from`, and lets it out to the drain at `to`
			Sewer,     // where the drain at `from` ends
		};

		std::string name;
		Type        type = Type::Pipe;
		std::string from, to;
		float       bar = 0.0f;       // more than the air outside
		float       degrees = 12.0f;  // Celsius. Main: of its water. Heater: how warm it tries to make it
		float       watts = 0.0f;     // Heater: the most it can give to the water
		std::vector<std::string> runs;   // Heater: controls it turns on while water is drawn, each with the
		                                 // name of an object. It only heats while all of those have power
		std::vector<ZNVector3> path;  // middle of the pipe, from `from` to `to`
		float       radius = 0.0f;    // inside, m
		int         bends = 0;        // elbows and such, each costs some pressure
		bool        drain = false;
		float       flow = 0.0f;      // Tap, Cistern: l/s when fully open, with 3 bar in front of it
		float       liters = 0.0f;    // Cistern, Heater: how much it holds
		bool        keeps = false;    // Heater: a tank, kept warm even when nobody draws water
		ZNVector3   position;         // Tap, Cistern: where the water comes out. Basin: its deepest point
		std::string control;          // Basin: takes the plug out. It is in at first. Heater: turns it off
		bool        sprays = false;   // Tap: a shower, the middle of which lands on `landing`
		ZNVector3   landing;

		// A cut through a basin: how far its wall is from the deepest point, all around in equal steps,
		// from +x towards +z.
		struct Ring
		{
			float              height = 0.0f;   // above the deepest point, m
			std::vector<float> radii;           // m, one is a circle
			float RadiusAt(float angle) const;
		};
		std::vector<Ring> rings;      // Basin: from the bottom up. The last one is the rim
		float       outlet = 0.0f;    // Basin: radius of the hole at the bottom, m
		float       overflow = 0.0f;  // Basin: height of the hole that keeps it from running over, m
		float       trap = 0.0f;      // Basin of a toilet: water stands this high, and more of it is sucked out
		std::string look;             // Pipe: of the water in it
		std::vector<std::string> objects;   // Pipe: the ones it is made of
	};

	// What goes on in a part right now.
	struct PipeFlow
	{
		float  liters = 0.0f;   // l/s through it, from `from` to `to`
		float  bar = 0.0f;      // at `from`; of a main at `to`. Nothing in drains
		float  speed = 0.0f;    // Pipe: of the water, m/s
		double run = 0.0;       // Pipe: how far the water has moved since the start, m
		double total = 0.0;     // litres since the start
		float  level = 1.0f;    // Cistern: how full, 1 is full
		float  held = 0.0f;     // Basin: litres in it. `liters` is what leaves
		float  depth = 0.0f;    // Basin: of the water, m
		bool   sucking = false; // Basin with a trap: being emptied

		// From HeatRule, Celsius.
		float  degrees = 0.0f;       // Tap: of the water in front of it. Basin, Heater: of the water in it
		std::vector<float> along;    // Pipe: in equal pieces from `from` to `to`
		float  watts = 0.0f;         // Heater: into the water
		double joules = 0.0;         // the same since the start
	};

	// A cab that goes up and down between storeys, with doors. A pump pushes it up; going down it only lets
	// go, slowly. Doors and the way down need a little electricity as well. Called with the controls from
	// CallOf(), which go off when it is there. Everything it moves is an object. See ElevatorRule.
	struct Elevator
	{
		struct Door
		{
			std::string object;
			ZNVector3   slide;          // this far when it is open
			int         stop = -1;      // the storey it is on, or -1: in the cab
		};
		struct Button
		{
			std::string object;         // Object::power is 1 while the call waits
			int         stop = 0;       // that it calls the cab to
		};

		std::string name;
		std::vector<float>       stops;          // m above where the cab starts, from the bottom up. The first is 0
		float                    speed = 0.5f;   // m/s
		std::vector<std::string> cab;            // everything that goes up and down, without its doors
		std::vector<Door>        doors;
		std::vector<Button>      buttons;
		std::string pump;               // an object that uses electricity, on a switch with its own name. Empty: needs none
		std::string supply;             // the same for the rest, always on: the lamp in the cab

		std::string CallOf(int stop) const { return name + "_call_" + std::to_string(stop + 1); }
	};

	// What it is doing right now.
	struct Cab
	{
		enum class Doing { Waits, Opens, Closes, GoesUp, GoesDown, NoPower };
		Doing doing = Doing::Waits;
		float height = 0.0f;      // m above the first stop
		float velocity = 0.0f;    // m/s
		float open = 0.0f;        // its doors, 0..1. They only open at a stop
		int   stop = 0;           // where it stands, or -1: between two of them, or moving
	};

	struct Environment
	{
		ZNVector3 gravity = ZNVector3(0.0f, -9.81f, 0.0f);
		float     air = 20.0f;   // Celsius
	};

	// A room of a building. Rules do not need it, people do.
	struct Room
	{
		std::string name;
		std::string group;                // the storey, as in Object::group
		float       floor = 0.0f;         // its height
		std::vector<ZNVector3> outline;   // around the floor, one corner after the other in either direction
	};

	// The initial placement: what a world file describes.
	struct WorldDesc
	{
		Environment             environment;
		std::vector<ObjectDesc> objects;
		std::vector<Volume>     volumes;
		std::vector<CircuitPart> circuit;
		std::vector<PipePart>   plumbing;
		std::vector<Elevator>   elevators;
		std::vector<Room>       rooms;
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
		std::string room;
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
		std::optional<Walk> walk;
		bool        carried = false;   // moved by a rule, whatever is in the way: has a drive, or belongs to an elevator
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

		std::vector<PipePart>&       GetPlumbing()       { return plumbing; }
		const std::vector<PipePart>& GetPlumbing() const { return plumbing; }

		// Same order as the plumbing.
		std::vector<PipeFlow>&       GetPipeFlows()       { return pipeFlows; }
		const std::vector<PipeFlow>& GetPipeFlows() const { return pipeFlows; }

		std::vector<Elevator>&       GetElevators()       { return elevators; }
		const std::vector<Elevator>& GetElevators() const { return elevators; }

		// Same order as the elevators.
		std::vector<Cab>&       GetCabs()       { return cabs; }
		const std::vector<Cab>& GetCabs() const { return cabs; }

		const std::vector<Room>& GetRooms() const { return rooms; }

		// Named switches that people or programs flip and rules read. All off in a new world.
		void SetControl(const std::string& name, bool on);
		bool IsControlOn(const std::string& name) const { return controls.count(name) != 0; }
		const std::unordered_set<std::string>& GetControlsOn() const { return controls; }
		// Another number whenever one of them was flipped.
		unsigned GetControlChanges() const { return controlChanges; }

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
		std::vector<PipePart> plumbing;
		std::vector<PipeFlow> pipeFlows;
		std::vector<Elevator> elevators;
		std::vector<Cab> cabs;
		std::vector<Room> rooms;
		std::unordered_set<std::string> controls;   // the ones that are on
		unsigned            controlChanges = 0;
	};
}
