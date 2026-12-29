#pragma once
#include "Heights.h"

namespace ZNFramework
{
	// An eye that looks at a place on the ground: from how far, which way is up on the screen, and how
	// slanted. Places on the screen are from 0 to 1, from the left and from the top.
	class GlobeView
	{
	public:
		static constexpr double kNearest = 200.0, kFarthest = 6.0e7;   // metres from the ground

		void SetAspect(double widthByHeight) { aspect = widthByHeight; }
		// Then it looks at the ground instead of the level of the sea, and the eye stays above it.
		void     SetHeights(Heights* found) { heights = found; }
		Heights* GetHeights() const { return heights; }
		void LookAt(const LongitudeLatitude& place, double distance);
		// Goes there over a few seconds, higher in between when it is far.
		void FlyTo(const LongitudeLatitude& place, double distance);

		// The ground below the mouse stays below it.
		void Grab(double x, double y);
		void Drag(double x, double y);
		void Release() { holding = false; }
		// 1 is one notch of the wheel, closer. The ground at this place stays where it is.
		void Zoom(double notches, double x = 0.5, double y = 0.5);
		void Turn(double headingDegrees, double tiltDegrees);
		void Move(double right, double ahead);   // 1 is as far as the eye is from the ground
		void FaceNorth() { heading = tilt = 0.0; }
		void Update(double seconds);

		const Double3& GetEye() const     { return eye; }
		const Double3& GetRight() const   { return right; }
		const Double3& GetUp() const      { return up; }
		const Double3& GetForward() const { return forward; }
		double GetAltitude() const        { return eye.Length() - kEarthRadius; }   // above the sea
		double GetClearance() const       { return clearance; }                    // above the ground below it
		double GetGroundHeight() const    { return level; }                        // where it looks
		double GetDistance() const        { return distance; }
		double GetHeading() const         { return heading; }
		LongitudeLatitude GetPlace() const { return ToLongitudeLatitude(focus); }
		double GetHalfHeight() const      { return kHalfHeight; }   // tangents of half the view
		double GetHalfWidth() const       { return kHalfHeight * aspect; }

		// The ground that is shown there, as if all of it were as high as where it looks. Given at the
		// level of the sea. False: only sky.
		bool FindGround(double x, double y, Double3& ground) const;

	private:
		static constexpr double kHalfHeight = 0.41421356237;   // 45 degrees from top to bottom

		void Place();
		double HeightBelow(const Double3& position) const;
		void Keep(const Double3& ground, double x, double y);

		Double3 focus = { kEarthRadius, 0.0, 0.0 };
		double  distance = 2.0e7, wanted = 2.0e7;
		double  heading = 0.0, tilt = 0.0;
		double  aspect = 16.0 / 9.0;

		Heights* heights = nullptr;
		double   level = 0.0;               // of the ground where it looks, follows slowly
		double   clearance = 0.0;

		Double3 eye, right, up, forward;
		Double3 held;                       // what is grabbed, or stays while zooming
		bool    holding = false, keeping = false;
		double  lastX = 0.5, lastY = 0.5;

		struct Flight { Double3 from, to; double fromDistance = 0.0, toDistance = 0.0, highest = 0.0, done = 1.0, seconds = 1.0; } flight;
	};
}
