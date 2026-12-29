#include "Heights.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

double HeightTile::At(double x, double y) const
{
	// Each value is of the middle of its pixel. Beyond the outer ones it goes on as steep as between the
	// last two, so that the edge fits the next tile.
	const double column = x * kSize - 0.5, row = y * kSize - 0.5;
	const uint32 left = static_cast<uint32>(std::clamp(std::floor(column), 0.0, kSize - 2.0));
	const uint32 top = static_cast<uint32>(std::clamp(std::floor(row), 0.0, kSize - 2.0));
	const double right = std::clamp(column - left, -0.5, 1.5), down = std::clamp(row - top, -0.5, 1.5);
	const float* at = &values[top * kSize + left];
	return (at[0] * (1.0 - right) + at[1] * right) * (1.0 - down) + (at[kSize] * (1.0 - right) + at[kSize + 1] * right) * down;
}

double HeightTile::AtPart(const TileKey& part, double x, double y) const
{
	const uint32 above = part.zoom - key.zoom;
	const double share = std::ldexp(1.0, -static_cast<int>(above));
	return At((part.x - (static_cast<double>(key.x) * (1u << above)) + x) * share, (part.y - (static_cast<double>(key.y) * (1u << above)) + y) * share);
}

double ZNFramework::JoinHeights(double fine, double coarse)
{
	// Near a coast the coarse one can be on land already.
	return std::fabs(fine) < 0.5 && coarse < 3.0 ? std::min(coarse, -1.0) : fine;
}

HeightTile ZNFramework::ReadHeights(const TileKey& key, const std::vector<uint8>& pixels)
{
	HeightTile tile = { key, std::vector<float>(HeightTile::kSize * HeightTile::kSize, 0.0f) };
	for (size_t i = 0; i < tile.values.size() && i * 4 + 3 < pixels.size(); ++i)
		tile.values[i] = pixels[i * 4] * 256.0f + pixels[i * 4 + 1] + pixels[i * 4 + 2] / 256.0f - 32768.0f;
	return tile;
}

double Heights::Ground(const LongitudeLatitude& place, uint32 zoom)
{
	double x = 0.0, y = 0.0;
	const TileKey at = TileAt(place, zoom, x, y);
	const HeightTile* tile = FindBest(at);
	if (!tile)
		return 0.0;
	const double height = tile->AtPart(at, x, y);
	if (tile->key.zoom <= kSeaZoom || std::fabs(height) >= 0.5)
		return height;
	const HeightTile* sea = FindBest(at.Above(kSeaZoom));
	return sea ? JoinHeights(height, sea->AtPart(at, x, y)) : height;
}
