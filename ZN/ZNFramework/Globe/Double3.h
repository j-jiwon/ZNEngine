#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include <cmath>

namespace ZNFramework
{
	// A place on or around the Earth, in metres. In floats the ground is only known to half a metre, which
	// shakes on the screen: subtract two of these first, and make a float of the difference.
	struct Double3
	{
		double x = 0.0, y = 0.0, z = 0.0;

		Double3 operator + (const Double3& other) const { return { x + other.x, y + other.y, z + other.z }; }
		Double3 operator - (const Double3& other) const { return { x - other.x, y - other.y, z - other.z }; }
		Double3 operator * (double factor) const { return { x * factor, y * factor, z * factor }; }
		double  Length() const { return std::sqrt(Dot(*this, *this)); }
		Double3 Normalized() const { return *this * (1.0 / Length()); }
		ZNVector3 ToFloat() const { return ZNVector3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)); }

		static double Dot(const Double3& a, const Double3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		static Double3 Cross(const Double3& a, const Double3& b)
		{
			return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
		}
	};
}
