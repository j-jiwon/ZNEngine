#include "SpaceView.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr double kFlightSeconds = 5.0;

	double Smooth(double share)
	{
		share = std::clamp(share, 0.0, 1.0);
		return share * share * (3.0 - 2.0 * share);
	}

	// 0 up to this distance and 1 from that one on, even in times and not in metres.
	double Between(double distance, double from, double to) { return Smooth(std::log(distance / from) / std::log(to / from)); }

	Double3 Mix(const Double3& a, const Double3& b, double share) { return a * (1.0 - share) + b * share; }

	Double3 Turned(const Double3& direction, const Double3& axis, double angle)
	{
		return direction * std::cos(angle) + Double3::Cross(axis, direction) * std::sin(angle)
			+ axis * (Double3::Dot(axis, direction) * (1.0 - std::cos(angle)));
	}

	// Not straight above a pole: there is no up on the screen.
	Double3 AsideFrom(const Double3& pole, const Double3& direction)
	{
		constexpr double kMost = 0.9994;
		const double along = Double3::Dot(direction, pole);
		if (std::fabs(along) <= kMost)
			return direction;
		Double3 aside = direction - pole * along;
		if (aside.Length() < 1e-6)
			aside = Double3::Cross(pole, std::fabs(pole.x) < 0.9 ? Double3{ 1.0, 0.0, 0.0 } : Double3{ 0.0, 0.0, 1.0 });
		return (pole * std::copysign(kMost, along) + aside.Normalized() * std::sqrt(1.0 - kMost * kMost)).Normalized();
	}
}

void SpaceView::Start(const Double3& eyeFromEarth, const Double3& upBefore, double days)
{
	target = Body::Earth;
	distance = wanted = eyeFromEarth.Length();
	out = eyeFromEarth.Normalized();
	done = 1.0;
	roll = 0.0;
	rises = true;
	const Double3 north = NorthFor(target, distance);
	middle = MiddleFor(target, distance, days);
	Place(north);
	roll = std::atan2(Double3::Dot(upBefore, right), Double3::Dot(upBefore, up));
	Place(north);
}

void SpaceView::GoTo(Body body, double from, double days)
{
	const Double3 north = EclipticNorth();
	if (body == Body::Sun)
	{
		// All paths from above.
		const Double3 level = out - north * Double3::Dot(out, north);
		GoTo(body, from, (level.Length() > 1e-3 ? level.Normalized() : Double3{ 1.0, 0.0, 0.0 }) + north * 0.8);
		return;
	}
	// The bright side, with a little of the night.
	const Double3 toSun = (PositionOf(body, days) * -1.0).Normalized();
	GoTo(body, from, toSun + Double3::Cross(toSun, north) * 0.6 + north * 0.35);
}

void SpaceView::GoTo(Body body, double from, const Double3& side)
{
	before = target;
	beforeDistance = distance;
	beforeOut = out;
	target = body;
	goalOut = side.Normalized();
	rises = false;
	wanted = std::clamp(from, Nearest(), kFarthest);
	highest = 0.0;   // known when it is on its way
	done = 0.0;
}

void SpaceView::Drag(double toRight, double down)
{
	if (done < 1.0)
		return;
	rises = false;
	const Double3 north = NorthFor(target, distance);
	out = Turned(out, north, -3.0 * toRight);
	const double most = std::acos(std::clamp(Double3::Dot(out, north), -1.0, 1.0));   // to the pole
	const double angle = std::clamp(1.8 * down, most - 3.105, most - 0.036);
	out = Turned(out, Double3::Cross(out, north).Normalized(), angle).Normalized();
}

void SpaceView::Zoom(double notches)
{
	if (done >= 1.0)
		wanted = std::clamp(wanted * std::pow(0.8, notches), Nearest(), kFarthest);
}

void SpaceView::Update(double seconds, double days)
{
	roll *= std::exp(-1.5 * seconds);
	if (done >= 1.0)
	{
		distance = wanted + (distance - wanted) * std::exp(-8.0 * seconds);
		if (std::fabs(distance / wanted - 1.0) < 1e-4)
			distance = wanted;
		if (rises)
		{
			// Up to 32 degrees above them, from where all can be seen.
			const Double3 pole = EclipticNorth();
			const double least = std::sin(0.56 * Between(distance, 1.0e9, 6.0e11)), now = Double3::Dot(out, pole);
			if (least > now && distance > 1.0e9)
			{
				const double share = 1.0 - std::exp(-3.0 * seconds);
				const double to = now + (least - now) * share;
				const Double3 level = AsideFrom(pole, out) - pole * Double3::Dot(AsideFrom(pole, out), pole);
				out = pole * to + level.Normalized() * std::sqrt(1.0 - to * to);
			}
		}
		middle = MiddleFor(target, distance, days);
		Place(NorthFor(target, distance));
		return;
	}

	done = std::min(done + seconds / kFlightSeconds, 1.0);
	const Double3 a = MiddleFor(before, beforeDistance, days), b = MiddleFor(target, wanted, days);
	highest = std::max({ beforeDistance, wanted, 0.8 * (b - a).Length() });
	const double middleLog = 0.5 * (std::log(beforeDistance) + std::log(wanted));
	const auto distanceAt = [&](double share) {
		return std::exp(std::log(beforeDistance) * (1.0 - share) + std::log(wanted) * share + (std::log(highest) - middleLog) * 4.0 * share * (1.0 - share)); };

	// Sideways as fast as it is high: otherwise it would rush past what is near.
	const double share = Smooth(done);
	constexpr int kSteps = 128;
	double passed = 0.0, left = 0.0;
	for (int i = 0; i < kSteps; ++i)
	{
		passed += distanceAt(share * (i + 0.5) / kSteps) * share;
		left += distanceAt(share + (1.0 - share) * (i + 0.5) / kSteps) * (1.0 - share);
	}
	distance = done < 1.0 ? distanceAt(share) : wanted;
	middle = done < 1.0 ? a * (left / (passed + left)) + b * (passed / (passed + left)) : b;

	const Double3 north = Mix(NorthFor(before, beforeDistance), NorthFor(target, wanted), share).Normalized();
	// The short way around, evenly. Between opposite sides over the side, not over a pole.
	Double3 axis = Double3::Cross(beforeOut, goalOut);
	const double angle = std::atan2(axis.Length(), Double3::Dot(beforeOut, goalOut));
	if (angle > 2.6)
		axis = Mix(axis, north * (Double3::Dot(axis, north) < 0.0 ? -1.0 : 1.0), (angle - 2.6) / 0.5416);
	out = goalOut;
	if (done < 1.0 && axis.Length() > 1e-9)
		out = Mix(Turned(beforeOut, axis.Normalized(), angle * share), goalOut, share * share).Normalized();
	Place(north);
}

// From far away the Sun is in the middle, whatever it was before.
Double3 SpaceView::MiddleFor(Body body, double from, double days) const
{
	return PositionOf(body, days) * (1.0 - Between(from, 4.0e11, 2.5e12));
}

// Up on the screen is the north of the Earth close to it, and that of the paths of the planets further out.
Double3 SpaceView::NorthFor(Body body, double from) const
{
	const double share = body == Body::Earth ? Between(from, 1.0e8, 3.0e9) : 1.0;
	return Mix({ 0.0, 1.0, 0.0 }, EclipticNorth(), share).Normalized();
}

void SpaceView::Place(const Double3& north)
{
	out = AsideFrom(north, out);
	forward = out * -1.0;
	right = Double3::Cross(north, forward).Normalized();
	up = Double3::Cross(forward, right);
	const Double3 straight = up, side = right;
	up = straight * std::cos(roll) + side * std::sin(roll);
	right = side * std::cos(roll) - straight * std::sin(roll);
	eye = middle + out * distance;
}
