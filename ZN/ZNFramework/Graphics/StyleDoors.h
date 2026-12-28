#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace ZNFramework
{
	// How a part of the world looks. Real: as it is lit; the others are drawn by ZNDrawing. The numbers must match drawing.hlsli.
	enum class DrawingStyle { Real = 0, Comic = 1, Sketch = 2 };

	// An upright opening between two styles. What is seen through it is in the style of the other side.
	struct StyleDoor
	{
		ZNVector3    middle;
		ZNVector3    across = ZNVector3(1.0f, 0.0f, 0.0f);   // along its width, level, of length 1
		float        halfWidth = 0.5f, halfHeight = 1.0f;
		DrawingStyle before = DrawingStyle::Real, beyond = DrawingStyle::Comic;   // where Side() is negative and positive

		// How far beyond the opening, negative before it.
		float Side(const ZNVector3& at) const { return (at.x - middle.x) * -across.z + (at.z - middle.z) * across.x; }

		// Which part of the way from one place to the other is before the opening. Negative: it does not lead through.
		float Reaches(const ZNVector3& from, const ZNVector3& to) const
		{
			const float a = Side(from), b = Side(to);
			if ((a < 0.0f) == (b < 0.0f))
				return -1.0f;
			const float     part = a / (a - b);
			const ZNVector3 at = from + (to - from) * part - middle;
			return std::fabs(ZNVector3::Dot(at, across)) < halfWidth && std::fabs(at.y) < halfHeight ? part : -1.0f;
		}

		// The style after going through. Always another one, also for who came around the outside.
		DrawingStyle Through(DrawingStyle now, bool forward) const
		{
			const DrawingStyle there = forward ? beyond : before;
			return there != now ? there : forward ? before : beyond;
		}
	};

	struct StyleDoors
	{
		std::vector<StyleDoor> doors;
		DrawingStyle camera = DrawingStyle::Real;   // where the camera is

		// The style after going straight from one place to the other.
		DrawingStyle After(DrawingStyle now, const ZNVector3& from, const ZNVector3& to) const
		{
			std::vector<std::pair<float, const StyleDoor*>> passed;
			for (const StyleDoor& door : doors)
				if (const float part = door.Reaches(from, to); part >= 0.0f)
					passed.push_back({ part, &door });
			std::sort(passed.begin(), passed.end());
			for (const auto& [part, door] : passed)
				now = door->Through(now, door->Side(to) >= 0.0f);
			return now;
		}
	};
}
