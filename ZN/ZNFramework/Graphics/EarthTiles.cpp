#include "EarthTiles.h"
#include "ZNPicture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <stdexcept>

using namespace ZNFramework;

GroundPictures::GroundPictures(const Options& options)
	: TileStore(options, [](const TileKey&, const std::vector<uint8>& bytes) {
		std::unique_ptr<ZNTexture> texture(Platform::CreateTexture());
		texture->InitFromMemory(bytes.data(), bytes.size(), true);
		return texture;
	})
{
}

GroundHeights::GroundHeights(const Options& options)
	: TileStore(options, [](const TileKey& key, const std::vector<uint8>& bytes) {
		const ZNPicture picture = Platform::ReadPicture(bytes);
		if (picture.width != HeightTile::kSize || picture.height != HeightTile::kSize)
			throw std::runtime_error("heights of another size");
		return std::make_unique<HeightTile>(ReadHeights(key, picture.pixels));
	})
{
}

const HeightTile* GroundHeights::FindBest(const TileKey& tile)
{
	for (TileKey key = tile;; key = key.Parent())
	{
		if (key.zoom <= GetFinest())
			if (const HeightTile* found = Find(key).content)
				return found;
		if (key.zoom == 0)
			return nullptr;
	}
}
