#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNVector3.h"

namespace ZNFramework
{
	// Snow that falls inside a box, and lies on what is below it. Where each flake is follows from its number and `drift`, so nothing is kept
	// for it (Effects/ZNSnowfall).
	struct Snowfall
	{
		uint32    flakes = 0;                                 // in the whole box. 0: no snow
		ZNVector3 middle, size;                               // m
		ZNVector3 velocity = ZNVector3(0.0f, -1.0f, 0.0f);    // m/s without gusts. What is in its way keeps the snow off
		float     haze = 0.0f;                                // of flakes too small to see, in the light of lamps

		// m, how deep all that fell so far lies where nothing is in its way. Less than before: starts again from none.
		float     pile = 0.0f;

		// How far it has come, and for how long it has been falling. Both start again without a jump.
		ZNVector3 drift;
		float     time = 0.0f;
		void Advance(float seconds, const ZNVector3& gust);
	};
}
