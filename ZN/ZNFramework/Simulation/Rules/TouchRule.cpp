#include "TouchRule.h"
#include "ZNFramework/Simulation/World.h"

using namespace ZNSim;

void TouchRule::Step(World& world, float dt)
{
	std::vector<Object>& objects = world.GetObjects();
	for (Object& object : objects)
		object.sinceTouch += dt;
	for (const Contact& contact : world.GetContacts())
	{
		const auto touch = [&](Object& object, const Object& other) {
			if (!other.moves)
				return;
			object.sinceTouch = 0.0f;
			object.touchPoint = contact.point;
		};
		touch(objects[contact.a], objects[contact.b]);
		touch(objects[contact.b], objects[contact.a]);
	}
}
