#pragma once
#include "TileStore.h"
#include "ZNTexture.h"
#include "ZNFramework/Globe/Heights.h"

namespace ZNFramework
{
	// Pictures of the ground, from space and from the air.
	class GroundPictures : public TileStore<ZNTexture>
	{
	public:
		explicit GroundPictures(const Options& options);
	};

	// Heights in the terrarium encoding, see ReadHeights.
	class GroundHeights : public TileStore<HeightTile>, public Heights
	{
	public:
		explicit GroundHeights(const Options& options);
		using TileStore<HeightTile>::Find;
		const HeightTile* FindBest(const TileKey& tile) override;
	};
}
