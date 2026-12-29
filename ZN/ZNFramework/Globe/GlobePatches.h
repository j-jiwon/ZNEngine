#pragma once
#include "GlobeView.h"
#include <vector>

namespace ZNFramework
{
	// The ground is drawn in squares of the map, small ones where the eye is close: about 256 pixels each on
	// the screen. So no corner is far from the eye compared with what can be seen, and floats are enough.
	std::vector<TileKey> SelectPatches(const GlobeView& view, double screenHeight, uint32 deepest = 20);

	struct PatchShape
	{
		struct Point { ZNVector3 position, normal; float u, v; };   // from the middle of the patch; u, v as in PlaceIn

		Double3             middle;
		std::vector<Point>  points;
		std::vector<uint32> indices;
	};
	// With a rim that hangs down, which hides gaps between patches of different size.
	PatchShape MakePatch(const TileKey& tile);
	// From the end of the map to the pole. Its picture is the edge of the whole map.
	PatchShape MakeCap(bool north);
}
