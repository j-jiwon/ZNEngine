#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNSim
{
	// Moves the objects that have a Drive, following the world's controls. Add it before PhysicsRule,
	// which turns the motion into a push on whatever is in the way.
	class DriveRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		struct Part
		{
			Pose  rest;
			float amount = 0.0f;        // 0 at rest, 1 fully driven
			float returnSpeed = 0.0f;   // set when the control is let go
		};
		std::vector<Part> parts;   // same order as World::GetObjects()
	};
}
