#include "GlobePatches.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
	constexpr uint32 kCells = 32;       // along each side of a patch
	constexpr uint32 kLargest = 3;      // the zoom to start from

	struct Selection
	{
		const GlobeView& view;
		double pixels;                  // of something as large as it is far away
		double horizon;                 // angle from below the eye to where the ground ends
		uint32 deepest;
		double farthest;                // metres
		Double3 sides[4];               // pointing into the view
		std::vector<TileKey> found;

		void Add(const TileKey& tile)
		{
			const double height = view.GetGround(PlaceIn(tile, 0.5, 0.5), tile.zoom);
			const Double3 middle = ToPosition(PlaceIn(tile, 0.5, 0.5), height);
			double radius = 0.0;
			for (const auto& [x, y] : { std::pair(0.0, 0.0), std::pair(1.0, 0.0), std::pair(0.0, 1.0), std::pair(1.0, 1.0) })
				radius = std::max(radius, (ToPosition(PlaceIn(tile, x, y), height) - middle).Length());

			if (view.GetHeights())   // and mountains in it
				radius += std::min(0.5 * radius, kHighest);

			const Double3 away = middle - view.GetEye();
			if (away.Length() > radius + farthest)
				return;
			const double angle = std::acos(std::clamp(Double3::Dot(view.GetEye().Normalized(), middle.Normalized()), -1.0, 1.0));
			if (angle > horizon + 2.0 * std::asin(std::min(radius / (2.0 * kEarthRadius), 1.0)))
				return;
			for (const Double3& side : sides)
				if (Double3::Dot(side, away) < -radius)
					return;

			const double width = (ToPosition(PlaceIn(tile, 1.0, 0.5)) - ToPosition(PlaceIn(tile, 0.0, 0.5))).Length();
			const double nearest = std::max(away.Length() - radius, view.GetClearance());
			if (tile.zoom < deepest && width / nearest * pixels > 256.0 * 1.15)
			{
				for (uint32 i = 0; i < 4; ++i)
					Add({ tile.zoom + 1, tile.x * 2 + i % 2, tile.y * 2 + i / 2 });
				return;
			}
			found.push_back(tile);
		}
	};
}

std::vector<TileKey> ZNFramework::SelectPatches(const GlobeView& view, double screenHeight, uint32 deepest)
{
	Selection selection = { view, screenHeight / (2.0 * view.GetHalfHeight()),
	                        std::acos(std::clamp(kEarthRadius / view.GetEye().Length(), 0.0, 1.0)), deepest,
	                        view.GetAltitude() < -2.5 ? 1500.0 : 1e9 };   // in water there is nothing to see further away
	if (view.GetHeights())   // mountains stand out behind it
		selection.horizon += std::acos(kEarthRadius / (kEarthRadius + kHighest));
	selection.sides[0] = (view.GetForward() * view.GetHalfWidth() + view.GetRight()).Normalized();
	selection.sides[1] = (view.GetForward() * view.GetHalfWidth() - view.GetRight()).Normalized();
	selection.sides[2] = (view.GetForward() * view.GetHalfHeight() + view.GetUp()).Normalized();
	selection.sides[3] = (view.GetForward() * view.GetHalfHeight() - view.GetUp()).Normalized();
	for (uint32 y = 0; y < 1u << kLargest; ++y)
		for (uint32 x = 0; x < 1u << kLargest; ++x)
			selection.Add({ kLargest, x, y });
	return std::move(selection.found);
}

PatchShape ZNFramework::MakePatch(const TileKey& tile, const HeightTile* heights, bool bottomOfSea, const HeightTile* sea)
{
	PatchShape shape;
	const double size = (ToPosition(PlaceIn(tile, 1.0, 1.0)) - ToPosition(PlaceIn(tile, 0.0, 0.0))).Length();
	double drop = size * 0.02;

	const auto height = [&](double u, double v) {
		const double fine = heights->AtPart(tile, u, v);
		return sea ? JoinHeights(fine, sea->AtPart(tile, u, v)) : fine;
	};
	const double lowest = bottomOfSea ? -kHighest - 3000.0 : 0.0;
	shape.middle = ToPosition(PlaceIn(tile, 0.5, 0.5), heights ? std::max(height(0.5, 0.5), lowest) : 0.0);
	if (heights)   // a coarser neighbour can be off by a good part of the mountains
		drop += 0.1 * std::min(size, kHighest);
	const double metres = size / std::sqrt(2.0) / kCells;
	// One more around it, for the slope at the edge.
	constexpr int kAcross = kCells + 3;
	std::vector<double> ground(heights ? kAcross * kAcross : 0);
	for (int i = 0; i < static_cast<int>(ground.size()); ++i)
		ground[i] = height((i % kAcross - 1) / static_cast<double>(kCells), (i / kAcross - 1) / static_cast<double>(kCells));
	const auto at = [&](int column, int row) { return ground.empty() ? 1.0 : ground[(row + 1) * kAcross + column + 1]; };
	const auto level = [&](int column, int row) { return std::max(at(column, row), lowest); };

	// One more row on every side: the same places as the edge, but lower.
	constexpr uint32 kRow = kCells + 3;
	shape.points.reserve(kRow * kRow);
	for (uint32 row = 0; row < kRow; ++row)
		for (uint32 column = 0; column < kRow; ++column)
		{
			const bool rim = row == 0 || column == 0 || row == kRow - 1 || column == kRow - 1;
			const int i = std::clamp<int>(column, 1, kRow - 2) - 1, j = std::clamp<int>(row, 1, kRow - 2) - 1;
			const double u = i / static_cast<double>(kCells), v = j / static_cast<double>(kCells);
			const Double3 position = ToPosition(PlaceIn(tile, u, v), (heights ? level(i, j) : 0.0) - (rim ? drop : 0.0));
			const Double3 out = position.Normalized();
			Double3 normal = out;
			if (heights)
			{
				const Double3 east = Double3{ -out.z, 0.0, out.x }.Normalized(), north = Double3::Cross(east, out);
				normal = (out - east * ((level(i + 1, j) - level(i - 1, j)) / (2.0 * metres))
					- north * ((level(i, j - 1) - level(i, j + 1)) / (2.0 * metres))).Normalized();
			}
			shape.points.push_back({ (position - shape.middle).ToFloat(), normal.ToFloat(), static_cast<float>(u), static_cast<float>(v),
			                         static_cast<float>(at(i, j)) });
		}
	for (uint32 row = 0; row + 1 < kRow; ++row)
		for (uint32 column = 0; column + 1 < kRow; ++column)
		{
			const uint32 a = row * kRow + column, b = a + 1, c = a + kRow, d = c + 1;
			for (const uint32 index : { a, c, b, b, c, d })
				shape.indices.push_back(index);
		}
	return shape;
}

PatchShape ZNFramework::MakeCap(bool north, Heights* heights)
{
	constexpr uint32 kAround = 256, kRings = 8;
	const double side = north ? 1.0 : -1.0;
	PatchShape shape;
	shape.middle = ToPosition({ 0.0, 90.0 * side });
	// As high as the edge of the map there, and evenly to the pole.
	std::vector<double> edge(kAround + 1, 0.0);
	double mean = 0.0;
	for (uint32 i = 0; i <= kAround && heights; ++i)
	{
		edge[i] = heights->Surface({ i * 360.0 / kAround - 180.0, side * kMapEnd }, 3);
		mean += edge[i] / (kAround + 1);
	}
	for (uint32 ring = 0; ring <= kRings; ++ring)
		for (uint32 i = 0; i <= kAround; ++i)
		{
			const double u = i / static_cast<double>(kAround), way = ring / static_cast<double>(kRings);
			const Double3 position = ToPosition({ u * 360.0 - 180.0, side * (kMapEnd + (90.0 - kMapEnd) * way) }, edge[i] + (mean - edge[i]) * way);
			shape.points.push_back({ (position - shape.middle).ToFloat(), position.Normalized().ToFloat(), static_cast<float>(u), north ? 0.0f : 1.0f, 1.0f });
		}
	for (uint32 ring = 0; ring < kRings; ++ring)
		for (uint32 i = 0; i < kAround; ++i)
		{
			const uint32 a = ring * (kAround + 1) + i, b = a + 1, c = a + kAround + 1, d = c + 1;
			for (const uint32 index : { a, c, b, b, c, d })
				shape.indices.push_back(index);
		}
	return shape;
}
