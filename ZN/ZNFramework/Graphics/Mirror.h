#pragma once
#include "ZNFramework/Math/ZNVector3.h"

namespace ZNFramework
{
	// An upright, flat mirror. Everything is drawn once more as it is seen in there, snow included, but only where
	// the glass is in the picture (Effects/ZNMirror). Its frame and its back are ordinary objects.
	struct Mirror
	{
		ZNVector3 middle;                                   // of the glass, m
		ZNVector3 normal = ZNVector3(0.0f, 0.0f, 1.0f);     // to the side it shows, level
		float     width = 0.0f, height = 0.0f;              // m. 0: there is none
	};
}
