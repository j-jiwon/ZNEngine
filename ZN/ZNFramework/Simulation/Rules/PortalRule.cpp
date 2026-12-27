#include "PortalRule.h"
#include <algorithm>

using namespace ZNSim;

void PortalRule::Begin(World&)
{
	travellers.clear();
}

void PortalRule::Step(World& world, float dt)
{
	std::vector<Object>& objects = world.GetObjects();
	const auto enter = [&](size_t portal, size_t object) {
		if (!objects[portal].portal || !objects[object].moves)
			return;
		for (const Traveller& t : travellers)
			if (t.object == object)
				return;
		travellers.push_back({ object, portal, objects[object].pose, objects[portal].portal->holdSeconds });
	};
	for (const Contact& contact : world.GetContacts())
	{
		enter(contact.a, contact.b);
		enter(contact.b, contact.a);
	}

	for (Traveller& t : travellers)
	{
		Object& object = objects[t.object];
		const Portal& portal = *objects[t.portal].portal;
		const bool out = t.wait <= 0.0f;
		object.pose = t.entry;
		if (out)
			object.pose.position = object.previousPose.position = portal.to;   // previous too, or it is drawn flying across
		object.velocity = out ? portal.velocity : ZNVector3(0.0f, 0.0f, 0.0f);
		object.hidden = !out;
		object.spin = ZNVector3(0.0f, 0.0f, 0.0f);
		t.wait -= dt;
		if (out)
			t.object = objects.size();
	}
	std::erase_if(travellers, [&](const Traveller& t) { return t.object == objects.size(); });
}
