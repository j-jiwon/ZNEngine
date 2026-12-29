#pragma once
#include "Earth.h"
#include <vector>

namespace ZNFramework
{
	enum class Body : uint32 { Sun, Mercury, Venus, Earth, Moon, Mars, Jupiter, Saturn, Uranus, Neptune, Pluto };
	constexpr uint32 kBodyCount = 11;
	constexpr double kAstronomicalUnit = 1.495978707e11;   // metres, about from the Earth to the Sun

	struct BodyInfo
	{
		const char* name;
		double radius;       // metres, at the equator
		double flattening;   // how much shorter it is to the poles
	};
	const BodyInfo& InfoOf(Body body);

	// Where everything is, from the Sun, in metres. The axes stand still: x points to the equinox, y to the
	// north of the Earth. Time is as in Earth.h. The planets are ellipses that change slowly (E. M. Standish,
	// JPL), good to a few hundredths of a degree from 1800 to 2050, Jupiter and Saturn to a fifth. The Moon is
	// the largest terms of J. Meeus, Astronomical Algorithms.
	Double3 PositionOf(Body body, double days);
	// Its own axes at that time, as those of the Earth: longitude 0, north, 90 degrees east.
	struct BodyAxes { Double3 x, y, z; };
	BodyAxes AxesOf(Body body, double days);
	// One time around, closer together near where it is now, which is the first and the last one. That of
	// the Moon is from the Earth. Empty for the Sun.
	std::vector<Double3> OrbitOf(Body body, double days, uint32 count);
	Double3 EclipticNorth();

	// Between these axes and those of the Earth, which turn with it.
	Double3 TurnToEarth(const Double3& position, double days);
	Double3 TurnFromEarth(const Double3& position, double days);

	// How much of the sun can be seen from there past a ball, 0 to 1. All from the same middle.
	double SunLeft(const Double3& from, const Double3& sun, const Double3& ball, double radius);
}
