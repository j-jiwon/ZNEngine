#include "VolumeRule.h"
#include "World.h"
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

	ZNVector3 Extents(const Shape& shape)
	{
		switch (shape.type)
		{
		case Shape::Type::Box:      return shape.halfExtents;
		case Shape::Type::Capsule:  return ZNVector3(shape.halfLength + shape.radius, shape.radius, shape.radius);
		case Shape::Type::Cylinder: return ZNVector3(shape.radius, shape.halfLength, shape.radius);
		default:                    return ZNVector3(shape.radius, shape.radius, shape.radius);
		}
	}

	float VolumeOf(const Shape& shape)
	{
		const float r = shape.radius;
		switch (shape.type)
		{
		case Shape::Type::Box:      return 8.0f * shape.halfExtents.x * shape.halfExtents.y * shape.halfExtents.z;
		case Shape::Type::Capsule:  return kPi * r * r * (2.0f * shape.halfLength + 4.0f / 3.0f * r);
		case Shape::Type::Cylinder: return kPi * r * r * 2.0f * shape.halfLength;
		default:                    return 4.0f / 3.0f * kPi * r * r * r;
		}
	}

	// From a point in the shape's own frame to its surface, negative inside.
	float Distance(const Shape& shape, const ZNVector3& p)
	{
		switch (shape.type)
		{
		case Shape::Type::Box:
		{
			const ZNVector3 d(std::fabs(p.x) - shape.halfExtents.x, std::fabs(p.y) - shape.halfExtents.y, std::fabs(p.z) - shape.halfExtents.z);
			const ZNVector3 out((std::max)(d.x, 0.0f), (std::max)(d.y, 0.0f), (std::max)(d.z, 0.0f));
			return out.Length() + (std::min)(0.0f, (std::max)({ d.x, d.y, d.z }));
		}
		case Shape::Type::Capsule:
			return ZNVector3(p.x - std::clamp(p.x, -shape.halfLength, shape.halfLength), p.y, p.z).Length() - shape.radius;
		case Shape::Type::Cylinder:
		{
			const float side = std::sqrt(p.x * p.x + p.z * p.z) - shape.radius, end = std::fabs(p.y) - shape.halfLength;
			const float outSide = (std::max)(side, 0.0f), outEnd = (std::max)(end, 0.0f);
			return std::sqrt(outSide * outSide + outEnd * outEnd) + (std::min)(0.0f, (std::max)(side, end));
		}
		default:
			return p.Length() - shape.radius;
		}
	}

	ZNVector3 ToLocal(const Volume& volume, const ZNVector3& direction)
	{
		const ZNQuaternion& q = volume.pose.rotation;
		return ZNQuaternion(-q.x, -q.y, -q.z, q.w).Rotate(direction);
	}

	// How much of a small box is inside the volume, 0..1. `edges` are its half edges as vectors.
	// Changes gradually as the box crosses the surface, so that floating objects do not jitter.
	float InsidePart(const Volume& volume, const ZNVector3& centre, const ZNVector3 (&edges)[3])
	{
		const ZNVector3 p = ToLocal(volume, centre - volume.pose.position);
		ZNVector3 reach;
		for (const ZNVector3& edge : edges)
		{
			const ZNVector3 e = ToLocal(volume, edge);
			reach += ZNVector3(std::fabs(e.x), std::fabs(e.y), std::fabs(e.z));
		}
		if (volume.shape.type == Shape::Type::Box)
		{
			const auto overlap = [](float middle, float half, float limit) {
				return std::clamp(((std::min)(middle + half, limit) - (std::max)(middle - half, -limit)) / (2.0f * half), 0.0f, 1.0f);
			};
			return overlap(p.x, reach.x, volume.shape.halfExtents.x) * overlap(p.y, reach.y, volume.shape.halfExtents.y)
				* overlap(p.z, reach.z, volume.shape.halfExtents.z);
		}
		const float half = (reach.x + reach.y + reach.z) / 3.0f;
		return std::clamp(0.5f - Distance(volume.shape, p) / (2.0f * half), 0.0f, 1.0f);
	}

	// Forces and drag on one object, for the coming step.
	void Apply(Object& object, const Environment& environment, const std::vector<const Volume*>& volumes, float dt)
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
			for (const Volume* volume : volumes)
			{
				const float part = InsidePart(*volume, object.pose.position + arm, edges);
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
	std::vector<const Volume*> touched;
	for (Object& object : world.GetObjects())
	{
		if (!object.moves)
			continue;
		const float reach = Extents(object.shape).Length();
		touched.clear();
		for (const Volume& volume : world.GetVolumes())
			if (Distance(volume.shape, ToLocal(volume, object.pose.position - volume.pose.position)) < reach)
				touched.push_back(&volume);
		if (!touched.empty())
			Apply(object, world.GetEnvironment(), touched, dt);
	}
}
