#include "DriveRule.h"
#include "ZNFramework/Math/ZNMath.h"
#include <algorithm>

using namespace ZNSim;

void DriveRule::Begin(World& world)
{
	parts.clear();
	for (const Object& object : world.GetObjects())
		parts.push_back({ object.pose });
}

void DriveRule::Step(World& world, float dt)
{
	std::vector<Object>& objects = world.GetObjects();
	for (size_t i = 0; i < parts.size(); ++i)
	{
		Object& object = objects[i];
		if (!object.drive)
			continue;

		const Drive& drive = *object.drive;
		Part& part = parts[i];
		if (world.IsControlOn(drive.control))
		{
			part.amount = (std::min)(1.0f, part.amount + dt / drive.pressSeconds);
			part.returnSpeed = part.amount / drive.releaseSeconds;
		}
		else
			part.amount = (std::max)(0.0f, part.amount - part.returnSpeed * dt);

		const ZNQuaternion turn = ZNQuaternion::FromAxisAngle(
			drive.axis, ConvertDegreesToRadians(drive.degrees * part.amount));
		object.pose.position = drive.pivot + turn.Rotate(part.rest.position - drive.pivot) + drive.slide * part.amount;
		object.pose.rotation = turn * part.rest.rotation;
	}
}
