#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <vector>

namespace ZNFramework
{
	// 4 bytes a pixel, red first, without gaps between the rows.
	struct ZNPicture
	{
		uint32 width = 0, height = 0;
		std::vector<uint8> pixels;
	};
}
