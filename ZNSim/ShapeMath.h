#pragma once
#include "World.h"

// Measuring shapes, in their own frame. Not for meshes.
namespace ZNSim
{
	ZNVector3 Extents(const Shape& shape);                        // half the size of the box around it
	float     VolumeOf(const Shape& shape);
	float     Distance(const Shape& shape, const ZNVector3& p);   // to the surface, negative inside

	float     Distance(const Volume& volume, const Surface& surface, const ZNVector3& point);   // of a point in the world, with its waves
	const Volume* WaterAt(const World& world, const ZNVector3& point);   // null when it is dry there

	// The first visible thing on a ray: what is under the mouse. Not meshes, and nothing without a look.
	struct RayHit
	{
		size_t object = 0;       // index into World::GetObjects()
		float  distance = 0.0f;
	};
	std::optional<RayHit> CastRay(const World& world, const ZNVector3& from, const ZNVector3& direction, float maxDistance);

	// A direction in the world, seen from something with this pose.
	ZNVector3 ToLocal(const Pose& pose, const ZNVector3& direction);
}
