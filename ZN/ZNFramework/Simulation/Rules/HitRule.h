#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"

namespace ZNSim
{
	// Remembers what began to touch over several steps, for whoever looks only once per frame, like
	// sounds. Changes nothing in the world. Add it after PhysicsRule.
	class HitRule : public Rule
	{
	public:
		void Begin(World& world) override { hits.clear(); }
		void Step(World& world, float dt) override;

		// Everything since the last call. When nobody asks, only the latest are kept.
		std::vector<Contact> Take() { return std::exchange(hits, {}); }

	private:
		std::vector<Contact> hits;
	};
}
