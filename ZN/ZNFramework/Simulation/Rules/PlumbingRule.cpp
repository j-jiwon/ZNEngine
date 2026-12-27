#include "PlumbingRule.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <string>

using namespace ZNSim;

namespace
{
	constexpr double kDensity = 1000.0;     // kg/m3
	constexpr double kViscosity = 0.001;    // Pa s
	constexpr double kPi = 3.14159265358979;
	constexpr double kBar = 1e5;            // Pa
	constexpr double kLiter = 1e-3;         // m3
	constexpr double kRatedAt = 3.0 * kBar; // what the flow of a tap is given for
	constexpr double kPerBend = 0.9;        // times the pressure that the speed is worth
	constexpr double kNoReturn = 1e13;      // Pa s/m3. A tap lets no water in, however low the pressure
	constexpr float  kFlush = 1.5f;         // l/s out of a cistern
	constexpr float  kFloat = 0.05f;        // the last part of a cistern, over which its valve closes
	constexpr float  kDrainSpeed = 0.7f;    // m/s, usual for a drain with a slope of 1 or 2 %. It is never full

	constexpr float  kHole = 0.6f;          // a jet out of a hole is narrower than the hole
	constexpr float  kSiphonStart = 0.03f;  // m above the trap, from where on a toilet empties itself
	constexpr float  kSiphonEnd = 0.02f;    // m of water left when air gets in and stops that
	constexpr float  kSiphon = 2.4f;        // l/s
	constexpr float  kBowlShare = 0.35f;    // of what fills a cistern, runs into the bowl until that is done

	struct Loss
	{
		double pressure;   // Pa, used up on the way
		double slope;      // how fast that grows with the flow
	};

	// Smooth pipes: thick layers of water slide over each other while it is slow (Poiseuille), and
	// swirls use up much more once it is fast (Blasius).
	Loss InPipe(const PipePart& part, double length, double flow)
	{
		const double width = 2.0 * part.radius, area = kPi * part.radius * part.radius;
		const double slow = 128.0 * kViscosity * length / (kPi * width * width * width * width);
		const double size = std::fabs(flow), speed = size / area;
		const double worth = 0.5 * kDensity * speed * speed;
		const double reynolds = kDensity * speed * width / kViscosity;
		const double swirls = reynolds > 0.0 ? worth * length / width * 0.316 / std::pow(reynolds, 0.25) : 0.0;
		const double bends = worth * kPerBend * part.bends;
		Loss loss;
		if (swirls > slow * size)
			loss = { swirls + bends, (1.75 * swirls + 2.0 * bends) / size };
		else
			loss = { slow * size + bends, slow + (size > 0.0 ? 2.0 * bends / size : 0.0) };
		if (flow < 0.0)
			loss.pressure = -loss.pressure;
		return loss;
	}

	Loss InTap(const PipePart& part, double open, double flow)
	{
		if (flow < 0.0)
			return { kNoReturn * flow, kNoReturn };
		const double full = part.flow * kLiter * open;
		const double pressure = kRatedAt * (flow / full) * (flow / full);
		return { pressure, (std::max)(2.0 * pressure / (std::max)(flow, 1e-12), 0.001 * kRatedAt / full) };
	}

	// l/s through a round hole with this much water above it (Torricelli).
	float ThroughHole(float radius, float above, float gravity)
	{
		return above > 0.0f && gravity > 0.0f ? 1000.0f * kHole * static_cast<float>(kPi) * radius * radius * std::sqrt(2.0f * gravity * above) : 0.0f;
	}

	float DepthOf(const PipePart& basin, const std::vector<float>& liters, const std::vector<float>& areas, float held)
	{
		size_t ring = 0;
		while (ring + 1 < liters.size() && liters[ring] < held)
			++ring;
		const float below = ring ? basin.rings[ring - 1].height : 0.0f, height = basin.rings[ring].height - below;
		const float bottom = ring ? areas[ring - 1] : areas[0], more = areas[ring] - bottom;
		const float rest = (held - (ring ? liters[ring - 1] : 0.0f)) * 0.001f;   // m3 = bottom x + more x^2 / (2 height)
		const float root = std::sqrt((std::max)(bottom * bottom + 2.0f * more * rest / height, 0.0f));
		return below + (std::min)(2.0f * rest / (bottom + root), height);
	}

	bool CarriesPressure(const PipePart& part)
	{
		return part.type == PipePart::Type::Heater || (part.type == PipePart::Type::Pipe && !part.drain);
	}

	bool IsTap(const PipePart& part)
	{
		return part.type == PipePart::Type::Tap || part.type == PipePart::Type::Cistern;
	}
}

void PlumbingRule::Begin(World& world)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	std::map<std::string, int> points;
	const auto number = [&](const std::string& point) {
		return point.empty() ? -1 : points.emplace(point, static_cast<int>(points.size())).first->second;
	};
	ends.clear();
	for (const PipePart& part : parts)
	{
		Ends e;
		e.from = number(part.from);
		e.to = number(part.to);
		for (size_t i = 1; i < part.path.size(); ++i)
			e.length += (part.path[i] - part.path[i - 1]).Length();
		ends.push_back(e);
	}

	const size_t count = points.size();
	bowls.assign(parts.size(), {});
	basinAt.assign(count, -1);
	caught.assign(parts.size(), 0.0f);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type != PipePart::Type::Basin)
			continue;
		basinAt[ends[i].from] = static_cast<int>(i);
		Bowl& bowl = bowls[i];
		for (const PipePart::Ring& ring : parts[i].rings)
		{
			float area = 0.0f;
			const size_t n = ring.radii.size();
			if (n < 3)
				area = static_cast<float>(kPi) * ring.radii[0] * ring.radii[0];
			else
				for (size_t k = 0; k < n; ++k)
					area += 0.5f * ring.radii[k] * ring.radii[(k + 1) % n] * static_cast<float>(std::sin(2.0 * kPi / n));
			const float below = bowl.areas.empty() ? 0.0f : parts[i].rings[bowl.areas.size() - 1].height;
			const float before = bowl.areas.empty() ? area : bowl.areas.back();
			bowl.liters.push_back((bowl.liters.empty() ? 0.0f : bowl.liters.back()) + 500.0f * (area + before) * (ring.height - below));
			bowl.areas.push_back(area);
		}
		// A toilet starts with water in it.
		if (parts[i].trap > 0.0f)
		{
			PipeFlow& flow = world.GetPipeFlows()[i];
			while (flow.depth < parts[i].trap - 1e-4f && flow.held < bowl.liters.back())
			{
				flow.held += 0.001f;
				flow.depth = DepthOf(parts[i], bowl.liters, bowl.areas, flow.held);
			}
		}
	}

	heights.assign(count, 0.0);
	supplied.assign(count, 0);
	ways.assign(count, {});
	std::deque<int> reached;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type == PipePart::Type::Pipe || parts[i].type == PipePart::Type::Heater)
		{
			heights[ends[i].from] = parts[i].path.front().y;
			heights[ends[i].to] = parts[i].path.back().y;
			supplied[ends[i].from] = supplied[ends[i].to] = !parts[i].drain;
		}
		else if (parts[i].type == PipePart::Type::Sewer)
			reached.push_back(ends[i].from);
	}

	// Waste water takes the shortest way to a sewer.
	std::vector<char> known(count, 0);
	for (const int point : reached)
		known[point] = 1;
	while (!reached.empty())
	{
		const int point = reached.front();
		reached.pop_front();
		for (size_t i = 0; i < parts.size(); ++i)
		{
			if (parts[i].type != PipePart::Type::Pipe || !parts[i].drain || (ends[i].from != point && ends[i].to != point))
				continue;
			const int other = ends[i].from == point ? ends[i].to : ends[i].from;
			if (known[other])
				continue;
			known[other] = 1;
			ways[other] = { static_cast<int>(i), point, ends[i].to == point ? 1.0f : -1.0f };
			reached.push_back(other);
		}
	}

	flows.assign(parts.size(), 0.0);
	pressures.assign(count, 0.0);
	open.clear();
	Solve(world);
}

void PlumbingRule::Drain(World& world, size_t point, double flow)
{
	for (; ways[point].part >= 0; point = ways[point].next)
		world.GetPipeFlows()[ways[point].part].liters += static_cast<float>(flow) * ways[point].sign;
}

// Water falls into a basin, and some of what is in it leaves.
void PlumbingRule::Fill(World& world, size_t part, float in, float dt)
{
	const PipePart& basin = world.GetPlumbing()[part];
	PipeFlow& flow = world.GetPipeFlows()[part];
	const float gravity = -world.GetEnvironment().gravity.y;
	flow.held += in * dt;
	float out = 0.0f;
	if (basin.trap > 0.0f)
	{
		flow.sucking = gravity > 0.0f && (flow.sucking ? flow.depth > kSiphonEnd : flow.depth > basin.trap + kSiphonStart);
		if (flow.sucking)
			out = kSiphon;
		else if (flow.depth > basin.trap && gravity > 0.0f)
			out = 0.5f * kSiphon * std::pow((flow.depth - basin.trap) / kSiphonStart, 1.5f);
	}
	else
	{
		if (world.IsControlOn(basin.control))
			out = ThroughHole(basin.outlet, flow.depth, gravity);
		if (basin.overflow > 0.0f)
			out += ThroughHole(basin.outlet, flow.depth - basin.overflow, gravity);
	}
	out = (std::min)(out, flow.held / dt);
	out = (std::max)(out, (flow.held - bowls[part].liters.back()) / dt);   // the floor stays dry
	flow.held = (std::max)(flow.held - out * dt, 0.0f);
	flow.depth = flow.held > 0.0f ? DepthOf(basin, bowls[part].liters, bowls[part].areas, flow.held) : 0.0f;
	flow.liters = out;
	if (out > 0.0f)
		Drain(world, ends[part].to, out);
}

void PlumbingRule::Step(World& world, float dt)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	std::vector<PipeFlow>& state = world.GetPipeFlows();
	Solve(world);

	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].type == PipePart::Type::Pipe && parts[i].drain)
			state[i].liters = 0.0f;
	std::fill(caught.begin(), caught.end(), 0.0f);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (!IsTap(parts[i]))
			continue;
		const int basin = basinAt[ends[i].to];
		float used = state[i].liters;
		if (parts[i].type == PipePart::Type::Cistern)
		{
			const float share = basin >= 0 && parts[basin].trap > 0.0f ? kBowlShare * used : 0.0f;
			state[i].level = (std::min)(state[i].level + (used - share) * dt / parts[i].liters, 1.0f);
			used = 0.0f;
			if (share > 0.0f)
				caught[basin] += share;
			if (world.IsControlOn(parts[i].control))
			{
				used = (std::min)(kFlush, state[i].level * parts[i].liters / dt);
				state[i].level -= used * dt / parts[i].liters;
				if (basin >= 0)
					caught[basin] += used;
				if (state[i].level <= 1e-4f)
					world.SetControl(parts[i].control, false);
			}
		}
		else if (basin >= 0)
			caught[basin] += used;
		if (used > 0.0f && basin < 0)
			Drain(world, ends[i].to, used);
	}
	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].type == PipePart::Type::Basin)
			Fill(world, i, caught[i], dt);

	for (size_t i = 0; i < parts.size(); ++i)
	{
		PipeFlow& flow = state[i];
		flow.total += std::fabs(flow.liters) * dt;
		if (parts[i].type != PipePart::Type::Pipe)
			continue;
		if (parts[i].drain)
			flow.speed = flow.liters > 0.0f ? kDrainSpeed : flow.liters < 0.0f ? -kDrainSpeed : 0.0f;
		else
			flow.speed = static_cast<float>(flow.liters * kLiter / (kPi * parts[i].radius * parts[i].radius));
		flow.run += flow.speed * dt;
	}
}

// The water flowing into every point also has to leave it, which gives one equation per point for its
// pressure. How much a pipe lets through is not proportional to the pressure, so this starts from the
// flows of the last step, solves for small changes, and repeats until nothing changes.
void PlumbingRule::Solve(World& world)
{
	const std::vector<PipePart>& parts = world.GetPlumbing();
	std::vector<PipeFlow>& state = world.GetPipeFlows();
	const double weight = -kDensity * world.GetEnvironment().gravity.y;   // Pa per metre of height

	std::vector<double> now(parts.size() + 1, 0.0);
	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type == PipePart::Type::Main)
			now[i] = parts[i].bar;
		else if (parts[i].type == PipePart::Type::Tap)
			now[i] = world.IsControlOn(parts[i].control) ? 1.0 : 0.0;
		else if (parts[i].type == PipePart::Type::Cistern && state[i].level < 1.0f)
			now[i] = std::clamp((1.0f - state[i].level) / kFloat, 0.05f, 1.0f);
	}
	now.back() = weight;
	if (now == open)
		return;
	open = now;

	const size_t n = pressures.size();
	std::vector<char> fixed(n, 0);
	for (size_t i = 0; i < n; ++i)
		if (!supplied[i])
			fixed[i] = 1;
	for (size_t i = 0; i < parts.size(); ++i)
		if (parts[i].type == PipePart::Type::Main)
		{
			fixed[ends[i].to] = 1;
			pressures[ends[i].to] = parts[i].bar * kBar + weight * heights[ends[i].to];
		}

	const auto lossOf = [&](size_t i) {
		return CarriesPressure(parts[i]) ? InPipe(parts[i], ends[i].length, flows[i]) : InTap(parts[i], open[i], flows[i]);
	};
	for (int round = 0; round < 100; ++round)
	{
		matrix.assign(n * n, 0.0);
		sums.assign(n, 0.0);
		for (size_t i = 0; i < parts.size(); ++i)
		{
			const bool pipe = CarriesPressure(parts[i]);
			if (!pipe && !(IsTap(parts[i]) && open[i] > 0.0))
				continue;
			const Loss loss = lossOf(i);
			const size_t a = ends[i].from;
			const double through = flows[i] - loss.pressure / loss.slope, ease = 1.0 / loss.slope;
			matrix[a * n + a] += ease;
			sums[a] -= through;
			if (pipe)
			{
				const size_t b = ends[i].to;
				matrix[b * n + b] += ease;
				matrix[a * n + b] -= ease;
				matrix[b * n + a] -= ease;
				sums[b] += through;
			}
			else
				sums[a] += ease * weight * parts[i].position.y;
		}
		for (size_t i = 0; i < n; ++i)
			if (fixed[i])
			{
				for (size_t k = 0; k < n; ++k)
				{
					if (!fixed[k])
						sums[k] -= matrix[k * n + i] * pressures[i];
					matrix[i * n + k] = matrix[k * n + i] = 0.0;
				}
				matrix[i * n + i] = 1.0;
				sums[i] = pressures[i];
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
				sums[row] -= factor * sums[i];
			}
		for (size_t i = n; i-- > 0;)
		{
			for (size_t k = i + 1; k < n; ++k)
				sums[i] -= matrix[i * n + k] * sums[k];
			sums[i] /= matrix[i * n + i];
		}
		pressures = sums;

		double change = 0.0;
		for (size_t i = 0; i < parts.size(); ++i)
		{
			const bool pipe = CarriesPressure(parts[i]);
			double flow = 0.0;
			if (pipe || (IsTap(parts[i]) && open[i] > 0.0))
			{
				const Loss loss = lossOf(i);
				const double beyond = pipe ? pressures[ends[i].to] : weight * parts[i].position.y;
				flow = flows[i] + (pressures[ends[i].from] - beyond - loss.pressure) / loss.slope;
			}
			change = (std::max)(change, std::fabs(flow - flows[i]));
			flows[i] = round < 30 ? flow : 0.5 * (flow + flows[i]);
		}
		if (change < 1e-9)
			break;
	}

	for (size_t i = 0; i < parts.size(); ++i)
	{
		if (parts[i].type == PipePart::Type::Pipe && parts[i].drain)
			continue;
		if (parts[i].type == PipePart::Type::Sewer || parts[i].type == PipePart::Type::Basin)
			continue;
		const int point = parts[i].type == PipePart::Type::Main ? ends[i].to : ends[i].from;
		state[i].bar = static_cast<float>((pressures[point] - weight * heights[point]) / kBar);
		// Below a drop a minute it is only what the calculation leaves over.
		const double liters = flows[i] / kLiter;
		state[i].liters = std::fabs(liters) < 1e-5 || (IsTap(parts[i]) && liters < 1e-4) ? 0.0f : static_cast<float>(liters);
	}
	for (size_t i = 0; i < parts.size(); ++i)   // a main gives what the pipes take from it
		if (parts[i].type == PipePart::Type::Main)
		{
			state[i].liters = 0.0f;
			for (size_t k = 0; k < parts.size(); ++k)
				if (CarriesPressure(parts[k]))
					state[i].liters += ends[k].from == ends[i].to ? state[k].liters : ends[k].to == ends[i].to ? -state[k].liters : 0.0f;
		}
}
