#include "VolumeRule.h"
#include "ZNFramework/Simulation/ShapeMath.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace ZNSim;

namespace
{
	constexpr float kPi = 3.14159265f;

	// What surrounds a point.
	struct Medium
	{
		ZNVector3 gravity;
		float     density = 0.0f;
		float     viscosity = 0.0f;
	};

	struct Region
	{
		const Volume*  volume;
		const Surface* surface;
	};

	// How much of a small box is inside the volume, 0..1. `edges` are its half edges as vectors.
	// Changes gradually as the box crosses the surface, so that floating objects do not jitter.
	float InsidePart(const Region& region, const ZNVector3& centre, const ZNVector3 (&edges)[3])
	{
		const Volume& volume = *region.volume;
		const ZNVector3 p = ToLocal(volume.pose, centre - volume.pose.position);
		ZNVector3 reach;
		for (const ZNVector3& edge : edges)
		{
			const ZNVector3 e = ToLocal(volume.pose, edge);
			reach += ZNVector3(std::fabs(e.x), std::fabs(e.y), std::fabs(e.z));
		}
		if (volume.shape.type == Shape::Type::Box)
		{
			const auto overlap = [](float middle, float half, float limit, float raised = 0.0f) {
				return std::clamp(((std::min)(middle + half, limit + raised) - (std::max)(middle - half, -limit)) / (2.0f * half), 0.0f, 1.0f);
			};
			return overlap(p.x, reach.x, volume.shape.halfExtents.x) * overlap(p.y, reach.y, volume.shape.halfExtents.y, region.surface->At(p.x, p.z, volume.shape.halfExtents))
				* overlap(p.z, reach.z, volume.shape.halfExtents.z);
		}
		const float half = (reach.x + reach.y + reach.z) / 3.0f;
		return std::clamp(0.5f - Distance(volume.shape, p) / (2.0f * half), 0.0f, 1.0f);
	}

	// Forces and drag on one object, for the coming step.
	void Apply(Object& object, const Environment& environment, const std::vector<Region>& regions, float dt)
	{
		// Cut the object into small boxes and look at what surrounds each. A ball looks the same however
		// it has turned, so its boxes do not turn along: that would only add noise.
		constexpr int kCuts = 6;
		const bool ball = object.shape.type == Shape::Type::Sphere;
		const ZNVector3 extents = Extents(object.shape);
		const auto turned = [&](const ZNVector3& v) { return ball ? v : object.pose.rotation.Rotate(v); };
		const ZNVector3 edges[3] = { turned(ZNVector3(extents.x / kCuts, 0, 0)), turned(ZNVector3(0, extents.y / kCuts, 0)),
			turned(ZNVector3(0, 0, extents.z / kCuts)) };

		int count = 0;
		float density = 0.0f, viscosity = 0.0f;   // of the medium, averaged over the object
		ZNVector3 force, torque;                  // per volume of the object
		for (int i = 0; i < kCuts * kCuts * kCuts; ++i)
		{
			const auto along = [&](int k) { return static_cast<float>(2 * k + 1 - kCuts); };
			const float x = along(i % kCuts), y = along(i / kCuts % kCuts), z = along(i / (kCuts * kCuts));
			if (object.shape.type != Shape::Type::Box
				&& Distance(object.shape, ZNVector3(x * extents.x, y * extents.y, z * extents.z) * (1.0f / kCuts)) > 0.0f)
				continue;
			const ZNVector3 arm = edges[0] * x + edges[1] * y + edges[2] * z;

			Medium here{ environment.gravity };
			for (const Region& region : regions)
			{
				const Volume* volume = region.volume;
				const float part = InsidePart(region, object.pose.position + arm, edges);
				if (volume->gravity)   here.gravity   += (*volume->gravity - here.gravity) * part;
				if (volume->density)   here.density   += (*volume->density - here.density) * part;
				if (volume->viscosity) here.viscosity += (*volume->viscosity - here.viscosity) * part;
			}
			// PhysicsRule already applies the environment's gravity. A medium presses upwards, against
			// the gravity it is in, with the weight of what it had to make room for.
			const ZNVector3 push = (here.gravity - environment.gravity) * object.density - here.gravity * here.density;
			force += push;
			torque += ZNVector3::Cross(arm, push);
			density += here.density;
			viscosity += here.viscosity;
			++count;
		}
		const float size = VolumeOf(object.shape);
		object.force += force * (size / count);
		object.torque += torque * (size / count);
		density /= count;
		viscosity /= count;
		if (density <= 0.0f && viscosity <= 0.0f)
			return;

		// Drag: pushing the medium aside (grows with the square of the speed) plus its stickiness (grows
		// with the speed). Exact for the measured case, a ball; others count as a box or an equal ball.
		const float mass = object.density * size;
		const float radius = std::cbrt(size * 3.0f / (4.0f * kPi));
		const float inertia = 0.4f * mass * radius * radius;
		const float speed = object.velocity.Length();
		float resistance = 0.47f * kPi * radius * radius;   // drag coefficient times the area that faces the way it goes
		if (!ball && speed > 0.0f)
		{
			const ZNVector3 way = object.velocity * (1.0f / speed);
			const auto facing = [&](const ZNVector3& axis, float area) { return std::fabs(ZNVector3::Dot(way, object.pose.rotation.Rotate(axis))) * area; };
			resistance = 1.05f * 4.0f * (facing(ZNVector3(1, 0, 0), extents.y * extents.z) + facing(ZNVector3(0, 1, 0), extents.x * extents.z)
				+ facing(ZNVector3(0, 0, 1), extents.x * extents.y));
		}
		const float slowing = (0.5f * density * resistance * speed + 6.0f * kPi * viscosity * radius) / mass;
		// A turning ball only rubs against the medium; anything with corners has to push it around.
		const float turning = ((ball ? 0.005f : 1.0f) * density * std::pow(radius, 5.0f) * object.spin.Length()
			+ 8.0f * kPi * viscosity * radius * radius * radius) / inertia;
		// Written so that a step never overshoots a standstill, however strong the drag is.
		object.drag += slowing / (1.0f + slowing * dt);
		object.spinDrag += turning / (1.0f + turning * dt);
	}
}

void VolumeRule::Step(World& world, float dt)
{
	const std::vector<Volume>& volumes = world.GetVolumes();
	std::vector<Region> touched;
	for (Object& object : world.GetObjects())
	{
		if (!object.moves)
			continue;
		touched.clear();
		for (size_t i = 0; i < volumes.size(); ++i)
		{
			const Volume& volume = volumes[i];
			const Surface& surface = world.GetSurfaces()[i];
			// Waves can reach up by as much as the water is deep.
			const float reach = Extents(object.shape).Length() + (surface.height.empty() ? 0.0f : 2.0f * volume.shape.halfExtents.y);
			if (volume.on && Distance(volume.shape, ToLocal(volume.pose, object.pose.position - volume.pose.position)) < reach)
				touched.push_back({ &volume, &surface });
		}
		if (!touched.empty())
			Apply(object, world.GetEnvironment(), touched, dt);
	}
}
