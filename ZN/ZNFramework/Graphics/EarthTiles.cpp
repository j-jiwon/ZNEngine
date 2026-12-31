#include "EarthTiles.h"
#include "ZNPicture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <stdexcept>

using namespace ZNFramework;

namespace
{
	// At the edge of what was photographed: transparent, in a PNG, or black.
	bool HasHoles(const TileSource& source, const std::vector<uint8>& bytes)
	{
		if (bytes.size() > 1 && bytes[0] == 0x89 && bytes[1] == 'P')
			return true;
		if (!source.blackIsNothing)
			return false;
		const ZNPicture picture = Platform::ReadPicture(bytes);
		size_t black = 0;
		for (size_t i = 0; i + 3 < picture.pixels.size(); i += 4)
			black += picture.pixels[i] < 4 && picture.pixels[i + 1] < 4 && picture.pixels[i + 2] < 4 ? 1 : 0;
		return black * 100 > picture.pixels.size() / 4 * 2;
	}
}

GroundPictures::GroundPictures(const Options& options)
	: TileStore(options, [](const TileSource& source, const TileKey&, const std::vector<uint8>& bytes) {
		if (source.first > 0 && HasHoles(source, bytes))
			return std::unique_ptr<ZNTexture>();
		std::unique_ptr<ZNTexture> texture(Platform::CreateTexture());
		texture->InitFromMemory(bytes.data(), bytes.size(), true);
		return texture;
	})
{
}

GroundHeights::GroundHeights(const Options& options)
	: TileStore(options, [](const TileSource&, const TileKey& key, const std::vector<uint8>& bytes) {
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
