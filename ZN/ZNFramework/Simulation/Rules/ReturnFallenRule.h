#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNSim
{
	// Puts moving objects that fell below a height back where they started, at rest.
	class ReturnFallenRule : public Rule
	{
	public:
		explicit ReturnFallenRule(float height) : height(height) {}

		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		float             height;
		std::vector<Pose> starts;   // same order as World::GetObjects()
	};
}
