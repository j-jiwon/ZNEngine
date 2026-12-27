#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include <memory>

namespace ZNSim
{
	// Gravity, collisions, bouncing, friction and rolling, computed by Jolt Physics. Objects with a
	// Drive push others but are not pushed back.
	// Objects with a Walk are moved with the velocity they have, up steps and along walls.
	// Reports what began to touch as the world's contacts.
	//
	// The World stays the truth: each step starts from the poses and velocities in it, so other rules
	// may change them, and ends by writing the results back. Forces and drag that earlier rules asked for
	// are applied on the way. Shape, density, bounce and friction are
	// read once, in Begin().
	//
	// Moving objects behave best between about 0.1 m and 10 m. Model smaller things scaled up.
	class PhysicsRule : public Rule
	{
	public:
		PhysicsRule();
		~PhysicsRule() override;

		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		struct Impl;
		std::unique_ptr<Impl> impl;
	};
}
