#include "ZNCamera.h"
#include "ZNFramework/Window/ZNInputDef.h"
#include <cmath>

using namespace ZNFramework;

ZNCamera::ZNCamera()
	: viewMatrix(ZNMatrix4())
	, projectionMatrix(ZNMatrix4())
	, position(ZNVector3(0.0f, 0.0f, -5.0f))
	, forward(ZNVector3(0.0f, 0.0f, 1.0f))
	, right(ZNVector3(1.0f, 0.0f, 0.0f))
	, up(ZNVector3(0.0f, 1.0f, 0.0f))
	, pitch(0.0f)
	, yaw(0.0f)
	, autoUpdateView(true)
	, isDragging(false)
	, lastMouseX(0)
	, lastMouseY(0)
{
	UpdateViewMatrix();
}

void ZNFramework::ZNCamera::SetView(const ZNVector3& pos, const ZNVector3& target, const ZNVector3& up)
{
	// DirectX LookAtLH (Left-Handed coordinate system)
	ZNVector3 zAxis = (target - pos).Normalize();  // Forward direction
	ZNVector3 xAxis = ZNVector3::Cross(up, zAxis).Normalize();  // Right direction
	ZNVector3 yAxis = ZNVector3::Cross(zAxis, xAxis).Normalize();  // Up direction

	float tX = -ZNVector3::Dot(xAxis, pos);
	float tY = -ZNVector3::Dot(yAxis, pos);
	float tZ = -ZNVector3::Dot(zAxis, pos);

	// Row-major view matrix for mul(v, M) with row_major in HLSL
	// Rotation is transposed, translation goes in row 3
	ZNMatrix4 mat(
		xAxis.x, yAxis.x, zAxis.x, 0.0f,
		xAxis.y, yAxis.y, zAxis.y, 0.0f,
		xAxis.z, yAxis.z, zAxis.z, 0.0f,
		tX, tY, tZ, 1.0f);

	SetView(mat);
}

void ZNFramework::ZNCamera::SetView(const ZNMatrix4& m)
{
	this->viewMatrix = m;
}

void ZNFramework::ZNCamera::SetProjection(const ZNMatrix4& m)
{
	this->projectionMatrix = m;
}

void ZNFramework::ZNCamera::SetPerspective(float fov, float aspect, float nearZ, float farZ)
{
	// DirectX perspective projection (Left-Handed)
	// For mul(v, M) with row_major in HLSL
	fieldOfView = fov;
	aspectRatio = aspect;
	nearest = nearZ;
	farthest = farZ;
	float yScale = 1.0f / tan(fov / 2.0f);
	float xScale = yScale / aspect;
	float fRange = farZ / (farZ - nearZ);

	ZNMatrix4 mat(
		xScale, 0.0f, 0.0f, 0.0f,
		0.0f, yScale, 0.0f, 0.0f,
		0.0f, 0.0f, fRange, 1.0f,
		0.0f, 0.0f, -fRange * nearZ, 0.0f);

	SetProjection(mat);
}

void ZNFramework::ZNCamera::SetFieldOfView(float fov)
{
	fieldOfView = fov;
	if (aspectRatio > 0.0f)
		SetPerspective(fov, aspectRatio, nearest, farthest);
}

void ZNFramework::ZNCamera::SetOrthographic(float width, float height, float nearZ, float farZ)
{
	// Orthographic projection for mul(v, M) with row_major in HLSL
	// DirectX left-handed, depth range [0, 1]
	ZNMatrix4 mat(
		2.0f / width, 0.0f, 0.0f, 0.0f,
		0.0f, 2.0f / height, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f / (farZ - nearZ), 0.0f,
		0.0f, 0.0f, -nearZ / (farZ - nearZ), 1.0f);

	SetProjection(mat);
}

void ZNCamera::SetReflection(const ZNCamera& of, const ZNVector3& onGlass, const ZNVector3& normal)
{
	*this = of;
	const auto turned = [&](const ZNVector3& v) { return v - normal * (2.0f * ZNVector3::Dot(v, normal)); };
	position = onGlass + turned(of.position - onGlass);
	forward = turned(of.forward);
	right = turned(of.right);   // now to the left of up and forward: pictures in a mirror are the wrong way around
	up = turned(of.up);
	viewMatrix = ZNMatrix4(
		right.x, up.x, forward.x, 0.0f,
		right.y, up.y, forward.y, 0.0f,
		right.z, up.z, forward.z, 0.0f,
		-ZNVector3::Dot(right, position), -ZNVector3::Dot(up, position), -ZNVector3::Dot(forward, position), 1.0f);

	// The glass is the near plane, seen from the camera. Depth grows up to 1 at the farthest corner of the view.
	const float plane[4] = { ZNVector3::Dot(normal, right), ZNVector3::Dot(normal, up), ZNVector3::Dot(normal, forward),
	                         ZNVector3::Dot(normal, position - onGlass) };
	ZNMatrix4& p = projectionMatrix;
	const float corner[4] = { (plane[0] < 0.0f ? -1.0f : 1.0f) / p._11, (plane[1] < 0.0f ? -1.0f : 1.0f) / p._22, 1.0f, (1.0f - p._33) / p._43 };
	const float scale = 1.0f / (plane[0] * corner[0] + plane[1] * corner[1] + plane[2] * corner[2] + plane[3] * corner[3]);
	p._13 = plane[0] * scale;
	p._23 = plane[1] * scale;
	p._33 = plane[2] * scale;
	p._43 = plane[3] * scale;
}

// Camera transform
void ZNCamera::SetPosition(const ZNVector3& pos)
{
	position = pos;
	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::SetRotation(float inPitch, float inYaw, float roll)
{
	// Convert degrees to radians
	const float DEG_TO_RAD = 3.14159265f / 180.0f;
	pitch = inPitch * DEG_TO_RAD;
	yaw = inYaw * DEG_TO_RAD;
	UpdateVectors();
	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::SetTarget(const ZNVector3& target)
{
	ZNVector3 direction = (target - position).Normalize();

	// Calculate pitch and yaw from direction
	pitch = asin(direction.y);
	yaw = atan2(direction.x, direction.z);

	UpdateVectors();
	if (autoUpdateView)
		UpdateViewMatrix();
}

// Camera movement
void ZNCamera::MoveForward(float distance)
{
	position = position + forward * distance;
	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::MoveRight(float distance)
{
	position = position + right * distance;
	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::MoveUp(float distance)
{
	position = position + up * distance;
	if (autoUpdateView)
		UpdateViewMatrix();
}

// Camera rotation
void ZNCamera::RotatePitch(float angle)
{
	pitch += angle;

	// Clamp pitch to avoid gimbal lock
	const float maxPitch = 1.55f; // ~89 degrees
	if (pitch > maxPitch)
		pitch = maxPitch;
	if (pitch < -maxPitch)
		pitch = -maxPitch;

	UpdateVectors();
	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::RotateYaw(float angle)
{
	yaw += angle;
	UpdateVectors();
	if (autoUpdateView)
		UpdateViewMatrix();
}

// Input handling
void ZNCamera::ProcessMovement(const ZNVector3& localIntent, float deltaTime)
{
	// Compose a world-space direction from the camera's own axes, normalize so a diagonal
	// (e.g. W+D) isn't faster than a single axis, then step by moveSpeed * deltaTime.
	ZNVector3 dir = right * localIntent.x + up * localIntent.y + forward * localIntent.z;
	if (level)
		dir = right * localIntent.x + ZNVector3(0.0f, localIntent.y, 0.0f) + ZNVector3::Cross(right, ZNVector3(0.0f, 1.0f, 0.0f)) * localIntent.z;
	float len = dir.Length();
	if (len < 0.0001f)
		return; // no movement keys held this frame

	dir = dir * (1.0f / len);
	position = position + dir * (control.moveSpeed * deltaTime);

	if (autoUpdateView)
		UpdateViewMatrix();
}

void ZNCamera::ProcessMouse(const MouseEvent& event)
{
	const float sensitivity = control.sensitivity;
	if (event.state == MOUSE_STATE::DOWN)
	{
		// Start dragging - initialize last position
		isDragging = true;
		lastMouseX = event.x;
		lastMouseY = event.y;
	}
	else if (event.state == MOUSE_STATE::UP)
	{
		// Stop dragging
		isDragging = false;
	}
	else if (event.state == MOUSE_STATE::MOVE && isDragging)
	{
		// Only rotate while dragging
		float xOffset = static_cast<float>(event.x - lastMouseX) * sensitivity;
		float yOffset = static_cast<float>(event.y - lastMouseY) * sensitivity;

		RotateYaw(xOffset);
		RotatePitch(-yOffset); // Inverted

		lastMouseX = event.x;
		lastMouseY = event.y;
	}
}

ZNVector3 ZNCamera::GetRayThrough(float x, float y) const
{
	return (forward + right * ((2.0f * x - 1.0f) / projectionMatrix._11) + up * ((1.0f - 2.0f * y) / projectionMatrix._22)).Normalize();
}

// Matrix helpers
ZNMatrix4 ZNCamera::ViewProjectionMatrix() const
{
	return viewMatrix * projectionMatrix;
}

ZNMatrix4 ZNCamera::GetMVP(const ZNMatrix4& modelMatrix) const
{
	return modelMatrix * viewMatrix * projectionMatrix;
}

// Update view matrix from position and orientation
void ZNCamera::UpdateViewMatrix()
{
	ZNVector3 target = position + forward;
	SetView(position, target, up);
}

// Update direction vectors from pitch/yaw
void ZNCamera::UpdateVectors()
{
	// Calculate new forward vector
	ZNVector3 newForward;
	newForward.x = sin(yaw) * cos(pitch);
	newForward.y = sin(pitch);
	newForward.z = cos(yaw) * cos(pitch);
	forward = newForward.Normalize();

	// Calculate right and up vectors (DirectX left-handed)
	ZNVector3 worldUp(0.0f, 1.0f, 0.0f);
	right = ZNVector3::Cross(worldUp, forward).Normalize();
	up = ZNVector3::Cross(forward, right).Normalize();
}
