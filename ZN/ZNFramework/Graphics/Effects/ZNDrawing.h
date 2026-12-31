#pragma once
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;
	class ZNTexture;
	struct SurfaceTextures;

	// Draws the finished picture by hand, in the style that the doors on the way to each pixel lead to
	// (ZNGraphicsContext::SetStyleDoors). Before the antialiasing, which smooths the lines as well.
	class ZNDrawing
	{
	public:
		ZNDrawing();
		~ZNDrawing();

		static bool IsNeeded();   // else the picture stays as it is
		// The cloud of LittleWeather is put into the picture and the surfaces first.
		void Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, const SurfaceTextures& surfaces, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNTexture>  letters;                 // loaded for the first word
		std::unique_ptr<ZNPipeline> pipeline, echo, words;   // the last two for DrawingMarks
		std::unique_ptr<ZNPipeline> solidCloud, cloud, drops, bolt;   // for LittleWeather
	};
}
