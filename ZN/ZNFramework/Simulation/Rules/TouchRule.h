#pragma once
#include "ZNFramework/Simulation/Rule.h"

namespace ZNSim
{
	// Keeps Object::sinceTouch and touchPoint: how long ago, and where, a moving object last began to touch it, or to pass over it
	// when it is not solid. For lights and sounds. Add it after PhysicsRule, which finds the contacts.
	class TouchRule : public Rule
	{
	public:
		void Step(World& world, float dt) override;
	};
}
