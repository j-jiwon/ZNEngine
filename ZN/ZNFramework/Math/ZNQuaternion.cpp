#include "ZNQuaternion.h"
#include "ZNMath.h"
#include <math.h>

using namespace ZNFramework;

ZNQuaternion ZNQuaternion::FromAxisAngle(const ZNVector3& axis, float radians)
{
	ZNVector3 n = axis;
	n.Normalize();
	if (n.LengthSq() == 0.0f)
		return ZNQuaternion();

	const float s = sinf(radians * 0.5f);
	return ZNQuaternion(n.x * s, n.y * s, n.z * s, cosf(radians * 0.5f));
}

ZNQuaternion ZNQuaternion::Slerp(const ZNQuaternion& a, const ZNQuaternion& b, float t)
{
	float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
	const float sign = dot < 0.0f ? -1.0f : 1.0f;   // q and -q are the same rotation
	dot *= sign;

	float wa = 1.0f - t;
	float wb = t;
	if (dot < 0.9995f)   // nearly equal rotations: the lerp weights above are accurate enough
	{
		const float angle = acosf(dot);
		const float s = sinf(angle);
		wa = sinf(wa * angle) / s;
		wb = sinf(wb * angle) / s;
	}
	wb *= sign;

	ZNQuaternion q(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb);
	return q.Normalize();
}

ZNQuaternion ZNQuaternion::operator*(const ZNQuaternion& q) const
{
	return ZNQuaternion(
		w * q.x + x * q.w + y * q.z - z * q.y,
		w * q.y - x * q.z + y * q.w + z * q.x,
		w * q.z + x * q.y - y * q.x + z * q.w,
		w * q.w - x * q.x - y * q.y - z * q.z);
}

ZNQuaternion& ZNQuaternion::Normalize()
{
	const float length = sqrtf(x * x + y * y + z * z + w * w);
	if (length == 0.0f)
		return *this = ZNQuaternion();

	x /= length; y /= length; z /= length; w /= length;
	return *this;
}

ZNVector3 ZNQuaternion::Rotate(const ZNVector3& v) const
{
	const ZNVector3 axis(x, y, z);
	const ZNVector3 t = ZNVector3::Cross(axis, v) * 2.0f;
	return v + t * w + ZNVector3::Cross(axis, t);
}

ZNMatrix3 ZNQuaternion::ToMatrix() const
{
	return ZNMatrix3(
		1 - 2 * (y * y + z * z), 2 * (x * y + w * z),     2 * (x * z - w * y),
		2 * (x * y - w * z),     1 - 2 * (x * x + z * z), 2 * (y * z + w * x),
		2 * (x * z + w * y),     2 * (y * z - w * x),     1 - 2 * (x * x + y * y));
}

ZNVector3 ZNQuaternion::ToEulerDegrees() const
{
	// Inverse of Transform::GetWorldMatrix()'s RotateX * RotateY * RotateZ.
	const ZNMatrix3 r = ToMatrix();
	const float sinY = fmaxf(-1.0f, fminf(1.0f, -r._13));

	float rx, rz;
	if (fabsf(sinY) < 0.99999f)
	{
		rx = atan2f(-r._23, r._33);
		rz = atan2f(-r._12, r._11);
	}
	else   // gimbal lock: X and Z turn about the same axis, so give it all to X
	{
		rx = atan2f(r._32, r._22);
		rz = 0.0f;
	}
	return ZNVector3(ConvertRadiansToDegrees(rx), ConvertRadiansToDegrees(asinf(sinY)), ConvertRadiansToDegrees(rz));
}
