#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNSim
{
	// Throws moving objects off the objects that have a Kick, the moment they touch. Add it after
	// PhysicsRule, which finds the contacts.
	class KickRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		std::vector<float> resting;   // seconds until it kicks again; same order as World::GetObjects()
	};
}
