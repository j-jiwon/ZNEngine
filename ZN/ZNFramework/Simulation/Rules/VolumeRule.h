#pragma once
#include "ZNFramework/Simulation/Rule.h"

namespace ZNSim
{
	// Makes the world's volumes work on moving objects: another gravity, buoyancy, and drag that
	// slows moving and turning. Counts only the part of an object that is inside, so things float at
	// the right depth and tip over at an edge. Add it before PhysicsRule, which applies the forces.
	//
	// Things float on the waves that WaveRule makes. Otherwise the medium is at rest. Its mass is not dragged along either, so something
	// much lighter than the medium speeds up more briskly than in reality.
	class VolumeRule : public Rule
	{
	public:
		void Step(World& world, float dt) override;
	};
}
