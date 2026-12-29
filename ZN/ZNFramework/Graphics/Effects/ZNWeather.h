#pragma once
#include "GlobeConstants.h"
#include "ZNFramework/Globe/WindLines.h"
#include <memory>

namespace ZNFramework
{
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// Clouds that come and go with the calculated weather. A picture of the whole Earth holds the water in the
	// air: it is taken from the sea, goes with the wind, and becomes a cloud where the air rises.
	class ZNWeather
	{
	public:
		ZNWeather();
		~ZNWeather();

		// One hour on. `climate` as made by season.hlsli.
		void Step(ZNRenderCommands& commands, const std::vector<AirCell>& hour, ZNRenderTexture& climate);
		uint32 CountHours() const { return hours; }
		// The clouds before and after that hour, and the air during it: textures 5, 6 and 7 (weather.hlsli).
		void SetTextures(ZNRenderCommands& commands);
		void DrawWind(ZNRenderCommands& commands, const WindLines& lines, const GlobeView& view, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNPipeline>      toPicture, step, line;
		std::unique_ptr<ZNRenderTexture> air, clouds[2];
		uint32                           hours = 0;
	};
}
