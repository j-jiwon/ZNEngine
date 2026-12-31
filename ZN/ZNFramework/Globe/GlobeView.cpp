#include "GlobeView.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr double kDegree = 3.14159265358979323846 / 180.0;

	// Diving, in metres above the sea.
	constexpr double kDiveBelow = 300.0, kRiseAbove = 400.0;
	constexpr double kSlowWithin = 2.5;
	constexpr double kFastest = 1.3, kFastestToGoal = 5.0;   // on the scale of `way`, a second

	double AltitudeFrom(double way) { return std::copysign(kSlowWithin * std::expm1(std::fabs(way)), way); }
	double WayFrom(double altitude) { return std::copysign(std::log1p(std::fabs(altitude) / kSlowWithin), altitude); }

	double Smooth(double share)
	{
		share = std::clamp(share, 0.0, 1.0);
		return share * share * (3.0 - 2.0 * share);
	}

	// Turns `position` the way that brings `from` to `to`, or a share of that way.
	Double3 TurnLike(const Double3& position, const Double3& from, const Double3& to, double share = 1.0)
	{
		const Double3 a = from.Normalized(), b = to.Normalized();
		const Double3 cross = Double3::Cross(a, b);
		const double sine = cross.Length();
		if (sine < 1e-15)
			return position;
		const Double3 axis = cross * (1.0 / sine);
		const double angle = std::atan2(sine, Double3::Dot(a, b)) * share;
		return position * std::cos(angle) + Double3::Cross(axis, position) * std::sin(angle)
			+ axis * (Double3::Dot(axis, position) * (1.0 - std::cos(angle)));
	}
}

void GlobeView::LookAt(const LongitudeLatitude& place, double from)
{
	focus = ToPosition(place);
	distance = wanted = std::clamp(from, kNearest, kFarthest);
	flight.done = 1.0;
	keeping = holding = diving = goal.isSet = false;
	Place();
}

void GlobeView::SetEye(const Double3& at, const Double3& toRight, const Double3& toUp, const Double3& ahead)
{
	eye = at;
	right = toRight;
	up = toUp;
	forward = ahead;
	diving = false;
	clearance = altitude = eye.Length() - kEarthRadius;
}

void GlobeView::FlyTo(const LongitudeLatitude& place, double from)
{
	if (diving)   // up first
	{
		goal = { place, from, true };
		wantedWay = WayFrom(2.0 * kRiseAbove);
		return;
	}
	flight.from = focus;
	flight.to = ToPosition(place);
	flight.fromDistance = distance;
	flight.toDistance = std::clamp(from, NearestTo(flight.to), kFarthest);
	const double way = (flight.to - flight.from).Length();
	flight.highest = std::max({ flight.fromDistance, flight.toDistance, std::min(way * 1.2, 1.2e7) });
	flight.seconds = 1.5 + 1.2 * std::log10(1.0 + way / 1.0e5);
	flight.done = 0.0;
	keeping = holding = false;
}

void GlobeView::Grab(double x, double y)
{
	lastX = x;
	lastY = y;
	if (diving)
		return;
	flight.done = 1.0;
	wanted = distance;
	keeping = false;
	holding = FindGround(x, y, held);
}

void GlobeView::Drag(double x, double y)
{
	if (diving)
		Turn(2.0 * (lastX - x) * std::atan(GetHalfWidth()) / kDegree, 2.0 * (y - lastY) * std::atan(GetHalfHeight()) / kDegree);
	else if (holding)
		Keep(held, x, y);
	else   // taken by the sky
		Move((lastX - x) * GetHalfWidth(), (y - lastY) * GetHalfHeight());
	lastX = x;
	lastY = y;
}

void GlobeView::Zoom(double notches, double x, double y)
{
	if (diving)
	{
		goal.isSet = false;
		wantedWay = std::clamp(wantedWay - 0.25 * notches, WayFrom(-1.2e4), WayFrom(2.0 * kRiseAbove));
		return;
	}
	flight.done = 1.0;
	keeping = FindGround(x, y, held);
	wanted = std::clamp(wanted * std::pow(0.8, notches), std::min(NearestTo(keeping ? held : focus), distance), kFarthest);
	holding = false;
	lastX = x;
	lastY = y;
}

void GlobeView::Turn(double headingDegrees, double tiltDegrees)
{
	heading = std::remainder(heading + headingDegrees, 360.0);
	tilt = std::clamp(tilt + tiltDegrees, 0.0, diving ? 170.0 : 80.0);
	turnedByHand = turnedByHand || tiltDegrees != 0.0;
	keeping = false;
	Place();
}

void GlobeView::Move(double toRight, double ahead)
{
	const double reach = diving ? 1.5 * (10.0 + std::clamp(std::min(std::fabs(altitude), clearance), 5.0, 400.0)) : std::min(distance, kEarthRadius);
	const Double3 onward = Double3::Cross(right, focus.Normalized());   // level, up on the screen
	focus = (focus + right * (toRight * reach) + onward * (ahead * reach)).Normalized() * kEarthRadius;
	flight.done = 1.0;
	keeping = false;
	Place();
}

void GlobeView::Update(double seconds)
{
	if (diving || StartDiving())
	{
		UpdateDiving(seconds);
		return;
	}
	// Not while the ground is held: it would slip.
	if (const double ground = HeightBelow(focus); level != ground && !holding)
	{
		level = ground + (level - ground) * std::exp(-5.0 * seconds);
		if (std::fabs(level - ground) < 0.01)
			level = ground;
		Place();
	}
	if (flight.done < 1.0)
	{
		flight.done = std::min(flight.done + seconds / flight.seconds, 1.0);
		const double share = Smooth(flight.done);
		focus = TurnLike(flight.from, flight.from, flight.to, share);
		// Between the two distances, and up to the highest halfway. In steps of times, not of metres.
		const double straight = std::log(flight.fromDistance) * (1.0 - share) + std::log(flight.toDistance) * share;
		const double middle = 0.5 * (std::log(flight.fromDistance) + std::log(flight.toDistance));
		distance = wanted = std::exp(straight + (std::log(flight.highest) - middle) * 4.0 * share * (1.0 - share));
		distance = wanted = std::clamp(distance, kNearest, kFarthest);
		Place();
		return;
	}
	if (!holding)   // from the sea over to land
		wanted = std::max(wanted, NearestTo(focus));
	if (distance == wanted)
		return;
	distance = wanted + (distance - wanted) * std::exp(-10.0 * seconds);
	if (std::fabs(distance / wanted - 1.0) < 1e-4)
		distance = wanted;
	Place();
	if (keeping)
		Keep(held, lastX, lastY);
}

bool GlobeView::StartDiving()
{
	const double above = eye.Length() - kEarthRadius;
	if (!heights || flight.done < 1.0 || wanted >= distance || above > kDiveBelow || heights->Ground(ToLongitudeLatitude(eye), 12) > -2.0 * kAboveBottom)
		return false;
	diving = true;
	turnedByHand = false;
	keeping = holding = false;
	focus = eye.Normalized() * kEarthRadius;
	altitude = above;
	way = WayFrom(altitude);
	wantedWay = way - 0.5;
	return true;
}

void GlobeView::UpdateDiving(double seconds)
{
	const double most = (goal.isSet && std::fabs(altitude) > 10.0 ? kFastestToGoal : kFastest) * seconds;
	way += std::clamp((wantedWay - way) * (1.0 - std::exp(-6.0 * seconds)), -most, most);
	if (std::fabs(way - wantedWay) < 1e-4)
		way = wantedWay;
	altitude = AltitudeFrom(way);

	// Looking straight down there is not much to see of the surface: up to the horizon, unless it is turned
	// by hand. And down again before it leaves the sea.
	const double ease = 1.0 - std::exp(-2.0 * seconds);
	const double least = 82.0 * Smooth(1.2 - altitude / 200.0), high = 170.0 - (goal.isSet ? 170.0 : 115.0) * Smooth((altitude - 60.0) / 200.0);
	if (wantedWay < way && altitude > -5.0 && !turnedByHand && tilt < least)
		tilt += (least - tilt) * ease;
	if (tilt > high)
		tilt += (high - tilt) * ease;
	Place();
	if (altitude > kRiseAbove && tilt < 60.0)
		StopDiving();
}

void GlobeView::StopDiving()
{
	// The same eye, seen from where it looks.
	diving = false;
	level = std::max(HeightBelow(focus), 0.0);
	Double3 ground;
	if (FindGround(0.5, 0.5, ground))
	{
		focus = ground;
		distance = (ground * (1.0 + level / kEarthRadius) - eye).Length();
	}
	else
		distance = altitude;
	wanted = distance;
	Place();
	if (goal.isSet)
	{
		goal.isSet = false;
		FlyTo(goal.place, goal.distance);
	}
}

void GlobeView::PlaceDiving()
{
	const double ground = HeightBelow(focus);
	if (altitude < ground + kAboveBottom)
	{
		altitude = ground + kAboveBottom;
		way = WayFrom(altitude);
		wantedWay = std::max(wantedWay, way);
	}
	clearance = altitude - ground;
	eye = focus.Normalized() * (kEarthRadius + altitude);
}

void GlobeView::Place()
{
	// Right at a pole every direction is south.
	const double limit = std::sin(89.9 * kDegree) * kEarthRadius;
	if (std::fabs(focus.y) > limit)
	{
		const double longitude = std::atan2(focus.z, focus.x) / kDegree;
		focus = ToPosition({ longitude, focus.y > 0.0 ? 89.9 : -89.9 });
	}

	// From far away it looks straight at the middle: slanted it would look past the Earth.
	const double most = 80.0 * (1.0 - Smooth(std::log(distance / 3.0e6) / std::log(2.5e7 / 3.0e6)));
	const double slant = (diving ? tilt : std::min(tilt, most)) * kDegree, turn = heading * kDegree;
	const Double3 out = focus.Normalized();
	const Double3 east = Double3{ -out.z, 0.0, out.x }.Normalized();
	const Double3 north = Double3::Cross(east, out);
	const Double3 ahead = north * std::cos(turn) + east * std::sin(turn);

	forward = ahead * std::sin(slant) - out * std::cos(slant);
	up = ahead * std::cos(slant) + out * std::sin(slant);
	right = Double3::Cross(up, forward);
	if (diving)
	{
		PlaceDiving();
		return;
	}
	eye = focus * (1.0 + level / kEarthRadius) - forward * distance;

	// Over a mountain, not through it.
	const double ground = HeightBelow(eye), least = std::min(0.1 * distance, 50.0);
	clearance = eye.Length() - kEarthRadius - ground;
	if (clearance < least)
	{
		eye = eye.Normalized() * (kEarthRadius + ground + least);
		clearance = least;
	}
}

double GlobeView::NearestTo(const Double3& position) const
{
	const LongitudeLatitude place = ToLongitudeLatitude(position);
	if (!nearestToLand || (heights && heights->Ground(place, 12) < -2.0 * kAboveBottom))
		return kNearest;
	return std::max(nearestToLand(place), kNearest);
}

double GlobeView::HeightBelow(const Double3& position) const
{
	return GetGround(ToLongitudeLatitude(position), 12);
}

double GlobeView::GetGround(const LongitudeLatitude& place, uint32 zoom) const
{
	return !heights ? 0.0 : diving ? heights->Ground(place, zoom) : heights->Surface(place, zoom);
}

bool GlobeView::FindGround(double x, double y, Double3& ground) const
{
	const Double3 way = (forward + right * ((2.0 * x - 1.0) * GetHalfWidth()) + up * ((1.0 - 2.0 * y) * GetHalfHeight())).Normalized();
	const double along = Double3::Dot(eye, way);
	const double height = GetAltitude() - level;
	const double inside = along * along - height * (2.0 * (kEarthRadius + level) + height);
	if (inside < 0.0 || along > 0.0)
		return false;
	ground = (eye + way * (-along - std::sqrt(inside))).Normalized() * kEarthRadius;
	return true;
}

void GlobeView::Keep(const Double3& ground, double x, double y)
{
	// North stays where it is on the screen, so one turn of the globe is not exact: a few come close.
	// Looking along the ground a whole step can go too far, back and forth.
	double before = 1e30, share = 1.0;
	for (int i = 0; i < 16; ++i)
	{
		Double3 there;
		if (!FindGround(x, y, there))
			return;
		const double off = (there - ground).Length();
		if (off < distance * 1e-7)
			return;
		if (off > 0.7 * before)
			share *= 0.5;
		before = off;
		focus = TurnLike(focus, there, ground, share);
		Place();
	}
}
