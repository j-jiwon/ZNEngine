#include "MetalUtils.h"
#include <stdexcept>

using namespace ZNFramework;

id<MTLDevice> ZNFramework::GetMetalDevice()
{
	static id<MTLDevice> device = MTLCreateSystemDefaultDevice();
	if (!device)
		throw std::runtime_error("this computer has no Metal device");
	return device;
}

MTLPixelFormat ZNFramework::ToMetal(TextureFormat format)
{
	switch (format)
	{
	case TextureFormat::RGBA16F: return MTLPixelFormatRGBA16Float;
	case TextureFormat::R32F:     return MTLPixelFormatR32Float;
	case TextureFormat::RG11B10F: return MTLPixelFormatRG11B10Float;
	case TextureFormat::Depth:    return kDepthFormat;
	case TextureFormat::RG8:     return MTLPixelFormatRG8Unorm;
	// The window only takes blue first. Shaders do not see the difference.
	case TextureFormat::RGBA8:   return MTLPixelFormatBGRA8Unorm;
	}
	return MTLPixelFormatInvalid;
}
