#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <vector>

namespace ZNFramework
{
	// Pictures here are 4 bytes a pixel, red first, without gaps between the rows.

	// Turns a picture of everything around (longitude across, latitude down) into the six sides of a cube,
	// one after the other: +X, -X, +Y, -Y, +Z, -Z.
	std::vector<uint8> PanoramaToCube(const std::vector<uint8>& panorama, uint32 width, uint32 height, uint32 sideSize);

	// Makes sRGB colors linear. Alpha stays.
	void LinearFromSRGB(std::vector<uint8>& picture);
}
