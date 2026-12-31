#pragma once
#include "Earth.h"
#include <filesystem>
#include <string>
#include <vector>

namespace ZNFramework
{
	// A server with files for the squares of the map.
	struct TileSource
	{
		using Outline = std::vector<LongitudeLatitude>;

		std::string           address;              // holds {z}, {x} and {y}
		std::filesystem::path folder;               // to keep them in
		uint32                finest = 0;           // zoom
		uint32                first = 0;            // and the coarsest one that is used
		std::vector<Outline>  areas = {};           // none: everywhere
		std::string           credit = {};          // to show while its pictures are seen
		int                   days = 0;             // after which a kept file is fetched again. 0: never
		bool                  blackIsNothing = false;   // where it has no picture

		bool Covers(const LongitudeLatitude& place) const;
	};

	// The last one that has this square; the first one has everything. All squares within one of the zoom
	// `first` have the same source.
	const TileSource& SourceOf(const std::vector<TileSource>& sources, const TileKey& tile);
}
