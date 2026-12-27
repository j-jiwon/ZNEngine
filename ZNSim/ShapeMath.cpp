#include "ShapeMath.h"
#include <algorithm>
#include <cmath>

using namespace ZNSim;

namespace
{
	constexpr float kPi = 3.14159265f;
	constexpr float kThick = 100.0f;   // kg/m3, from which on something carries: no gas does
}

ZNVector3 ZNSim::Extents(const Shape& shape)
{
	switch (shape.type)
	{
	case Shape::Type::Box:      return shape.halfExtents;
	case Shape::Type::Capsule:  return ZNVector3(shape.halfLength + shape.radius, shape.radius, shape.radius);
	case Shape::Type::Cylinder: return ZNVector3(shape.radius, shape.halfLength, shape.radius);
	default:                    return ZNVector3(shape.radius, shape.radius, shape.radius);
	}
}

float ZNSim::VolumeOf(const Shape& shape)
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

float ZNSim::Distance(const Shape& shape, const ZNVector3& p)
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

float ZNSim::Distance(const Volume& volume, const Surface& surface, const ZNVector3& point)
{
	const ZNVector3 p = ToLocal(volume.pose, point - volume.pose.position);
	if (surface.height.empty())
		return Distance(volume.shape, p);
	const ZNVector3& half = volume.shape.halfExtents;   // waves only move the top of a box
	return (std::max)({ std::fabs(p.x) - half.x, std::fabs(p.z) - half.z, -half.y - p.y, p.y - half.y - surface.At(p.x, p.z, half) });
}

const Volume* ZNSim::WaterAt(const World& world, const ZNVector3& point)
{
	const Volume* found = nullptr;
	for (size_t i = 0; i < world.GetVolumes().size(); ++i)
		if (const Volume& volume = world.GetVolumes()[i]; volume.on && volume.density.value_or(0.0f) > kThick && Distance(volume, world.GetSurfaces()[i], point) < 0.0f)
			found = &volume;
	return found;
}

ZNVector3 ZNSim::ToLocal(const Pose& pose, const ZNVector3& direction)
{
	const ZNQuaternion& q = pose.rotation;
	return ZNQuaternion(-q.x, -q.y, -q.z, q.w).Rotate(direction);
}

std::optional<RayHit> ZNSim::CastRay(const World& world, const ZNVector3& from, const ZNVector3& direction, float maxDistance)
{
	constexpr float kTouching = 1e-4f;
	const ZNVector3 way = ZNVector3(direction).Normalize();
	std::optional<RayHit> hit;
	for (size_t i = 0; i < world.GetObjects().size(); ++i)
	{
		const Object& object = world.GetObjects()[i];
		if (object.look.empty() || object.hidden || object.shape.type == Shape::Type::Mesh)
			continue;
		const ZNVector3 start = ToLocal(object.pose, from - object.pose.position), along = ToLocal(object.pose, way);
		if (Distance(object.shape, start) <= 0.0f)
			continue;   // looking out from inside
		// Nothing is nearer than the distance to the surface, so it is safe to go that far, again and again.
		float gone = 0.0f;
		const float limit = hit ? hit->distance : maxDistance;
		for (int step = 0; step < 256 && gone < limit; ++step)
		{
			const float left = Distance(object.shape, start + along * gone);
			if (left < kTouching)
			{
				hit = RayHit{ i, gone };
				break;
			}
			gone += left;
		}
	}
	return hit;
}
