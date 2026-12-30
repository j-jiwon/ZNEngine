#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include <vector>

namespace ZNFramework
{
	// The weather below one small cloud, for the scenes with style doors: drawn in the style of the place where it is
	// (Effects/ZNDrawing). Who moves the cloud also keeps the two lists.
	struct LittleWeather
	{
		static constexpr int   kTrail = 64;
		static constexpr float kTrailStep = 0.04f;   // s

		// What came down on the ground, and goes away again.
		struct Spot
		{
			ZNVector3 at;
			float     wet = 0.0f, white = 0.0f;      // 0..1
		};

		float     there = 0.0f;                      // 0 none, 1 the whole cloud
		float     rain = 0.0f, snow = 0.0f;          // 0..1, both only while one follows the other
		ZNVector3 cloud;                             // its middle
		float     size = 0.5f;                       // m, half as wide as the cloud
		ZNVector3 feet;                              // of the person below, 1.85 m tall
		ZNVector3 velocity;                          // of the cloud, m/s
		float     seconds = 0.0f;                    // for how long it has been going on. Stands still with the world
		std::vector<ZNVector3> trail;                // where the cloud was, kTrailStep apart, from now back
		std::vector<Spot>      spots;
	};
}
