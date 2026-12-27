#include "KickRule.h"
#include <algorithm>

using namespace ZNSim;

void KickRule::Begin(World& world)
{
	resting.assign(world.GetObjects().size(), 0.0f);
}

void KickRule::Step(World& world, float dt)
{
	for (float& seconds : resting)
		seconds = (std::max)(0.0f, seconds - dt);

	std::vector<Object>& objects = world.GetObjects();
	const auto kick = [&](size_t kicker, size_t target, const ZNVector3& away, float hitSpeed) {
		const std::optional<Kick>& k = objects[kicker].kick;
		if (!k || !objects[target].moves || resting[kicker] > 0.0f || hitSpeed < k->minHitSpeed)
			return;
		const ZNVector3 direction = k->direction.LengthSq() > 0.0f ? k->direction * (1.0f / k->direction.Length()) : away;
		ZNVector3& velocity = objects[target].velocity;
		velocity = velocity + direction * (std::max)(0.0f, k->speed - ZNVector3::Dot(velocity, direction));
		resting[kicker] = k->restSeconds;
	};
	for (const Contact& contact : world.GetContacts())
	{
		kick(contact.a, contact.b, contact.normal, contact.speed);
		kick(contact.b, contact.a, contact.normal * -1.0f, contact.speed);
	}
}
