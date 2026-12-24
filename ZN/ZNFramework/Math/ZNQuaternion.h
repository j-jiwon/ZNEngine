#pragma once
#include "ZNVector3.h"
#include "ZNMatrix3.h"

namespace ZNFramework
{
	// Unit quaternion. Positive angles are counter-clockwise when looking down the axis toward the
	// origin (right-hand rule). Transform's Euler angles turn the other way; ToEulerDegrees()
	// accounts for that, so its result can be assigned to Transform::rotation directly.
	class ZNQuaternion
	{
	public:
		ZNQuaternion() = default;
		ZNQuaternion(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}

		static ZNQuaternion FromAxisAngle(const ZNVector3& axis, float radians);

		// Shortest-path interpolation, t in [0, 1].
		static ZNQuaternion Slerp(const ZNQuaternion& a, const ZNQuaternion& b, float t);

		// (a * b) applies b first, then a.
		ZNQuaternion operator * (const ZNQuaternion& q) const;

		ZNQuaternion& Normalize();
		ZNVector3 Rotate(const ZNVector3& v) const;

		// Row-vector convention (v * M), same as the rest of the engine.
		ZNMatrix3 ToMatrix() const;
		ZNVector3 ToEulerDegrees() const;

		float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
	};
}
