#include "TileSource.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	bool IsInside(const TileSource::Outline& outline, const LongitudeLatitude& place)
	{
		bool inside = false;
		for (size_t i = 0, before = outline.size() - 1; i < outline.size(); before = i++)
		{
			const LongitudeLatitude &a = outline[i], &b = outline[before];
			if ((a.latitude > place.latitude) != (b.latitude > place.latitude)
				&& place.longitude < a.longitude + (b.longitude - a.longitude) * (place.latitude - a.latitude) / (b.latitude - a.latitude))
				inside = !inside;
		}
		return inside;
	}
}

bool TileSource::Covers(const LongitudeLatitude& place) const
{
	return areas.empty() || std::any_of(areas.begin(), areas.end(), [&](const Outline& outline) { return IsInside(outline, place); });
}

const TileSource& ZNFramework::SourceOf(const std::vector<TileSource>& sources, const TileKey& tile)
{
	for (size_t i = sources.size() - 1; i > 0; --i)
		if (tile.zoom >= sources[i].first && sources[i].Covers(PlaceIn(tile.Above(sources[i].first), 0.5, 0.5)))
			return sources[i];
	return sources.front();
}
