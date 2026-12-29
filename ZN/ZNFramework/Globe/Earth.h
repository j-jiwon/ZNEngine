#pragma once
#include "Double3.h"
#include "ZNFramework/Core/ZNTypes.h"

namespace ZNFramework
{
	// The Earth is a ball around (0, 0, 0) that does not turn: the sun and the stars go around it instead.
	// y points to the north pole, x to longitude 0 and z to 90 degrees east.
	constexpr double kEarthRadius = 6371000.0;

	struct LongitudeLatitude { double longitude = 0.0, latitude = 0.0; };   // degrees; east and north are positive

	Double3 ToPosition(const LongitudeLatitude& place, double height = 0.0);
	LongitudeLatitude ToLongitudeLatitude(const Double3& position);

	// A square of the map (web Mercator). Zoom 0 is one square with everything, and every zoom cuts each
	// into four. x counts from 180 degrees west, y from the north.
	struct TileKey
	{
		uint32 zoom = 0, x = 0, y = 0;

		TileKey Above(uint32 to) const { return zoom <= to ? *this : TileKey{ to, x >> (zoom - to), y >> (zoom - to) }; }
		TileKey Parent() const { return { zoom - 1, x / 2, y / 2 }; }
		bool operator == (const TileKey& other) const { return zoom == other.zoom && x == other.x && y == other.y; }
		bool operator < (const TileKey& other) const
		{
			return zoom != other.zoom ? zoom < other.zoom : (y != other.y ? y < other.y : x < other.x);
		}
	};
	// The map ends here, north and south.
	constexpr double kMapEnd = 85.0511287798066;
	// (0, 0) is the north-west corner of the square, (1, 1) the south-east one.
	LongitudeLatitude PlaceIn(const TileKey& tile, double x, double y);
	// The other way round: the square of this zoom with the place, and where in it.
	TileKey TileAt(const LongitudeLatitude& place, uint32 zoom, double& x, double& y);

	// Time is in days since noon on 1 January 2000, in UTC.
	double DaysFromUnix(double seconds);
	Double3 SunDirection(double days);   // to about 0.01 degrees
	double  SiderealAngle(double days);  // how far the stars have turned, radians
}
