#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNSim
{
	// Answers the calls of the world's elevators: goes to the nearest one first and on in the same
	// direction, opens the doors, waits a little and closes them, unless somebody stands in between.
	// Without electricity everything stays where it is, calls are forgotten, and the doors do not move.
	// When it comes back between two storeys, or only the pump has none, the cab sinks to the storey below.
	// Add it after CircuitRule and before PhysicsRule, which carries whoever stands in the cab.
	class ElevatorRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		struct Box { ZNVector3 low, high; };
		struct Part
		{
			int       object = 0;
			ZNVector3 rest;
			ZNVector3 slide;
			int       stop = -1;       // of a landing door
			bool      inCab = false;
		};
		struct Shaft
		{
			std::vector<Part> parts;
			std::vector<int>  buttons;   // objects, same order as Elevator::buttons
			int   pump = -1, supply = -1;
			Box   doorway;               // that the cab's doors fill, at the first stop
			int   target = -1;           // the stop it is on its way to
			bool  opening = false;
			float held = 0.0f;           // s that the doors have been open
			float withoutPump = 0.0f;    // s that it wanted to go up in vain
		};
		std::vector<Shaft> shafts;   // same order as World::GetElevators()

		void Run(World& world, const Elevator& elevator, Shaft& shaft, Cab& cab, float dt);
		void Travel(World& world, const Elevator& elevator, Shaft& shaft, Cab& cab, float dt);
		static bool IsBlocked(const World& world, const Shaft& shaft, float height);
	};
}
