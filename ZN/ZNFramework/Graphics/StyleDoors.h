#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include <cmath>
#include <vector>

namespace ZNFramework
{
	// An upright opening. What is seen through it is drawn in the other style.
	struct StyleDoor
	{
		ZNVector3 middle;
		ZNVector3 across = ZNVector3(1.0f, 0.0f, 0.0f);   // along its width, level, of length 1
		float     halfWidth = 0.5f, halfHeight = 1.0f;

		// How far in front of the opening, negative behind it.
		float Side(const ZNVector3& at) const { return (at.x - middle.x) * -across.z + (at.z - middle.z) * across.x; }

		bool IsBetween(const ZNVector3& from, const ZNVector3& to) const
		{
			const float a = Side(from), b = Side(to);
			if ((a < 0.0f) == (b < 0.0f))
				return false;
			const ZNVector3 at = from + (to - from) * (a / (a - b)) - middle;
			return std::fabs(ZNVector3::Dot(at, across)) < halfWidth && std::fabs(at.y) < halfHeight;
		}
	};

	// There are two styles, as it is and drawn (ZNComic), and every door on the way changes to the other one.
	struct StyleDoors
	{
		std::vector<StyleDoor> doors;
		bool cameraDrawn = false;   // where the camera is, everything is drawn

		// Whether two places, in a straight line, are in different styles.
		bool AreBetween(const ZNVector3& from, const ZNVector3& to) const
		{
			bool changes = false;
			for (const StyleDoor& door : doors)
				changes ^= door.IsBetween(from, to);
			return changes;
		}
	};
}
