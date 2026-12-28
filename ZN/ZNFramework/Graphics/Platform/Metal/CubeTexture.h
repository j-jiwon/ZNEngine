#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "MetalUtils.h"
#include <filesystem>

namespace ZNFramework
{
	// Drawn into, one side at a time, or read from a panorama.
	class CubeTexture : public ZNCubeTexture
	{
	public:
		// With the format Depth it is always an array of cubes, also when there is only one.
		void Init(uint32 size, uint32 mips, TextureFormat format, uint32 count);
		void Load(const std::filesystem::path& panorama, uint32 sideSize, bool srgb);

		id<MTLTexture> GetTexture() const { return texture; }
		// Clears the side: to black, or to far away.
		MTLRenderPassDescriptor* BeginPass(uint32 side, uint32 mip);

	private:
		id<MTLTexture> texture = nil;
	};
}
