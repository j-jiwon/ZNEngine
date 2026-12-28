#include "WaveRule.h"
#include "ZNFramework/Simulation/ShapeMath.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>

using namespace ZNSim;

namespace
{
	constexpr float kPi = 3.14159265f;
	constexpr float kCalming = 0.35f;   // part of the motion lost per second, besides stickiness

	// The grid of one volume in the world.
	struct Grid
	{
		int   countX, countZ;
		float left, front, stepX, stepZ;   // position of the first point, and between points
		float bottom, top;                // of the resting water

		Grid(const Volume& volume, const Surface& surface)
			: countX(surface.countX), countZ(surface.countZ)
		{
			const ZNVector3 half = volume.shape.halfExtents, middle = volume.pose.position;
			left = middle.x - half.x;
			front = middle.z - half.z;
			stepX = 2.0f * half.x / (countX - 1);
			stepZ = 2.0f * half.z / (countZ - 1);
			bottom = middle.y - half.y;
			top = middle.y + half.y;
		}
	};

	// Calls visit(index, x, z) for the grid points under or over a box around `centre`.
	template <class Visit>
	void ForPointsNear(const Grid& grid, const ZNVector3& centre, float reach, Visit visit)
	{
		const int x0 = (std::max)(0, static_cast<int>(std::ceil((centre.x - reach - grid.left) / grid.stepX)));
		const int x1 = (std::min)(grid.countX - 1, static_cast<int>(std::floor((centre.x + reach - grid.left) / grid.stepX)));
		const int z0 = (std::max)(0, static_cast<int>(std::ceil((centre.z - reach - grid.front) / grid.stepZ)));
		const int z1 = (std::min)(grid.countZ - 1, static_cast<int>(std::floor((centre.z + reach - grid.front) / grid.stepZ)));
		for (int z = z0; z <= z1; ++z)
			for (int x = x0; x <= x1; ++x)
				visit(static_cast<size_t>(z) * grid.countX + x, grid.left + x * grid.stepX, grid.front + z * grid.stepZ);
	}

	// Adds the water that an object takes the place of. What is deep down counts less: it hardly moves
	// the surface. Returns all of it, m3. Measured from the resting level: from the waves, a wave would
	// push itself up on whatever floats there.
	float AddPushed(const Object& object, const Grid& grid, std::vector<float>& pushed)
	{
		constexpr int kLayers = 10;
		const float reach = Extents(object.shape).Length();
		const float layer = 2.0f * reach / kLayers;
		const float blur = 0.5f * (std::max)({ grid.stepX, grid.stepZ, layer });   // no jumps as it moves over the grid
		const ZNVector3 centre = object.pose.position;
		if (centre.y - reach > grid.top || centre.y + reach < grid.bottom)
			return 0.0f;

		float sum = 0.0f;
		ForPointsNear(grid, centre, reach + blur, [&](size_t index, float x, float z) {
			for (int i = 0; i < kLayers; ++i)
			{
				const float y = centre.y - reach + (i + 0.5f) * layer;
				const float wet = std::clamp(((std::min)(y + 0.5f * layer, grid.top) - (std::max)(y - 0.5f * layer, grid.bottom)) / layer, 0.0f, 1.0f);
				if (wet <= 0.0f)
					continue;
				const float distance = Distance(object.shape, ToLocal(object.pose, ZNVector3(x, y, z) - centre));
				const float part = std::clamp(0.5f - 0.5f * distance / blur, 0.0f, 1.0f) * wet * layer;
				pushed[index] += part * std::exp(-(std::max)(0.0f, grid.top - y) / (2.0f * reach));
				sum += part;
			}
		});
		return sum * grid.stepX * grid.stepZ;
	}
}

void WaveRule::Begin(World& world)
{
	const std::vector<Volume>& volumes = world.GetVolumes();
	waters.assign(volumes.size(), Water());
	for (size_t i = 0; i < volumes.size(); ++i)
	{
		const Volume& volume = volumes[i];
		if (!volume.waves || volume.shape.type != Shape::Type::Box)
			continue;
		Surface& surface = world.GetSurfaces()[i];
		surface.countX = (std::max)(3, static_cast<int>(std::lround(2.0f * volume.shape.halfExtents.x / *volume.waves)) + 1);
		surface.countZ = (std::max)(3, static_cast<int>(std::lround(2.0f * volume.shape.halfExtents.z / *volume.waves)) + 1);
		const size_t count = static_cast<size_t>(surface.countX) * surface.countZ;
		surface.height.assign(count, 0.0f);
		surface.previousHeight = surface.height;

		Water& water = waters[i];
		water.speed.assign(count, 0.0f);
		water.pushed.assign(count, 0.0f);
		water.open.assign(count, 1);
		const Grid grid(volume, surface);
		for (const Object& object : world.GetObjects())
		{
			if (!object.solid || object.moves || object.carried || object.walk || object.shape.type == Shape::Type::Mesh)
				continue;
			// Thin walls between two points still count.
			const float margin = 0.4f * (std::max)(grid.stepX, grid.stepZ);
			ForPointsNear(grid, object.pose.position, Extents(object.shape).Length() + margin, [&](size_t index, float x, float z) {
				if (Distance(object.shape, ToLocal(object.pose, ZNVector3(x, grid.top, z) - object.pose.position)) < margin)
					water.open[index] = 0;
			});
		}
	}
}

void WaveRule::Step(World& world, float dt)
{
	for (size_t i = 0; i < waters.size(); ++i)
	{
		const Volume& volume = world.GetVolumes()[i];
		Surface& surface = world.GetSurfaces()[i];
		Water& water = waters[i];
		const size_t count = surface.height.size();
		if (count == 0)
			continue;
		if (!volume.on)
		{
			if (water.running)
			{
				std::fill(surface.height.begin(), surface.height.end(), 0.0f);
				surface.previousHeight = surface.height;
				std::fill(water.speed.begin(), water.speed.end(), 0.0f);
				water.running = false;
			}
			continue;
		}
		surface.previousHeight = surface.height;

		const Grid grid(volume, surface);
		const int countX = grid.countX, countZ = grid.countZ;
		float* const height = surface.height.data();
		float* const speed = water.speed.data();
		const char* const open = water.open.data();

		// 1. Objects push the water aside: it rises where they come in and falls where they leave.
		float displaced = 0.0f;
		scratch.assign(count, 0.0f);
		for (const Object& object : world.GetObjects())
			if (object.solid && !object.hidden && (object.moves || object.carried || object.walk) && object.shape.type != Shape::Type::Mesh)
				displaced += AddPushed(object, grid, scratch);
		if (water.running)   // else: what is in it already had made room
			for (size_t k = 0; k < count; ++k)
				if (open[k])
					height[k] += scratch[k] - water.pushed[k];
		water.pushed.swap(scratch);
		water.running = true;

		// 2. Waves: every point is pulled towards its neighbours. The longest wave that fits sets the pace.
		const float gravity = (volume.gravity ? *volume.gravity : world.GetEnvironment().gravity).Length();
		const float depth = grid.top - grid.bottom;
		const float longest = 4.0f * (std::max)(volume.shape.halfExtents.x, volume.shape.halfExtents.z);
		const float paceSq = gravity * longest / (2.0f * kPi) * std::tanh(2.0f * kPi * depth / longest);
		float pullX = paceSq * dt / (grid.stepX * grid.stepX), pullZ = paceSq * dt / (grid.stepZ * grid.stepZ);
		const float tooFast = (pullX + pullZ) * dt / 0.5f;   // a wave may not skip points
		if (tooFast > 1.0f)
		{
			pullX /= tooFast;
			pullZ /= tooFast;
		}
		// Stickiness evens out the motion of neighbours. A little is always there, against jagged waves.
		const float sticky = volume.density && *volume.density > 0.0f ? volume.viscosity.value_or(0.0f) / *volume.density : 0.0f;
		const float evening = std::clamp(2.0f * sticky * dt / (grid.stepX * grid.stepZ), 0.01f, 0.2f);
		const float keep = std::exp(-kCalming * dt);

		scratch.assign(speed, speed + count);
		for (int z = 0; z < countZ; ++z)
			for (int x = 0; x < countX; ++x)
			{
				const size_t k = static_cast<size_t>(z) * countX + x;
				if (!open[k])
					continue;
				float pull = 0.0f, even = 0.0f;
				const auto neighbour = [&](bool inside, size_t n, float strength) {
					if (!inside || !open[n])
						return;   // a wall: the wave comes back
					pull += strength * (height[n] - height[k]);
					even += scratch[n] - scratch[k];
				};
				neighbour(x > 0, k - 1, pullX);
				neighbour(x < countX - 1, k + 1, pullX);
				neighbour(z > 0, k - countX, pullZ);
				neighbour(z < countZ - 1, k + countX, pullZ);
				speed[k] = (scratch[k] + pull + evening * even) * keep;
			}

		// 3. Move, no steeper than water can stand and never below the bottom.
		const float limit = 0.8f * depth;
		const float steepest = 0.7f * (std::min)(grid.stepX, grid.stepZ);
		for (size_t k = 0; k < count; ++k)
			if (open[k])
				height[k] += speed[k] * dt;
		scratch.assign(height, height + count);
		float sum = 0.0f;
		int openCount = 0;
		for (int z = 0; z < countZ; ++z)
			for (int x = 0; x < countX; ++x)
			{
				const size_t k = static_cast<size_t>(z) * countX + x;
				float around = 0.0f;
				int neighbours = 0;
				const auto neighbour = [&](bool inside, size_t n) {
					if (inside && (open[n] || !open[k]))
					{
						around += scratch[n];
						++neighbours;
					}
				};
				neighbour(x > 0, k - 1);
				neighbour(x < countX - 1, k + 1);
				neighbour(z > 0, k - countX);
				neighbour(z < countZ - 1, k + countX);
				const float level = neighbours ? around / neighbours : scratch[k];
				if (!open[k])
				{
					height[k] = level;   // only for looks: continues the surface into the wall
					continue;
				}
				height[k] = std::clamp(std::clamp(scratch[k], level - steepest, level + steepest), -limit, limit);
				sum += height[k];
				++openCount;
			}

		// 4. No water is lost: on average it stands as high as what is in it makes it.
		if (openCount == 0)
			continue;
		const float error = displaced / (openCount * grid.stepX * grid.stepZ) - sum / openCount;
		for (size_t k = 0; k < count; ++k)
			if (open[k])
				height[k] += error;
	}
}
