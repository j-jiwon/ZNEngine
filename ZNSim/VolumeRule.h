#pragma once
#include "Rule.h"

namespace ZNSim
{
	// Makes the world's volumes work on moving objects: another gravity, buoyancy, and drag that
	// slows moving and turning. Counts only the part of an object that is inside, so things float at
	// the right depth and tip over at an edge. Add it before PhysicsRule, which applies the forces.
	//
	// The medium is at rest and is not disturbed. Its mass is not dragged along either, so something
	// much lighter than the medium speeds up more briskly than in reality.
	class VolumeRule : public Rule
	{
	public:
		void Step(World& world, float dt) override;
	};
}
