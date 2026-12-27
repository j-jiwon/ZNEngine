#pragma once
#include "ZNFramework/Simulation/Rule.h"

namespace ZNSim
{
	// Turns what a walking person wants (Walk::wish and so on) into a velocity: on foot, in the air, and
	// in water, where they float with the head out and swim wherever they want to go. Volumes with other
	// gravity count too. Add it before PhysicsRule, which moves them and finds what is in the way.
	class WalkRule : public Rule
	{
	public:
		void Step(World& world, float dt) override;
	};
}
