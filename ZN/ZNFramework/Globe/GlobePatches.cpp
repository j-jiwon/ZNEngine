#include "GlobePatches.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr uint32 kCells = 16;       // along each side of a patch
	constexpr uint32 kLargest = 3;      // the zoom to start from

	struct Selection
	{
		const GlobeView& view;
		double pixels;                  // of something as large as it is far away
		double horizon;                 // angle from below the eye to where the ground ends
		uint32 deepest;
		Double3 sides[4];               // pointing into the view
		std::vector<TileKey> found;

		void Add(const TileKey& tile)
		{
			const Double3 middle = ToPosition(PlaceIn(tile, 0.5, 0.5));
			double radius = 0.0;
			for (const auto& [x, y] : { std::pair(0.0, 0.0), std::pair(1.0, 0.0), std::pair(0.0, 1.0), std::pair(1.0, 1.0) })
				radius = std::max(radius, (ToPosition(PlaceIn(tile, x, y)) - middle).Length());

			const Double3 away = middle - view.GetEye();
			const double angle = std::acos(std::clamp(Double3::Dot(view.GetEye().Normalized(), middle.Normalized()), -1.0, 1.0));
			if (angle > horizon + 2.0 * std::asin(std::min(radius / (2.0 * kEarthRadius), 1.0)))
				return;
			for (const Double3& side : sides)
				if (Double3::Dot(side, away) < -radius)
					return;

			const double width = (ToPosition(PlaceIn(tile, 1.0, 0.5)) - ToPosition(PlaceIn(tile, 0.0, 0.5))).Length();
			const double nearest = std::max(away.Length() - radius, view.GetAltitude());
			if (tile.zoom < deepest && width / nearest * pixels > 256.0 * 1.4)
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
	                        std::acos(std::clamp(kEarthRadius / view.GetEye().Length(), 0.0, 1.0)), deepest };
	selection.sides[0] = (view.GetForward() * view.GetHalfWidth() + view.GetRight()).Normalized();
	selection.sides[1] = (view.GetForward() * view.GetHalfWidth() - view.GetRight()).Normalized();
	selection.sides[2] = (view.GetForward() * view.GetHalfHeight() + view.GetUp()).Normalized();
	selection.sides[3] = (view.GetForward() * view.GetHalfHeight() - view.GetUp()).Normalized();
	for (uint32 y = 0; y < 1u << kLargest; ++y)
		for (uint32 x = 0; x < 1u << kLargest; ++x)
			selection.Add({ kLargest, x, y });
	return std::move(selection.found);
}

PatchShape ZNFramework::MakePatch(const TileKey& tile)
{
	PatchShape shape;
	shape.middle = ToPosition(PlaceIn(tile, 0.5, 0.5));
	const double drop = (ToPosition(PlaceIn(tile, 1.0, 1.0)) - ToPosition(PlaceIn(tile, 0.0, 0.0))).Length() * 0.02;

	// One more row on every side: the same places as the edge, but lower.
	constexpr uint32 kRow = kCells + 3;
	shape.points.reserve(kRow * kRow);
	for (uint32 row = 0; row < kRow; ++row)
		for (uint32 column = 0; column < kRow; ++column)
		{
			const bool rim = row == 0 || column == 0 || row == kRow - 1 || column == kRow - 1;
			const double u = (std::clamp(column, 1u, kRow - 2) - 1) / static_cast<double>(kCells);
			const double v = (std::clamp(row, 1u, kRow - 2) - 1) / static_cast<double>(kCells);
			const Double3 position = ToPosition(PlaceIn(tile, u, v), rim ? -drop : 0.0);
			shape.points.push_back({ (position - shape.middle).ToFloat(), position.Normalized().ToFloat(), static_cast<float>(u), static_cast<float>(v) });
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

PatchShape ZNFramework::MakeCap(bool north)
{
	constexpr uint32 kAround = 256, kRings = 8;
	const double side = north ? 1.0 : -1.0;
	PatchShape shape;
	shape.middle = ToPosition({ 0.0, 90.0 * side });
	for (uint32 ring = 0; ring <= kRings; ++ring)
		for (uint32 i = 0; i <= kAround; ++i)
		{
			const double u = i / static_cast<double>(kAround);
			const Double3 position = ToPosition({ u * 360.0 - 180.0, side * (kMapEnd + (90.0 - kMapEnd) * ring / kRings) });
			shape.points.push_back({ (position - shape.middle).ToFloat(), position.Normalized().ToFloat(), static_cast<float>(u), north ? 0.0f : 1.0f });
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
