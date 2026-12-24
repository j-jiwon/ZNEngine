#include "World.h"

using namespace ZNSim;

World::World(const WorldDesc& desc)
	: environment(desc.environment), volumes(desc.volumes)
{
	objects.reserve(desc.objects.size());
	for (const ObjectDesc& d : desc.objects)
		objects.push_back({ d.name, d.shape, d.moves, d.drive, d.pose, d.pose, d.velocity, ZNVector3(),
			d.density, d.bounce, d.friction, d.look, d.kick, d.oneWay, d.portal });
}

void World::SetControl(const std::string& name, bool on)
{
	if (on) controls.insert(name);
	else    controls.erase(name);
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
