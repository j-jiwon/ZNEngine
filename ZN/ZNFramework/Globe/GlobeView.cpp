#include "GlobeView.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr double kDegree = 3.14159265358979323846 / 180.0;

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
	keeping = holding = false;
	Place();
}

void GlobeView::FlyTo(const LongitudeLatitude& place, double from)
{
	flight.from = focus;
	flight.to = ToPosition(place);
	flight.fromDistance = distance;
	flight.toDistance = std::clamp(from, kNearest, kFarthest);
	const double way = (flight.to - flight.from).Length();
	flight.highest = std::max({ flight.fromDistance, flight.toDistance, std::min(way * 1.2, 1.2e7) });
	flight.seconds = 1.5 + 1.2 * std::log10(1.0 + way / 1.0e5);
	flight.done = 0.0;
	keeping = holding = false;
}

void GlobeView::Grab(double x, double y)
{
	flight.done = 1.0;
	wanted = distance;
	keeping = false;
	holding = FindGround(x, y, held);
	lastX = x;
	lastY = y;
}

void GlobeView::Drag(double x, double y)
{
	if (holding)
		Keep(held, x, y);
	else   // taken by the sky
		Move((lastX - x) * GetHalfWidth(), (y - lastY) * GetHalfHeight());
	lastX = x;
	lastY = y;
}

void GlobeView::Zoom(double notches, double x, double y)
{
	flight.done = 1.0;
	wanted = std::clamp(wanted * std::pow(0.8, notches), kNearest, kFarthest);
	keeping = FindGround(x, y, held);
	holding = false;
	lastX = x;
	lastY = y;
}

void GlobeView::Turn(double headingDegrees, double tiltDegrees)
{
	heading = std::remainder(heading + headingDegrees, 360.0);
	tilt = std::clamp(tilt + tiltDegrees, 0.0, 80.0);
	keeping = false;
	Place();
}

void GlobeView::Move(double toRight, double ahead)
{
	const double reach = std::min(distance, kEarthRadius);
	const Double3 onward = Double3::Cross(right, focus.Normalized());   // level, up on the screen
	focus = (focus + right * (toRight * reach) + onward * (ahead * reach)).Normalized() * kEarthRadius;
	flight.done = 1.0;
	keeping = false;
	Place();
}

void GlobeView::Update(double seconds)
{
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
	if (distance == wanted)
		return;
	distance = wanted + (distance - wanted) * std::exp(-10.0 * seconds);
	if (std::fabs(distance / wanted - 1.0) < 1e-4)
		distance = wanted;
	Place();
	if (keeping)
		Keep(held, lastX, lastY);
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
	const double slant = std::min(tilt, most) * kDegree, turn = heading * kDegree;
	const Double3 out = focus.Normalized();
	const Double3 east = Double3{ -out.z, 0.0, out.x }.Normalized();
	const Double3 north = Double3::Cross(east, out);
	const Double3 ahead = north * std::cos(turn) + east * std::sin(turn);

	forward = ahead * std::sin(slant) - out * std::cos(slant);
	up = ahead * std::cos(slant) + out * std::sin(slant);
	right = Double3::Cross(up, forward);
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

double GlobeView::HeightBelow(const Double3& position) const
{
	return heights ? heights->Surface(ToLongitudeLatitude(position), 12) : 0.0;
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
