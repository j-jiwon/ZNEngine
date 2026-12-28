#include "CircuitRule.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>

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

	// A load is one object. A wire may be made of pieces: "cable", or "cable_1", "cable_2"... This gives
	// "cable" for them, and nothing for names without a number.
	std::string WithoutNumber(const std::string& name)
	{
		const size_t end = name.find_last_not_of("0123456789");
		return end == std::string::npos || end == 0 || end + 1 == name.size() || name[end] != '_' ? std::string() : name.substr(0, end);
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
	std::unordered_map<std::string, std::vector<int>> named, pieces;
	for (size_t i = 0; i < world.GetObjects().size(); ++i)
	{
		const std::string& name = world.GetObjects()[i].name;
		named[name].push_back(static_cast<int>(i));
		if (const std::string whole = WithoutNumber(name); !whole.empty())
			pieces[whole].push_back(static_cast<int>(i));
	}
	ends.clear();
	std::vector<std::pair<int, int>> pairs;
	for (const CircuitPart& part : world.GetCircuit())
	{
		Ends e;
		e.from = number(part.from);
		e.to = number(part.to);
		if (const auto own = named.find(part.name); own != named.end())
			e.objects = own->second;
		if (part.type == CircuitPart::Type::Wire)
			if (const auto own = pieces.find(part.name); own != pieces.end())
				e.objects.insert(e.objects.end(), own->second.begin(), own->second.end());
		pairs.emplace_back(e.from, e.to);
		ends.push_back(std::move(e));
	}
	pointCount = static_cast<int>(points.size());
	solver.Begin(points.size(), pairs);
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
// a set of linear equations.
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
	solver.Clear();
	volts.assign(n, 0.0);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (!values[i].connects)
			continue;
		const size_t a = ends[i].from, b = ends[i].to;
		const double conductance = 1.0 / OhmsOf(parts[i]);
		// The point of an island that counts as 0 V gives nothing to the others.
		if (island[a] != ends[i].from)
			solver.AddAt(ends[i].from, conductance);
		if (island[b] != ends[i].to)
			solver.AddAt(ends[i].to, conductance);
		if (island[a] != ends[i].from && island[b] != ends[i].to)
			solver.AddBetween(i, -conductance);
		if (parts[i].type == CircuitPart::Type::Source)   // pushes current from `from` to `to`
		{
			volts[a] -= conductance * parts[i].volts;
			volts[b] += conductance * parts[i].volts;
		}
	}
	for (size_t i = 0; i < n; ++i)
		if (island[i] == static_cast<int>(i))
		{
			solver.AddAt(static_cast<int>(i), 1.0);
			volts[i] = 0.0;
		}
	solver.Solve(volts);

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
