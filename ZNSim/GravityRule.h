#pragma once
#include "Rule.h"

namespace ZNSim
{
	// Free fall only, no collisions. Stands in until a physics engine drives the moving objects.
	class GravityRule : public Rule
	{
	public:
		void Step(World& world, float dt) override;
	};
}
