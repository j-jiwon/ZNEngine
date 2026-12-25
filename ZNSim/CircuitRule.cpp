#include "CircuitRule.h"
#include "World.h"
#include <map>
#include <string>

using namespace ZNSim;

namespace
{
	constexpr double kContactOhms = 0.01;   // of a closed switch

	bool Connects(const World& world, const CircuitPart& part)
	{
		return part.type != CircuitPart::Type::Switch || world.IsControlOn(part.control);
	}

	double OhmsOf(const CircuitPart& part)
	{
		switch (part.type)
		{
		case CircuitPart::Type::Switch: return kContactOhms;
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
		if (const Object* object = world.Find(part.name))
			e.object = static_cast<int>(object - world.GetObjects().data());
		ends.push_back(e);
	}
	pointCount = static_cast<int>(points.size());
	Solve(world);
}

void CircuitRule::Step(World& world, float dt)
{
	Solve(world);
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
		if (Connects(world, parts[i]))
			island[root(ends[i].from)] = root(ends[i].to);

	const size_t n = pointCount;
	matrix.assign(n * n, 0.0);
	volts.assign(n, 0.0);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (!Connects(world, parts[i]))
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
		const double amps = Connects(world, part) ? (across + pushed) / OhmsOf(part) : 0.0;
		flows[i].amps = static_cast<float>(amps);
		flows[i].volts = static_cast<float>(across);
		if (part.type == CircuitPart::Type::Load && ends[i].object >= 0)
			world.GetObjects()[ends[i].object].power = static_cast<float>(across * amps / part.watts);
	}
}
