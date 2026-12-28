#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class ZNCamera;
	class ZNCubeTexture;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// What is seen where there is nothing else. Without a sky (null) that is black.
	class ZNSky
	{
	public:
		ZNSky();
		~ZNSky();

		// Into the pixels that nothing was drawn to, by the copy of the depth in the G-buffer.
		void Draw(ZNRenderCommands& commands, ZNCamera& camera, ZNRenderTexture& depth, const ZNCubeTexture* sky, ZNRenderTexture& target);
		// Over a whole side of a cube texture (skybox_background.hlsli), before anything else is.
		void DrawSide(ZNRenderCommands& commands, const ZNCubeTexture* sky, ZNCubeTexture& target, uint32 side);

	private:
		const ZNCubeTexture& Existing(ZNRenderCommands& commands, const ZNCubeTexture* sky);

		std::unique_ptr<ZNPipeline>    behind, side;
		std::unique_ptr<ZNCubeTexture> black;
	};
}
