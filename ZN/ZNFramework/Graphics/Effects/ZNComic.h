#pragma once
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// Draws the finished picture as a comic wherever it is seen through a style door
	// (ZNGraphicsContext::SetStyleDoors). Before the antialiasing, which smooths the lines as well.
	class ZNComic
	{
	public:
		ZNComic();
		~ZNComic();

		static bool IsNeeded();   // else the picture stays as it is
		void Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, ZNRenderTexture& baseColor, ZNRenderTexture& normal,
		          ZNRenderTexture& worldPosition, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNPipeline> pipeline;
	};
}
