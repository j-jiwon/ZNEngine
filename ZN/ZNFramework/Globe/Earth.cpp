#include "Earth.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kDegree = kPi / 180.0;
}

Double3 ZNFramework::ToPosition(const LongitudeLatitude& place, double height)
{
	const double longitude = place.longitude * kDegree, latitude = place.latitude * kDegree;
	const double around = std::cos(latitude);
	return Double3{ around * std::cos(longitude), std::sin(latitude), around * std::sin(longitude) } * (kEarthRadius + height);
}

LongitudeLatitude ZNFramework::ToLongitudeLatitude(const Double3& position)
{
	return { std::atan2(position.z, position.x) / kDegree, std::atan2(position.y, std::hypot(position.x, position.z)) / kDegree };
}

LongitudeLatitude ZNFramework::PlaceIn(const TileKey& tile, double x, double y)
{
	const double count = std::ldexp(1.0, static_cast<int>(tile.zoom));
	return { (tile.x + x) / count * 360.0 - 180.0,
	         std::atan(std::sinh(kPi * (1.0 - 2.0 * (tile.y + y) / count))) / kDegree };
}

TileKey ZNFramework::TileAt(const LongitudeLatitude& place, uint32 zoom, double& x, double& y)
{
	const double count = static_cast<double>(1u << zoom);
	const double latitude = std::clamp(place.latitude, -kMapEnd, kMapEnd) * kPi / 180.0;
	const double across = std::clamp((place.longitude + 180.0) / 360.0, 0.0, 1.0) * count;
	const double down = std::clamp(0.5 - std::asinh(std::tan(latitude)) / (2.0 * kPi), 0.0, 1.0) * count;
	const TileKey tile = { zoom, static_cast<uint32>(std::min(std::floor(across), count - 1.0)), static_cast<uint32>(std::min(std::floor(down), count - 1.0)) };
	x = across - tile.x;
	y = down - tile.y;
	return tile;
}

double ZNFramework::DaysFromUnix(double seconds)
{
	return seconds / 86400.0 - 10957.5;
}

double ZNFramework::SiderealAngle(double days)
{
	return std::fmod(280.46061837 + 360.98564736629 * days, 360.0) * kDegree;
}

// The short formula of the Astronomical Almanac.
Double3 ZNFramework::SunDirection(double days)
{
	const double anomaly = (357.528 + 0.9856003 * days) * kDegree;
	const double along = (280.460 + 0.9856474 * days + 1.915 * std::sin(anomaly) + 0.020 * std::sin(2.0 * anomaly)) * kDegree;
	const double tilt = (23.439 - 0.0000004 * days) * kDegree;
	const double ascension = std::atan2(std::cos(tilt) * std::sin(along), std::cos(along));
	const double declination = std::asin(std::sin(tilt) * std::sin(along));
	return ToPosition({ (ascension - SiderealAngle(days)) / kDegree, declination / kDegree }).Normalized();
}
