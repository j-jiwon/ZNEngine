#include "RecordRule.h"
#include "ZNFramework/Simulation/Simulation.h"
#include <algorithm>
#include <cstdio>

using namespace ZNSim;

void RecordRule::Begin(World& world)
{
	tracks.clear();
	steps = 0;
	for (const Object& object : world.GetObjects())
		if (object.moves)
			tracks.push_back({ object.name, {} });
	Write(world);
}

void RecordRule::Step(World& world, float dt)
{
	if (++steps % kSampleSteps == 0)
		Write(world);
}

void RecordRule::Write(const World& world)
{
	size_t next = 0;
	for (const Object& object : world.GetObjects())
		if (object.moves)
			tracks[next++].samples.push_back({ object.pose.position, object.velocity });
}

double RecordRule::SecondsAt(size_t sample)
{
	return static_cast<double>(sample) * kSampleSteps * Simulation::kStepSeconds;
}

std::optional<size_t> ZNSim::FirstApart(const RecordRule::Track& a, const RecordRule::Track& b, float distance)
{
	const size_t count = (std::min)(a.samples.size(), b.samples.size());
	for (size_t i = 0; i < count; ++i)
		if (!((a.samples[i].position - b.samples[i].position).Length() <= distance))
			return i;
	return std::nullopt;
}

namespace
{
	std::string Text(float value)
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.4g", value);
		return text;
	}
	std::string Text(bool value)
	{
		return value ? "on" : "off";
	}
	std::string Text(const ZNVector3& value)
	{
		return "(" + Text(value.x) + ", " + Text(value.y) + ", " + Text(value.z) + ")";
	}
	template <typename T> std::string Text(const std::optional<T>& value)
	{
		return value ? Text(*value) : "-";
	}

	template <typename T> void Compare(std::vector<std::string>& lines, const std::string& what, const T& a, const T& b)
	{
		if (Text(a) != Text(b))
			lines.push_back(what + "  " + Text(a) + " / " + Text(b));
	}
}

std::vector<std::string> ZNSim::DifferentConditions(const WorldDesc& a, const WorldDesc& b)
{
	std::vector<std::string> lines;
	Compare(lines, "gravity", a.environment.gravity, b.environment.gravity);
	for (size_t i = 0; i < (std::min)(a.volumes.size(), b.volumes.size()); ++i)
	{
		const Volume& one = a.volumes[i];
		const Volume& other = b.volumes[i];
		Compare(lines, one.name, one.on, other.on);
		if (!one.on && !other.on)
			continue;
		Compare(lines, one.name + " gravity", one.gravity, other.gravity);
		Compare(lines, one.name + " density", one.density, other.density);
		Compare(lines, one.name + " viscosity", one.viscosity, other.viscosity);
	}
	for (size_t i = 0; i < (std::min)(a.objects.size(), b.objects.size()); ++i)
	{
		const ObjectDesc& one = a.objects[i];
		const ObjectDesc& other = b.objects[i];
		Compare(lines, one.name + " density", one.density, other.density);
		Compare(lines, one.name + " bounce", one.bounce, other.bounce);
		Compare(lines, one.name + " friction", one.friction, other.friction);
	}
	for (size_t i = 0; i < (std::min)(a.circuit.size(), b.circuit.size()); ++i)
	{
		const CircuitPart& one = a.circuit[i];
		const CircuitPart& other = b.circuit[i];
		Compare(lines, one.name + " volts", one.volts, other.volts);
		Compare(lines, one.name + " ohms", one.ohms, other.ohms);
		Compare(lines, one.name + " watts", one.watts, other.watts);
		Compare(lines, one.name + " amps", one.amps, other.amps);
		Compare(lines, one.name + " trips", one.trips, other.trips);
	}
	for (size_t i = 0; i < (std::min)(a.plumbing.size(), b.plumbing.size()); ++i)
	{
		Compare(lines, a.plumbing[i].name + " bar", a.plumbing[i].bar, b.plumbing[i].bar);
		Compare(lines, a.plumbing[i].name + " degrees", a.plumbing[i].degrees, b.plumbing[i].degrees);
		Compare(lines, a.plumbing[i].name + " watts", a.plumbing[i].watts, b.plumbing[i].watts);
	}
	for (size_t i = 0; i < (std::min)(a.elevators.size(), b.elevators.size()); ++i)
		Compare(lines, a.elevators[i].name + " speed", a.elevators[i].speed, b.elevators[i].speed);
	return lines;
}
