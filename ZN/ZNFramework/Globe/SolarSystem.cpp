#include "SolarSystem.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr double kPi = 3.14159265358979323846;
	constexpr double kDegree = kPi / 180.0;
	constexpr double kTilt = 23.4392911 * kDegree;
	constexpr double kCentury = 36525.0;
	constexpr double kClocks = 69.0 / 86400.0;   // the planets keep an even time, clocks follow the turning Earth
	constexpr double kPrecession = 1.39697;      // degrees a century: the equinox moves

	constexpr BodyInfo kInfos[kBodyCount] = {
		{ "Sun", 6.957e8, 0.0 }, { "Mercury", 2.4397e6, 0.0 }, { "Venus", 6.0518e6, 0.0 }, { "Earth", kEarthRadius, 0.0 }, { "Moon", 1.7374e6, 0.0 },
		{ "Mars", 3.3962e6, 0.00589 }, { "Jupiter", 7.1492e7, 0.06487 }, { "Saturn", 6.0268e7, 0.09796 }, { "Uranus", 2.5559e7, 0.02293 },
		{ "Neptune", 2.4764e7, 0.01708 }, { "Pluto", 1.1883e6, 0.0 } };

	// Size in astronomical units, how long the ellipse is, slope, and where: mean longitude, that of the
	// nearest place to the Sun, and of the crossing to the north. In degrees, at 2000 and more in a century.
	struct Ellipse { double size, eccentricity, slope, along, nearest, crossing; };
	struct Changing { Ellipse at2000, inCentury; };
	constexpr Changing kEllipses[kBodyCount] = {
		{},
		{ { 0.38709927, 0.20563593, 7.00497902, 252.25032350, 77.45779628, 48.33076593 }, { 0.00000037, 0.00001906, -0.00594749, 149472.67411175, 0.16047689, -0.12534081 } },
		{ { 0.72333566, 0.00677672, 3.39467605, 181.97909950, 131.60246718, 76.67984255 }, { 0.00000390, -0.00004107, -0.00078890, 58517.81538729, 0.00268329, -0.27769418 } },
		{ { 1.00000261, 0.01671123, -0.00001531, 100.46457166, 102.93768193, 0.0 }, { 0.00000562, -0.00004392, -0.01294668, 35999.37244981, 0.32327364, 0.0 } },
		{},
		{ { 1.52371034, 0.09339410, 1.84969142, -4.55343205, -23.94362959, 49.55953891 }, { 0.00001847, 0.00007882, -0.00813131, 19140.30268499, 0.44441088, -0.29257343 } },
		{ { 5.20288700, 0.04838624, 1.30439695, 34.39644051, 14.72847983, 100.47390909 }, { -0.00011607, -0.00013253, -0.00183714, 3034.74612775, 0.21252668, 0.20469106 } },
		{ { 9.53667594, 0.05386179, 2.48599187, 49.95424423, 92.59887831, 113.66242448 }, { -0.00125060, -0.00050991, 0.00193609, 1222.49362201, -0.41897216, -0.28867794 } },
		{ { 19.18916464, 0.04725744, 0.77263783, 313.23810451, 170.95427630, 74.01692503 }, { -0.00196176, -0.00004397, -0.00242939, 428.48202785, 0.40805281, 0.04240589 } },
		{ { 30.06992276, 0.00859048, 1.77004347, -55.12002969, 44.96476227, 131.78422574 }, { 0.00026291, 0.00005105, 0.00035372, 218.45945325, -0.32241464, -0.00508664 } },
		{ { 39.48211675, 0.24882730, 17.14001206, 238.92903833, 224.06891629, 110.30393684 }, { -0.00031596, 0.00005170, 0.00004818, 145.20780515, -0.04062942, -0.01183482 } } };

	// Where north points (right ascension, declination), and the turning: at 2000 and in a day.
	struct Turning { double ascension, declination, at2000, inDay; };
	constexpr Turning kTurnings[kBodyCount] = {
		{ 286.13, 63.87, 84.176, 14.1844 }, { 281.01, 61.45, 329.55, 6.1385025 }, { 272.76, 67.16, 160.20, -1.4813688 }, { 0.0, 90.0, 0.0, 0.0 }, {},
		{ 317.681, 52.887, 176.630, 350.89198226 }, { 268.057, 64.495, 284.95, 870.536 }, { 40.589, 83.537, 38.90, 810.7939024 },
		{ 257.311, -15.175, 203.81, -501.1600928 }, { 299.36, 43.46, 253.18, 536.3128492 }, { 132.993, -6.163, 302.695, 56.3625225 } };

	// Multiples of four angles, then millionths of a degree and metres.
	struct MoonTerm { int8_t d, m, n, f; int32 along, away; };
	constexpr MoonTerm kMoonAlong[] = {
		{ 0, 0, 1, 0, 6288774, -20905355 }, { 2, 0, -1, 0, 1274027, -3699111 }, { 2, 0, 0, 0, 658314, -2955968 }, { 0, 0, 2, 0, 213618, -569925 },
		{ 0, 1, 0, 0, -185116, 48888 }, { 0, 0, 0, 2, -114332, -3149 }, { 2, 0, -2, 0, 58793, 246158 }, { 2, -1, -1, 0, 57066, -152138 },
		{ 2, 0, 1, 0, 53322, -170733 }, { 2, -1, 0, 0, 45758, -204586 }, { 0, 1, -1, 0, -40923, -129620 }, { 1, 0, 0, 0, -34720, 108743 },
		{ 0, 1, 1, 0, -30383, 104755 }, { 2, 0, 0, -2, 15327, 10321 }, { 0, 0, 1, 2, -12528, 0 }, { 0, 0, 1, -2, 10980, 79661 },
		{ 4, 0, -1, 0, 10675, -34782 }, { 0, 0, 3, 0, 10034, -23210 }, { 4, 0, -2, 0, 8548, -21636 }, { 2, 1, -1, 0, -7888, 24208 },
		{ 2, 1, 0, 0, -6766, 30824 }, { 1, 0, -1, 0, -5163, -8379 }, { 1, 1, 0, 0, 4987, -16675 }, { 2, -1, 1, 0, 4036, -12831 },
		{ 2, 0, 2, 0, 3994, -10445 }, { 4, 0, 0, 0, 3861, -11650 }, { 2, 0, -3, 0, 3665, 14403 }, { 0, 1, -2, 0, -2689, -7003 },
		{ 2, 0, -1, 2, -2602, 0 }, { 2, -1, -2, 0, 2390, 10056 }, { 1, 0, 1, 0, -2348, 6322 }, { 2, -2, 0, 0, 2236, -9884 } };
	constexpr MoonTerm kMoonNorth[] = {
		{ 0, 0, 0, 1, 5128122 }, { 0, 0, 1, 1, 280602 }, { 0, 0, 1, -1, 277693 }, { 2, 0, 0, -1, 173237 }, { 2, 0, -1, 1, 55413 },
		{ 2, 0, -1, -1, 46271 }, { 2, 0, 0, 1, 32573 }, { 0, 0, 2, 1, 17198 }, { 2, 0, 1, -1, 9266 }, { 0, 0, 2, -1, 8822 },
		{ 2, -1, 0, -1, 8216 }, { 2, 0, -2, -1, 4324 }, { 2, 0, 1, 1, 4200 }, { 2, 1, 0, -1, -3359 }, { 2, -1, -1, 1, 2463 },
		{ 2, -1, 0, 1, 2211 }, { 2, -1, -1, -1, 2065 }, { 0, 1, -1, -1, -1870 }, { 4, 0, -1, -1, 1828 }, { 0, 1, 0, 1, -1794 },
		{ 0, 0, 0, 3, -1749 }, { 0, 1, -1, 1, -1565 }, { 1, 0, 0, 1, -1491 }, { 0, 1, 1, 1, -1475 }, { 0, 1, 1, -1, -1410 },
		{ 0, 1, 0, -1, -1344 }, { 1, 0, 0, -1, -1335 } };

	// From along and across the path of the Earth: x to the equinox, y 90 degrees further, z north of it.
	Double3 FromEcliptic(double x, double y, double z)
	{
		return { x, y * std::sin(kTilt) + z * std::cos(kTilt), y * std::cos(kTilt) - z * std::sin(kTilt) };
	}

	Ellipse EllipseOf(Body body, double days)
	{
		const Changing& c = kEllipses[static_cast<uint32>(body)];
		const double t = (days + kClocks) / kCentury;
		return { c.at2000.size + c.inCentury.size * t, c.at2000.eccentricity + c.inCentury.eccentricity * t, c.at2000.slope + c.inCentury.slope * t,
		         c.at2000.along + (c.inCentury.along + kPrecession) * t, c.at2000.nearest + (c.inCentury.nearest + kPrecession) * t,
		         c.at2000.crossing + (c.inCentury.crossing + kPrecession) * t };
	}

	// Of an even turning, and as seen from the middle of the ellipse.
	double Anomaly(const Ellipse& e)
	{
		const double mean = std::remainder(e.along - e.nearest, 360.0) * kDegree;
		double around = mean + e.eccentricity * std::sin(mean);
		for (int i = 0; i < 8; ++i)
			around -= (around - e.eccentricity * std::sin(around) - mean) / (1.0 - e.eccentricity * std::cos(around));
		return around;
	}

	Double3 On(const Ellipse& e, double around)
	{
		const double x = e.size * (std::cos(around) - e.eccentricity), y = e.size * std::sqrt(1.0 - e.eccentricity * e.eccentricity) * std::sin(around);
		const double w = (e.nearest - e.crossing) * kDegree, o = e.crossing * kDegree, i = e.slope * kDegree;
		const double a = x * std::cos(w) - y * std::sin(w), b = x * std::sin(w) + y * std::cos(w);
		return FromEcliptic(a * std::cos(o) - b * std::cos(i) * std::sin(o), a * std::sin(o) + b * std::cos(i) * std::cos(o), b * std::sin(i)) * kAstronomicalUnit;
	}

	Double3 MoonFromEarth(double days)
	{
		const double t = (days + kClocks) / kCentury;
		const double mean = (218.3164477 + 481267.88123421 * t - 0.0015786 * t * t) * kDegree;
		const double d = (297.8501921 + 445267.1114034 * t - 0.0018819 * t * t) * kDegree;
		const double m = (357.5291092 + 35999.0502909 * t - 0.0001536 * t * t) * kDegree;
		const double n = (134.9633964 + 477198.8675055 * t + 0.0087414 * t * t) * kDegree;
		const double f = (93.2720950 + 483202.0175233 * t - 0.0036539 * t * t) * kDegree;
		const double venus = (119.75 + 131.849 * t) * kDegree;
		const auto angle = [&](const MoonTerm& term) { return term.d * d + term.m * m + term.n * n + term.f * f; };
		const auto rounder = [&](const MoonTerm& term) { return std::pow(1.0 - 0.002516 * t, std::abs(term.m)); };   // the path of the Earth gets
		double along = 3958.0 * std::sin(venus) + 1962.0 * std::sin(mean - f), away = 385000560.0;
		for (const MoonTerm& term : kMoonAlong)
		{
			along += term.along * rounder(term) * std::sin(angle(term));
			away += term.away * rounder(term) * std::cos(angle(term));
		}
		double north = -2235.0 * std::sin(mean) + 382.0 * std::sin((313.45 + 481266.484 * t) * kDegree)
			+ 175.0 * (std::sin(venus - f) + std::sin(venus + f)) + 127.0 * std::sin(mean - n) - 115.0 * std::sin(mean + n);
		for (const MoonTerm& term : kMoonNorth)
			north += term.along * rounder(term) * std::sin(angle(term));
		const double longitude = mean + along * 1e-6 * kDegree, latitude = north * 1e-6 * kDegree;
		return FromEcliptic(std::cos(latitude) * std::cos(longitude), std::cos(latitude) * std::sin(longitude), std::sin(latitude)) * away;
	}

	// The same sun as everywhere else.
	Double3 EarthFromSun(double days)
	{
		const double anomaly = (357.528 + 0.9856003 * days) * kDegree;
		const double away = 1.00014 - 0.01671 * std::cos(anomaly) - 0.00014 * std::cos(2.0 * anomaly);
		return TurnFromEarth(SunDirection(days), days) * (-away * kAstronomicalUnit);
	}
}

const BodyInfo& ZNFramework::InfoOf(Body body)
{
	return kInfos[static_cast<uint32>(body)];
}

Double3 ZNFramework::EclipticNorth()
{
	return FromEcliptic(0.0, 0.0, 1.0);
}

Double3 ZNFramework::PositionOf(Body body, double days)
{
	if (body == Body::Sun)
		return {};
	if (body == Body::Earth)
		return EarthFromSun(days);
	if (body == Body::Moon)
		return EarthFromSun(days) + MoonFromEarth(days);
	const Ellipse e = EllipseOf(body, days);
	return On(e, Anomaly(e));
}

BodyAxes ZNFramework::AxesOf(Body body, double days)
{
	if (body == Body::Moon)
	{
		// Always the same side to us. The wobble is left out.
		const Double3 north = EclipticNorth(), toEarth = (MoonFromEarth(days) * -1.0).Normalized();
		const Double3 x = (toEarth - north * Double3::Dot(toEarth, north)).Normalized();
		return { x, north, Double3::Cross(x, north) };
	}
	if (body == Body::Earth)
		return { TurnFromEarth({ 1.0, 0.0, 0.0 }, days), { 0.0, 1.0, 0.0 }, TurnFromEarth({ 0.0, 0.0, 1.0 }, days) };
	const Turning& turning = kTurnings[static_cast<uint32>(body)];
	const double a = turning.ascension * kDegree, d = turning.declination * kDegree;
	const double w = std::fmod(turning.at2000 + turning.inDay * days, 360.0) * kDegree;
	const Double3 north = { std::cos(d) * std::cos(a), std::sin(d), std::cos(d) * std::sin(a) };
	const Double3 start = { -std::sin(a), 0.0, std::cos(a) };                // where its equator crosses ours
	const Double3 further = Double3::Cross(start, north);
	const Double3 x = start * std::cos(w) + further * std::sin(w);
	return { x, north, Double3::Cross(x, north) };
}

std::vector<Double3> ZNFramework::OrbitOf(Body body, double days, uint32 count)
{
	std::vector<Double3> points;
	if (body == Body::Sun || count < 2)
		return points;
	points.reserve(count);
	const Ellipse e = body == Body::Moon ? Ellipse{} : EllipseOf(body, days);
	const double now = body == Body::Moon ? 0.0 : Anomaly(e);
	for (uint32 i = 0; i < count; ++i)
	{
		const double share = 2.0 * i / (count - 1) - 1.0;
		const double around = share * (0.15 + 0.85 * share * share);
		// Half a turn back to half a turn on.
		points.push_back(body == Body::Moon ? MoonFromEarth(days + 13.66 * around) : On(e, now + kPi * around));
	}
	// Not where the short formula has the Earth, but through it.
	if (body == Body::Earth)
	{
		const Double3 off = EarthFromSun(days) - On(e, now);
		for (Double3& point : points)
			point = point + off;
	}
	return points;
}

Double3 ZNFramework::TurnToEarth(const Double3& position, double days)
{
	const double turned = SiderealAngle(days), c = std::cos(turned), s = std::sin(turned);
	return { position.x * c + position.z * s, position.y, position.z * c - position.x * s };
}

Double3 ZNFramework::TurnFromEarth(const Double3& position, double days)
{
	const double turned = SiderealAngle(days), c = std::cos(turned), s = std::sin(turned);
	return { position.x * c - position.z * s, position.y, position.z * c + position.x * s };
}

// Must match SunLeft in atmosphere.hlsli.
double ZNFramework::SunLeft(const Double3& from, const Double3& sun, const Double3& ball, double radius)
{
	const Double3 toSun = sun - from, toBall = ball - from;
	const double sunAway = toSun.Length(), away = toBall.Length();
	if (away >= sunAway || Double3::Dot(toSun, toBall) <= 0.0)
		return 1.0;
	const double apart = Double3::Cross(toSun, toBall).Length() / (sunAway * away);
	const double sunSize = InfoOf(Body::Sun).radius / sunAway, ballSize = radius / away;
	const double least = std::fabs(sunSize - ballSize), most = sunSize + ballSize;
	const double share = std::clamp((most - apart) / (most - least), 0.0, 1.0);
	return 1.0 - std::min(ballSize * ballSize / (sunSize * sunSize), 1.0) * share * share * (3.0 - 2.0 * share);
}
