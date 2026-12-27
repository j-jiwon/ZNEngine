#include "ReturnFallenRule.h"

using namespace ZNSim;

void ReturnFallenRule::Begin(World& world)
{
	starts.clear();
	for (const Object& object : world.GetObjects())
		starts.push_back(object.pose);
}

void ReturnFallenRule::Step(World& world, float)
{
	std::vector<Object>& objects = world.GetObjects();
	for (size_t i = 0; i < starts.size(); ++i)
	{
		Object& object = objects[i];
		if ((!object.moves && !object.walk) || object.pose.position.y >= height)
			continue;
		object.pose = object.previousPose = starts[i];   // previous too, or it is drawn flying back
		object.velocity = object.spin = ZNVector3(0.0f, 0.0f, 0.0f);
	}
}
