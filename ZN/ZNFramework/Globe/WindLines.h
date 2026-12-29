#pragma once
#include "GlobeView.h"
#include "Weather.h"

namespace ZNFramework
{
	// Short lines that go with the wind, much faster than it does. They start anywhere in sight and end after a
	// few seconds.
	class WindLines
	{
	public:
		static constexpr uint32 kLines = 3600, kPoints = 9;   // of each, from the end to the front

		void Update(const std::vector<AirCell>& hour, const GlobeView& view, double seconds);
		// On the axes of the Earth, on a ball of radius 1. How much of it can be seen, 0 to 1; metres a second.
		struct Point { Double3 at; float shown = 0.0f, speed = 0.0f; };
		std::vector<Point> GetPoints() const;                 // kPoints for each line

		static ZNVector3 WindAt(const std::vector<AirCell>& hour, const Double3& at);   // near the ground, there

	private:
		struct Line { Double3 points[kPoints]; float age = 0.0f, life = 0.0f, speed = 0.0f; };
		double Random();                                      // 0 to 1
		void   Start(Line& line, const Double3& middle, double far);

		std::vector<Line> lines;
		double            sinceKept = 0.0;                    // seconds, since all points moved one on
		uint32            random = 1;
	};
}
