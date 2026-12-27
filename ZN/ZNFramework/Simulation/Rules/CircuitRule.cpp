#include "CircuitRule.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <string>

using namespace ZNSim;

namespace
{
	constexpr double kContactOhms = 0.01;   // of a closed switch or breaker

	// A household breaker (type B): a strip that bends as it heats up, and a magnet for short circuits.
	// It carries a little more than its rating for ever. At 1.45 times that it lets go after 12 s and
	// at 2.55 times after 2.5 s, from cold. The standard allows an hour and a minute; this is a quick one.
	constexpr float kHoldsForEver = 1.2f;   // times its rating
	constexpr float kHeatSeconds = 10.0f;
	constexpr float kAtOnce = 5.0f;         // times its rating

	bool Connects(const World& world, const CircuitPart& part)
	{
		switch (part.type)
		{
		case CircuitPart::Type::Switch:  return world.IsControlOn(part.control);
		case CircuitPart::Type::Breaker: return !world.IsControlOn(part.control);
		default:                         return true;
		}
	}

	// A load is one object. A wire may be made of pieces: "cable", or "cable_1", "cable_2"...
	bool Shows(const Object& object, const CircuitPart& part)
	{
		if (object.name == part.name)
			return true;
		const size_t length = part.name.size() + 1;
		return part.type == CircuitPart::Type::Wire && object.name.size() > length && object.name.compare(0, length, part.name + "_") == 0
			&& std::all_of(object.name.begin() + length, object.name.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
	}

	double OhmsOf(const CircuitPart& part)
	{
		switch (part.type)
		{
		case CircuitPart::Type::Switch:
		case CircuitPart::Type::Breaker: return kContactOhms;
		case CircuitPart::Type::Load:   return static_cast<double>(part.volts) * part.volts / part.watts;
		default:                        return part.ohms;
		}
	}
}

void CircuitRule::Begin(World& world)
{
	std::map<std::string, int> points;
	const auto number = [&](const std::string& point) { return points.emplace(point, static_cast<int>(points.size())).first->second; };
	ends.clear();
	for (const CircuitPart& part : world.GetCircuit())
	{
		Ends e;
		e.from = number(part.from);
		e.to = number(part.to);
		for (size_t i = 0; i < world.GetObjects().size(); ++i)
			if (Shows(world.GetObjects()[i], part))
				e.objects.push_back(static_cast<int>(i));
		ends.push_back(std::move(e));
	}
	pointCount = static_cast<int>(points.size());
	values.clear();
	Changed(world);
	Solve(world);
}

void CircuitRule::Step(World& world, float dt)
{
	if (Changed(world))
		Solve(world);
	WatchBreakers(world, dt);
}

// Looks at everything the answer depends on, and remembers it.
bool CircuitRule::Changed(const World& world)
{
	const std::vector<CircuitPart>& parts = world.GetCircuit();
	const bool first = values.empty();
	const bool flipped = first || controlChanges != world.GetControlChanges();
	controlChanges = world.GetControlChanges();
	values.resize(parts.size());
	bool changed = first;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		const Values now{ parts[i].volts, parts[i].ohms, parts[i].watts, flipped ? Connects(world, parts[i]) : values[i].connects };
		changed |= !(now == values[i]);
		values[i] = now;
	}
	return changed;
}

// One that lets go stops the current from the next step on.
void CircuitRule::WatchBreakers(World& world, float dt)
{
	const std::vector<CircuitPart>& parts = world.GetCircuit();
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type != CircuitPart::Type::Breaker)
			continue;
		CircuitFlow& flow = world.GetFlows()[i];
		const float load = std::fabs(flow.amps) / parts[i].amps;
		const float warmth = load / kHoldsForEver;
		flow.heat += (warmth * warmth - flow.heat) * dt / kHeatSeconds;
		if (parts[i].trips && values[i].connects && (flow.heat >= 1.0f || load >= kAtOnce))
			world.SetControl(parts[i].control, true);
	}
}

// The current flowing into every point also has to leave it. With one unknown voltage per point that is
// a set of linear equations, solved here by elimination.
void CircuitRule::Solve(World& world)
{
	const std::vector<CircuitPart>& parts = world.GetCircuit();
	std::vector<CircuitFlow>& flows = world.GetFlows();

	// Voltages only mean something between connected points: in each island one point counts as 0 V.
	island.resize(pointCount);
	for (int i = 0; i < pointCount; ++i)
		island[i] = i;
	const auto root = [&](int i) {
		while (island[i] != i)
			i = island[i];
		return i;
	};
	for (size_t i = 0; i < parts.size(); ++i)
		if (values[i].connects)
			island[root(ends[i].from)] = root(ends[i].to);

	const size_t n = pointCount;
	matrix.assign(n * n, 0.0);
	volts.assign(n, 0.0);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (!values[i].connects)
			continue;
		const size_t a = ends[i].from, b = ends[i].to;
		const double conductance = 1.0 / OhmsOf(parts[i]);
		matrix[a * n + a] += conductance;
		matrix[b * n + b] += conductance;
		matrix[a * n + b] -= conductance;
		matrix[b * n + a] -= conductance;
		if (parts[i].type == CircuitPart::Type::Source)   // pushes current from `from` to `to`
		{
			volts[a] -= conductance * parts[i].volts;
			volts[b] += conductance * parts[i].volts;
		}
	}
	for (size_t i = 0; i < n; ++i)
		if (island[i] == static_cast<int>(i))
		{
			for (size_t k = 0; k < n; ++k)
				matrix[i * n + k] = matrix[k * n + i] = 0.0;
			matrix[i * n + i] = 1.0;
			volts[i] = 0.0;
		}

	// Symmetric and positive, so no rows have to be swapped.
	for (size_t i = 0; i < n; ++i)
		for (size_t row = i + 1; row < n; ++row)
		{
			const double factor = matrix[row * n + i] / matrix[i * n + i];
			if (factor == 0.0)
				continue;
			for (size_t k = i; k < n; ++k)
				matrix[row * n + k] -= factor * matrix[i * n + k];
			volts[row] -= factor * volts[i];
		}
	for (size_t i = n; i-- > 0;)
	{
		for (size_t k = i + 1; k < n; ++k)
			volts[i] -= matrix[i * n + k] * volts[k];
		volts[i] /= matrix[i * n + i];
	}

	for (size_t i = 0; i < parts.size(); ++i)
	{
		const CircuitPart& part = parts[i];
		const double across = volts[ends[i].from] - volts[ends[i].to];
		const double pushed = part.type == CircuitPart::Type::Source ? part.volts : 0.0;
		const double amps = values[i].connects ? (across + pushed) / OhmsOf(part) : 0.0;
		flows[i].amps = static_cast<float>(amps);
		flows[i].volts = static_cast<float>(across);
		double power = 0.0;
		if (part.type == CircuitPart::Type::Load)
			power = across * amps / part.watts;
		else if (part.type == CircuitPart::Type::Wire && part.amps > 0.0f)
			power = std::fabs(amps) / part.amps;
		else
			continue;
		for (const int object : ends[i].objects)
			world.GetObjects()[object].power = static_cast<float>(power);
	}
}
