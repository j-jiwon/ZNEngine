#pragma once
#include "ZNFramework/Globe/SolarSystem.h"
#include <memory>
#include <vector>

namespace ZNFramework
{
	struct GlobeConstants;
	struct SkyConstants;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// The Sun, the Moon and the planets as balls, and the ways they take. Part of ZNGlobe, which draws the
	// Earth itself when it is more than a dot. Everything is from the eye, on the axes of the Earth.
	class ZNPlanets
	{
	public:
		struct Ball
		{
			Body     body = Body::Sun;
			Double3  middle;
			double   radius = 0.0;           // as it is shown
			BodyAxes axes;
			Double3  toSun;                  // direction
			Double3  shade;                  // the middle of what may stand in its light, from its own middle
			double   shadeRadius = 0.0;      // 0: nothing
			float    brightness = 1.0f;
		};
		struct Orbit { std::vector<Double3> points; ZNVector3 color; float strength = 1.0f; };

		ZNPlanets();
		~ZNPlanets();

		// earthSize: how much larger than it is the Earth is shown.
		void DrawBall(ZNRenderCommands& commands, const Ball& ball, const GlobeConstants& globe, const SkyConstants& sky,
		              double earthSize, double seconds, ZNRenderTexture& target);
		void DrawOrbits(ZNRenderCommands& commands, const std::vector<Orbit>& orbits, const std::vector<Ball>& balls,
		                const SkyConstants& sky, ZNRenderTexture& target);

	private:
		std::unique_ptr<ZNPipeline> surface, glow, line;
	};
}
