#include "GravityRule.h"
#include "World.h"

using namespace ZNSim;

void GravityRule::Step(World& world, float dt)
{
	const ZNVector3 gravity = world.GetEnvironment().gravity;
	for (Object& object : world.GetObjects())
	{
		if (!object.moves)
			continue;
		// Exact for constant acceleration, so the result does not depend on the step size.
		object.pose.position += object.velocity * dt + gravity * (0.5f * dt * dt);
		object.velocity += gravity * dt;
	}
}
