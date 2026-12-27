#pragma once
#import <Metal/Metal.h>
#include "ZNFramework/Graphics/TextureFormat.h"

// For .mm files only.
namespace ZNFramework
{
	// The graphics card, the same object for everyone.
	id<MTLDevice> GetMetalDevice();

	MTLPixelFormat ToMetal(TextureFormat format);
	constexpr MTLPixelFormat kDepthFormat = MTLPixelFormatDepth32Float;
}
