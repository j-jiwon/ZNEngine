#pragma once
#include "World.h"

// Measuring shapes, in their own frame. Not for meshes.
namespace ZNSim
{
	ZNVector3 Extents(const Shape& shape);                        // half the size of the box around it
	float     VolumeOf(const Shape& shape);
	float     Distance(const Shape& shape, const ZNVector3& p);   // to the surface, negative inside

	// A direction in the world, seen from something with this pose.
	ZNVector3 ToLocal(const Pose& pose, const ZNVector3& direction);
}
