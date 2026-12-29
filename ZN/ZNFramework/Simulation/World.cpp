#include "World.h"
#include <algorithm>
#include <cmath>

using namespace ZNSim;

float PipePart::Ring::RadiusAt(float angle) const
{
	const float turn = angle / (2.0f * 3.14159265f);
	const float at = (turn - std::floor(turn)) * radii.size();
	const size_t first = static_cast<size_t>(at) % radii.size();
	return radii[first] + (radii[(first + 1) % radii.size()] - radii[first]) * (at - std::floor(at));
}

World::World(const WorldDesc& desc)
	: environment(desc.environment), volumes(desc.volumes), surfaces(desc.volumes.size()),
	  circuit(desc.circuit), flows(desc.circuit.size()),
	  plumbing(desc.plumbing), pipeFlows(desc.plumbing.size()),
	  elevators(desc.elevators), cabs(desc.elevators.size()), rooms(desc.rooms)
{
	objects.reserve(desc.objects.size());
	for (const ObjectDesc& d : desc.objects)
	{
		objects.push_back({ d.name, d.shape, d.moves, d.drive, d.pose, d.pose, d.velocity, ZNVector3(),
			d.density, d.bounce, d.friction, d.look, d.group, d.room, d.kick, d.oneWay, d.portal });
		objects.back().solid = d.solid;
		objects.back().walk = d.walk;
		objects.back().carried = d.drive.has_value();
	}
	const auto carry = [this](const std::string& name) {
		if (Object* object = Find(name))
			object->carried = true;
	};
	for (const Elevator& elevator : elevators)
	{
		for (const std::string& name : elevator.cab)
			carry(name);
		for (const Elevator::Door& door : elevator.doors)
			carry(door.object);
	}
}

float Surface::At(float x, float z, const ZNVector3& halfExtents) const
{
	if (height.empty())
		return 0.0f;
	const float u = std::clamp(0.5f + 0.5f * x / halfExtents.x, 0.0f, 1.0f) * (countX - 1);
	const float v = std::clamp(0.5f + 0.5f * z / halfExtents.z, 0.0f, 1.0f) * (countZ - 1);
	const int i = (std::min)(static_cast<int>(u), countX - 2), j = (std::min)(static_cast<int>(v), countZ - 2);
	const float s = u - i, t = v - j;
	const float* row = &height[static_cast<size_t>(j) * countX + i];
	return (row[0] * (1 - s) + row[1] * s) * (1 - t) + (row[countX] * (1 - s) + row[countX + 1] * s) * t;
}

void World::SetControl(const std::string& name, bool on)
{
	if (on ? controls.insert(name).second : controls.erase(name) > 0)
		++controlChanges;
}

const Object* World::Find(const std::string& name) const
{
	for (const Object& object : objects)
		if (object.name == name)
			return &object;
	return nullptr;
}

Object* World::Find(const std::string& name)
{
	return const_cast<Object*>(static_cast<const World*>(this)->Find(name));
}
