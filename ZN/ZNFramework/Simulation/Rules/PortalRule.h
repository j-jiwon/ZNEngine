#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNSim
{
	// Takes moving objects that touch an object with a Portal to the portal's other end. Add it after
	// PhysicsRule, which finds the contacts.
	class PortalRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		struct Traveller
		{
			size_t object, portal;   // indices into World::GetObjects()
			Pose   entry;
			float  wait;             // seconds until it comes out
		};
		std::vector<Traveller> travellers;
	};
}
