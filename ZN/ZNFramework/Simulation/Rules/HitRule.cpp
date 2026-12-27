#include "HitRule.h"

using namespace ZNSim;

void HitRule::Step(World& world, float)
{
	constexpr size_t kMost = 256;
	hits.insert(hits.end(), world.GetContacts().begin(), world.GetContacts().end());
	if (hits.size() > kMost)
		hits.erase(hits.begin(), hits.end() - kMost);
}
