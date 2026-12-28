#include "HeatRule.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

using namespace ZNSim;

namespace
{
	constexpr float kHeat = 4186.0f;        // J to warm a litre by a degree
	constexpr float kPi = 3.14159265f;
	constexpr float kPiece = 0.1f;          // m of pipe that is taken to be equally warm
	constexpr float kPipeLoss = 10.0f;      // W/m2 per degree, from a bare pipe to the air
	constexpr float kBasinLoss = 50.0f;     // the same from open water, most of it by evaporation
	constexpr float kHeaterHours = 3.0f;    // insulated
	constexpr float kTankHours = 60.0f;     // the same, much larger
	constexpr float kTankSlack = 3.0f;      // degrees that a tank may cool down before it is heated again
	constexpr float kStart = 0.03f;         // l/s, from where on a heater notices that water is drawn
	constexpr float kEnoughPower = 0.5f;    // of what a machine is made for. Below, it stands still
	constexpr int   kCoolEvery = 24;        // steps: cooling is slow
}

void HeatRule::Begin(World& world)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	std::vector<PipeFlow>& flows = world.GetPipeFlows();
	const float air = world.GetEnvironment().air;
	std::map<std::string, int> points;
	const auto number = [&](const std::string& point) {
		return point.empty() ? -1 : points.emplace(point, static_cast<int>(points.size())).first->second;
	};
	ends.clear();
	for (size_t i = 0; i < parts.size(); ++i)
	{
		const PipePart& part = parts[i];
		Ends e;
		e.from = number(part.from);
		e.to = number(part.to);
		flows[i].degrees = part.keeps ? part.degrees : air;   // nobody used any water for a long time
		if (part.type == PipePart::Type::Pipe && !part.drain)
		{
			float length = 0.0f;
			for (size_t k = 1; k < part.path.size(); ++k)
				length += (part.path[k] - part.path[k - 1]).Length();
			const int pieces = (std::max)(static_cast<int>(std::lround(length / kPiece)), 1);
			flows[i].along.assign(pieces, air);
			e.cell = 1000.0f * kPi * part.radius * part.radius * length / pieces;
		}
		for (const std::string& name : part.runs)
			for (size_t k = 0; k < world.GetObjects().size(); ++k)
				if (world.GetObjects()[k].name == name)
					e.runs.push_back(static_cast<int>(k));
		for (const PipePart::Ring& ring : part.rings)
		{
			float square = 0.0f;
			for (const float radius : ring.radii)
				square += radius * radius / ring.radii.size();
			e.areas.push_back(kPi * square);
		}
		ends.push_back(std::move(e));
	}
	degrees.assign(points.size(), air);
	held.assign(parts.size(), 0.0f);
	for (size_t i = 0; i < parts.size(); ++i)
		held[i] = flows[i].held;
	steps = 0;
}

// How warm the water is that arrives at every point. Where none does, it stays as it was.
void HeatRule::Mix(const World& world)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	const std::vector<PipeFlow>& flows = world.GetPipeFlows();
	liters.assign(degrees.size(), 0.0f);
	warmth.assign(degrees.size(), 0.0f);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		const float flow = flows[i].liters;
		const bool heater = parts[i].type == PipePart::Type::Heater;
		if (flow == 0.0f || (!heater && flows[i].along.empty()))
			continue;
		const int point = flow > 0.0f ? ends[i].to : ends[i].from;
		liters[point] += std::fabs(flow);
		warmth[point] += std::fabs(flow) * (heater ? flows[i].degrees : flow > 0.0f ? flows[i].along.back() : flows[i].along.front());
	}
	for (size_t i = 0; i < degrees.size(); ++i)
		if (liters[i] > 0.0f)
			degrees[i] = warmth[i] / liters[i];
	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].type == PipePart::Type::Main)
			degrees[ends[i].to] = parts[i].degrees;
}

void HeatRule::Heat(World& world, size_t part, float dt)
{
	const PipePart& heater = world.GetPlumbing()[part];
	PipeFlow& flow = world.GetPipeFlows()[part];
	const bool cold = flow.degrees < heater.degrees - (flow.watts > 0.0f ? 0.05f : kTankSlack);
	const bool wanted = !world.IsControlOn(heater.control) && (heater.keeps ? cold : std::fabs(flow.liters) >= kStart);
	bool running = wanted;
	for (const int object : ends[part].runs)
		running = running && world.GetObjects()[object].power >= kEnoughPower;
	for (const std::string& name : heater.runs)
		world.SetControl(name, wanted);

	const float in = degrees[flow.liters > 0.0f ? ends[part].from : ends[part].to];
	flow.degrees += (in - flow.degrees) * (std::min)(std::fabs(flow.liters) * dt / heater.liters, 1.0f);
	const float missing = (heater.degrees - flow.degrees) * kHeat * heater.liters / dt;
	flow.watts = running ? std::clamp(missing, 0.0f, heater.watts) : 0.0f;
	flow.degrees += flow.watts * dt / (kHeat * heater.liters);
	flow.joules += static_cast<double>(flow.watts) * dt;
}

void HeatRule::Cool(World& world, float seconds)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	const float air = world.GetEnvironment().air;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		PipeFlow& flow = world.GetPipeFlows()[i];
		if (!flow.along.empty())
		{
			// Surface through which it leaves / water that has it: 2 / radius.
			const float part = 1.0f - std::exp(-seconds * 2.0f * kPipeLoss / (1000.0f * kHeat * parts[i].radius));
			for (float& d : flow.along)
				d += (air - d) * part;
		}
		else if (parts[i].type == PipePart::Type::Heater)
			flow.degrees += (air - flow.degrees) * (1.0f - std::exp(-seconds / (3600.0f * (parts[i].keeps ? kTankHours : kHeaterHours))));
		else if (parts[i].type == PipePart::Type::Basin && flow.held > 0.0f)
		{
			size_t ring = 0;
			while (ring + 1 < ends[i].areas.size() && parts[i].rings[ring].height < flow.depth)
				++ring;
			flow.degrees += (air - flow.degrees) * (1.0f - std::exp(-seconds * kBasinLoss * ends[i].areas[ring] / (kHeat * flow.held)));
		}
	}
}

void HeatRule::Step(World& world, float dt)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	std::vector<PipeFlow>& flows = world.GetPipeFlows();
	Mix(world);

	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type == PipePart::Type::Heater)
			Heat(world, i, dt);
		std::vector<float>& along = flows[i].along;
		if (along.empty() || flows[i].liters == 0.0f)
			continue;
		// Every piece gets some of the one before it.
		const float moved = std::fabs(flows[i].liters) * dt / ends[i].cell;
		const int   times = static_cast<int>(std::ceil(moved));
		const float share = moved / times;
		const float in = degrees[flows[i].liters > 0.0f ? ends[i].from : ends[i].to];
		for (int n = 0; n < times; ++n)
			if (flows[i].liters > 0.0f)
			{
				for (size_t k = along.size(); k-- > 1;)
					along[k] += (along[k - 1] - along[k]) * share;
				along.front() += (in - along.front()) * share;
			}
			else
			{
				for (size_t k = 0; k + 1 < along.size(); ++k)
					along[k] += (along[k + 1] - along[k]) * share;
				along.back() += (in - along.back()) * share;
			}
	}

	// What falls into the basins.
	liters.assign(degrees.size(), 0.0f);
	warmth.assign(degrees.size(), 0.0f);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type != PipePart::Type::Tap && parts[i].type != PipePart::Type::Cistern)
			continue;
		flows[i].degrees = degrees[ends[i].from];
		const float weight = (std::max)(flows[i].liters, 1e-6f);   // a flush comes when nothing flows into the cistern yet
		liters[ends[i].to] += weight;
		warmth[ends[i].to] += weight * flows[i].degrees;
	}
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type != PipePart::Type::Basin)
			continue;
		const float in = (std::max)(flows[i].held + flows[i].liters * dt - held[i], 0.0f);
		if (in > 0.0f && liters[ends[i].from] > 0.0f)
			flows[i].degrees += (warmth[ends[i].from] / liters[ends[i].from] - flows[i].degrees) * in / (held[i] + in);
		held[i] = flows[i].held;
	}
	if (++steps % kCoolEvery == 0)
		Cool(world, kCoolEvery * dt);
}
