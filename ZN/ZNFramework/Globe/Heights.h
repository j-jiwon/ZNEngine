#pragma once
#include "Earth.h"
#include <vector>

namespace ZNFramework
{
	// How high the ground is in one square of the map, in metres above the sea. The bottom of the sea is below 0.
	struct HeightTile
	{
		static constexpr uint32 kSize = 256;

		TileKey            key;
		std::vector<float> values;   // kSize x kSize, from the north-west

		// (0, 0) is the north-west corner, (1, 1) the south-east one.
		double At(double x, double y) const;
	};
	// From a picture in the terrarium encoding, 4 bytes a pixel: red * 256 + green + blue / 256 - 32768.
	HeightTile ReadHeights(const TileKey& key, const std::vector<uint8>& pixels);

	class Heights
	{
	public:
		virtual ~Heights() = default;
		// The finest there is that covers this square, not finer than the square itself. Null: nothing yet.
		virtual const HeightTile* FindBest(const TileKey& tile) = 0;

		// The surface: the sea is flat. Without anything known, 0.
		double Surface(const LongitudeLatitude& place, uint32 zoom);
	};
	constexpr double kHighest = 9000.0;   // nothing on the Earth is higher
}
