#pragma once
#include "ZNVector3.h"
#include <utility>
#include <vector>

namespace ZNFramework
{
	// Lines on a level plane, seen from above; y does not matter. What they go around lies on the same side of all of them.
	using Outline = std::vector<std::pair<ZNVector3, ZNVector3>>;

	// The part of a mesh below `height`: three corners per triangle, counterclockwise from outside.
	// Adds where it was cut to `edge`, for FillOutline().
	std::vector<ZNVector3> CutAbove(const std::vector<ZNVector3>& corners, float height, Outline& edge);

	// Triangles that look up and cover what the lines go around, at this height. Added to `corners`.
	void FillOutline(const Outline& outline, float height, std::vector<ZNVector3>& corners);
}
