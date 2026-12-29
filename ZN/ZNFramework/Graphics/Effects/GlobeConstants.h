#pragma once
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNVector3.h"

namespace ZNFramework
{
	// What the shaders of ZNGlobe and ZNPlanets share. Lengths are in radii of the Earth, around its middle.

	// Must match atmosphere.hlsli.
	struct GlobeConstants
	{
		ZNMatrix4 viewProjection;
		ZNVector3 eye; float nightLights;
		ZNVector3 sun; float showPatches;
		float closeness, seconds, clouds, diving;
		ZNVector3 above; float altitude;
		ZNVector3 waveEye; float sinceUnder;
		ZNVector3 moon; float moonRadius;
		float sunRadius, sunDisc, seasons, showWarmth;
		float weather, hourShare, weatherHours, padding;
	};
	static_assert(sizeof(GlobeConstants) == 192);

	// Must match space.hlsli.
	struct SkyConstants
	{
		ZNVector3 forward; float halfWidth;
		ZNVector3 right;   float halfHeight;
		ZNVector3 up;      float starlight;
		ZNVector3 eye;     float padding0;
		ZNVector3 sun;     float padding1;
		float toStars[3][4];
	};
	static_assert(sizeof(SkyConstants) == 128);
}
