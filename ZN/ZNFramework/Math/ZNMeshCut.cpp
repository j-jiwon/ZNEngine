#include "ZNMeshCut.h"
#include <algorithm>

using namespace ZNFramework;

std::vector<ZNVector3> ZNFramework::CutAbove(const std::vector<ZNVector3>& corners, float height, Outline& edge)
{
	std::vector<ZNVector3> below;
	below.reserve(corners.size());
	for (size_t i = 0; i + 2 < corners.size(); i += 3)
	{
		const ZNVector3* triangle = &corners[i];
		ZNVector3 kept[4], cut[2];
		int count = 0, cuts = 0;
		for (int k = 0; k < 3; ++k)
		{
			const ZNVector3 a = triangle[k], b = triangle[(k + 1) % 3];
			if (a.y <= height)
				kept[count++] = a;
			if ((a.y <= height) == (b.y <= height))
				continue;
			// Always from the lower end, so that the triangle on the other side of this line gets the same point.
			const ZNVector3 low = a.y < b.y ? a : b, high = a.y < b.y ? b : a;
			ZNVector3 at = low + (high - low) * ((height - low.y) / (high.y - low.y));
			at.y = height;
			kept[count++] = cut[cuts++] = at;
		}
		for (int k = 2; k < count; ++k)
			below.insert(below.end(), { kept[0], kept[k - 1], kept[k] });
		if (cuts == 2)
		{
			const ZNVector3 normal = ZNVector3::Cross(triangle[1] - triangle[0], triangle[2] - triangle[0]);
			const ZNVector3 way = cut[1] - cut[0];
			if (way.z * normal.x - way.x * normal.z < 0.0f)
				std::swap(cut[0], cut[1]);
			edge.push_back({ cut[0], cut[1] });
		}
	}
	return below;
}

// In strips from one end of a line to the next: within a strip no line begins or ends.
void ZNFramework::FillOutline(const Outline& outline, float height, std::vector<ZNVector3>& corners)
{
	std::vector<float> ends;
	for (const auto& [a, b] : outline)
		ends.insert(ends.end(), { a.z, b.z });
	std::sort(ends.begin(), ends.end());
	ends.erase(std::unique(ends.begin(), ends.end(), [](float a, float b) { return b - a < 1e-4f; }), ends.end());

	struct Crossing { float first, last; int way; };   // x at both sides of the strip
	std::vector<Crossing> crossings;
	for (size_t i = 1; i < ends.size(); ++i)
	{
		const float first = ends[i - 1], last = ends[i], middle = 0.5f * (first + last);
		crossings.clear();
		for (const auto& [a, b] : outline)
			if ((a.z < middle) != (b.z < middle))
			{
				const auto at = [&, a = a, b = b](float z) { return a.x + (b.x - a.x) * std::clamp((z - a.z) / (b.z - a.z), 0.0f, 1.0f); };
				crossings.push_back({ at(first), at(last), a.z < b.z ? 1 : -1 });
			}
		std::sort(crossings.begin(), crossings.end(), [](const Crossing& a, const Crossing& b) { return a.first + a.last < b.first + b.last; });
		int inside = 0;
		for (size_t k = 0; k + 1 < crossings.size(); ++k)
		{
			inside += crossings[k].way;
			const Crossing& left = crossings[k];
			const Crossing& right = crossings[k + 1];
			if (inside == 0 || right.first + right.last - left.first - left.last < 1e-4f)
				continue;
			const ZNVector3 a(left.first, height, first), b(right.first, height, first), c(right.last, height, last), d(left.last, height, last);
			corners.insert(corners.end(), { a, d, c, a, c, b });
		}
	}
}
