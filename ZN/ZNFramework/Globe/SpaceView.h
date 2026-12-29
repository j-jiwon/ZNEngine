#pragma once
#include "SolarSystem.h"

namespace ZNFramework
{
	// An eye that looks at one of the bodies from outside, from close by to beyond Pluto. It takes over from
	// GlobeView far above the Earth, and gives back there. Everything stands on the axes of SolarSystem.h.
	class SpaceView
	{
	public:
		static constexpr double kFarthest = 2.0e13;
		static constexpr double kBackAt = 6.0e7;   // from the middle of the Earth: closer than this is for GlobeView

		void SetAspect(double widthByHeight) { aspect = widthByHeight; }
		// From this eye, given from the middle of the Earth, which it looks at.
		void Start(const Double3& eyeFromEarth, const Double3& up, double days);
		// Flies there, high enough in between to see both. `from`: the side to arrive at, as a direction.
		// Without it: where it is bright.
		void GoTo(Body body, double distance, double days);
		void GoTo(Body body, double distance, const Double3& from);

		void Drag(double toRight, double down);   // of the picture, 1 is all of it
		void Zoom(double notches);                // 1 is one notch of the wheel, closer
		void Update(double seconds, double days);

		bool   IsBackAtEarth() const { return target == Body::Earth && done >= 1.0 && wanted < kBackAt && distance < 1.02 * kBackAt; }
		bool   IsFlying() const      { return done < 1.0; }
		Body   GetTarget() const     { return target; }
		double GetDistance() const   { return distance; }   // from the middle of the target
		double GetWanted() const     { return wanted; }     // where it is on the way to

		const Double3& GetEye() const     { return eye; }
		const Double3& GetMiddle() const  { return middle; }   // of the picture
		const Double3& GetRight() const   { return right; }
		const Double3& GetUp() const      { return up; }
		const Double3& GetForward() const { return forward; }
		double GetHalfHeight() const      { return kHalfHeight; }   // tangents of half the view
		double GetHalfWidth() const       { return kHalfHeight * aspect; }

	private:
		static constexpr double kHalfHeight = 0.41421356237;   // as GlobeView

		double  Nearest() const { return target == Body::Earth ? 0.9 * kBackAt : (target == Body::Sun ? 2.6 : 1.4) * InfoOf(target).radius; }
		Double3 MiddleFor(Body body, double from, double days) const;
		Double3 NorthFor(Body body, double from) const;
		void    Place(const Double3& north);

		Body    target = Body::Earth;
		double  distance = 1.0e8, wanted = 1.0e8;
		Double3 out = { 1.0, 0.0, 0.0 };   // from the middle to the eye
		double  roll = 0.0;                // left over from the globe, goes away
		bool    rises = false;             // above the paths of the planets on the way out, until it is dragged
		double  aspect = 16.0 / 9.0;
		Double3 middle, eye, right, up, forward;

		Body    before = Body::Earth;      // where a flight started
		double  beforeDistance = 0.0, highest = 0.0;
		Double3 beforeOut, goalOut;
		double  done = 1.0;
	};
}
