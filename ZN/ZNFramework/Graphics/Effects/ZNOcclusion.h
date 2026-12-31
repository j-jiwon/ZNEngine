#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// Finds what darkens each pixel, for the lighting: how closed in it is (r), and how much of the sun
	// reaches it (g). First with few samples (occlusion.hlsli), then evened out (occlusion_blur.hlsli).
	// What darkens the corners of whole rooms (ZNGraphicsContext::SetSoftCorners) is found in a smaller picture.
	class ZNOcclusion
	{
	public:
		ZNOcclusion(uint32 width, uint32 height);
		~ZNOcclusion();

		void Resize(uint32 width, uint32 height);
		void Draw(ZNRenderCommands& commands, ZNRenderTexture& worldPosition, ZNRenderTexture& normal, ZNRenderTexture& shadowMap);
		ZNRenderTexture& GetResult() const { return *smooth; }

	private:
		void DrawWide(ZNRenderCommands& commands, ZNRenderTexture& worldPosition, ZNRenderTexture& normal, const void* constants, uint32 bytes);

		std::unique_ptr<ZNRenderTexture> raw, smooth;
		std::unique_ptr<ZNPipeline> find, blur;
		std::unique_ptr<ZNRenderTexture> smallPosition, smallNormal, wide;   // from when they are first needed
		std::unique_ptr<ZNPipeline> makeSmall, findWide;
	};
}
