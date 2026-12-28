#include "ElevatorRule.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace ZNSim;

namespace
{
	constexpr float kDoorSeconds = 2.0f;     // from closed to open
	constexpr float kHoldSeconds = 4.0f;     // open, after the last one went through
	constexpr float kSpeedUp = 0.5f;         // m/s2, to start and to stop
	constexpr float kStopsHard = 2.0f;       // m/s2, when the valve closes without electricity
	constexpr float kGivesUp = 2.0f;         // s without a pump
	constexpr float kEnough = 0.5f;          // of the electricity it was made for

	// The box around a shape. Good enough for what is not a mesh to be round.
	void Around(const Object& object, ZNVector3& low, ZNVector3& high)
	{
		const auto add = [&](const ZNVector3& corner) {
			const ZNVector3 p = object.pose.position + object.pose.rotation.Rotate(corner);
			low = ZNVector3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
			high = ZNVector3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
		};
		const Shape& shape = object.shape;
		if (shape.type == Shape::Type::Mesh)
		{
			for (const ZNVector3& corner : *shape.triangles)
				add(corner);
			return;
		}
		ZNVector3 half = shape.halfExtents;
		if (shape.type == Shape::Type::Sphere)
			half = ZNVector3(shape.radius, shape.radius, shape.radius);
		else if (shape.type == Shape::Type::Cylinder)
			half = ZNVector3(shape.radius, shape.halfLength, shape.radius);
		else if (shape.type == Shape::Type::Capsule)
			half = ZNVector3(shape.halfLength + shape.radius, shape.radius, shape.radius);
		for (int i = 0; i < 8; ++i)
			add(ZNVector3(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z));
	}

	bool HasPower(const World& world, int object)
	{
		return object < 0 || world.GetObjects()[object].power >= kEnough;
	}
}

void ElevatorRule::Begin(World& world)
{
	std::unordered_map<std::string, int> named;
	const std::vector<Object>& objects = world.GetObjects();
	for (size_t i = 0; i < objects.size(); ++i)
		named[objects[i].name] = static_cast<int>(i);
	const auto find = [&](const std::string& name) {
		const auto found = named.find(name);
		return found == named.end() ? -1 : found->second;
	};

	shafts.clear();
	for (const Elevator& elevator : world.GetElevators())
	{
		Shaft shaft;
		for (const std::string& name : elevator.cab)
			if (const int object = find(name); object >= 0)
				shaft.parts.push_back({ object, objects[object].pose.position, ZNVector3(), -1, true });
		shaft.doorway = { ZNVector3(1e9f, 1e9f, 1e9f), ZNVector3(-1e9f, -1e9f, -1e9f) };
		for (const Elevator::Door& door : elevator.doors)
			if (const int object = find(door.object); object >= 0)
			{
				shaft.parts.push_back({ object, objects[object].pose.position, door.slide, door.stop, door.stop < 0 });
				if (door.stop < 0)
					Around(objects[object], shaft.doorway.low, shaft.doorway.high);
			}
		for (const Elevator::Button& button : elevator.buttons)
			shaft.buttons.push_back(find(button.object));
		shaft.pump = elevator.pump.empty() ? -1 : find(elevator.pump);
		shaft.supply = elevator.supply.empty() ? -1 : find(elevator.supply);
		shafts.push_back(std::move(shaft));
	}
}

// Somebody, or something that moves, where the doors close.
bool ElevatorRule::IsBlocked(const World& world, const Shaft& shaft, float height)
{
	for (const Object& object : world.GetObjects())
	{
		if (!object.moves && !object.walk)
			continue;
		ZNVector3 low(1e9f, 1e9f, 1e9f), high(-1e9f, -1e9f, -1e9f);
		Around(object, low, high);
		if (high.x > shaft.doorway.low.x && low.x < shaft.doorway.high.x && high.z > shaft.doorway.low.z && low.z < shaft.doorway.high.z
			&& high.y > shaft.doorway.low.y + height && low.y < shaft.doorway.high.y + height)
			return true;
	}
	return false;
}

void ElevatorRule::Step(World& world, float dt)
{
	for (size_t i = 0; i < shafts.size(); ++i)
	{
		const Elevator& elevator = world.GetElevators()[i];
		Shaft& shaft = shafts[i];
		Cab& cab = world.GetCabs()[i];
		Run(world, elevator, shaft, cab, dt);

		const float open = cab.open * cab.open * (3.0f - 2.0f * cab.open);   // starts and ends slowly
		for (const Part& part : shaft.parts)
		{
			ZNVector3 position = part.rest;
			if (part.inCab)
				position.y += cab.height;
			if (part.inCab || part.stop == cab.stop)
				position += part.slide * open;
			world.GetObjects()[part.object].pose.position = position;
		}
		for (size_t k = 0; k < shaft.buttons.size(); ++k)
			if (shaft.buttons[k] >= 0)
				world.GetObjects()[shaft.buttons[k]].power = world.IsControlOn(elevator.CallOf(elevator.buttons[k].stop)) ? 1.0f : 0.0f;
	}
}

void ElevatorRule::Run(World& world, const Elevator& elevator, Shaft& shaft, Cab& cab, float dt)
{
	const int count = static_cast<int>(elevator.stops.size());
	if (!HasPower(world, shaft.supply))
	{
		// The valve closes and holds the cab. Doors stay as they are.
		for (int stop = 0; stop < count; ++stop)
			world.SetControl(elevator.CallOf(stop), false);
		if (!elevator.pump.empty())
			world.SetControl(elevator.pump, false);
		cab.velocity = cab.velocity > 0.0f ? (std::max)(0.0f, cab.velocity - kStopsHard * dt) : (std::min)(0.0f, cab.velocity + kStopsHard * dt);
		cab.height = std::clamp(cab.height + cab.velocity * dt, 0.0f, elevator.stops.back());
		cab.doing = Cab::Doing::NoPower;
		shaft.target = -1;
		shaft.withoutPump = 0.0f;
		return;
	}
	if (cab.stop < 0)
	{
		Travel(world, elevator, shaft, cab, dt);
		return;
	}

	// At a stop: the doors first.
	const std::string here = elevator.CallOf(cab.stop);
	const bool blocked = cab.open > 0.0f && IsBlocked(world, shaft, cab.height);
	if (world.IsControlOn(here) || blocked)
	{
		world.SetControl(here, false);
		shaft.opening = true;
		shaft.held = 0.0f;
	}
	if (shaft.opening)
	{
		cab.open = (std::min)(1.0f, cab.open + dt / kDoorSeconds);
		cab.doing = cab.open < 1.0f ? Cab::Doing::Opens : Cab::Doing::Waits;
		if (cab.open == 1.0f && (shaft.held += dt) > kHoldSeconds)
			shaft.opening = false;
		return;
	}
	if (cab.open > 0.0f)
	{
		cab.open = (std::max)(0.0f, cab.open - dt / kDoorSeconds);
		cab.doing = Cab::Doing::Closes;
		return;
	}
	cab.doing = Cab::Doing::Waits;
	for (int stop = 0; stop < count; ++stop)
		if (world.IsControlOn(elevator.CallOf(stop)))
		{
			cab.stop = -1;
			shaft.target = -1;
			Travel(world, elevator, shaft, cab, dt);
			return;
		}
}

void ElevatorRule::Travel(World& world, const Elevator& elevator, Shaft& shaft, Cab& cab, float dt)
{
	const int count = static_cast<int>(elevator.stops.size());
	const auto called = [&](int stop) { return world.IsControlOn(elevator.CallOf(stop)); };
	const auto nearest = [&](auto&& counts) {
		int best = -1;
		for (int stop = 0; stop < count; ++stop)
			if (counts(stop) && (best < 0 || std::fabs(elevator.stops[stop] - cab.height) < std::fabs(elevator.stops[best] - cab.height)))
				best = stop;
		return best;
	};

	// The nearest call on its way that it can still stop at; else, once it stands, any other.
	const float brakes = 0.5f * cab.velocity * cab.velocity / kSpeedUp;
	const float way = shaft.target >= 0 ? elevator.stops[shaft.target] - cab.height : 0.0f;
	if (const int ahead = nearest([&](int stop) {
			const float far = elevator.stops[stop] - cab.height;
			return called(stop) && far * way > 0.0f && std::fabs(far) >= brakes - 1e-4f;
		}); ahead >= 0)
		shaft.target = ahead;
	if (shaft.target < 0)
		shaft.target = nearest(called);
	const auto below = [&](int stop) { return elevator.stops[stop] <= cab.height + 1e-4f; };
	if (shaft.target < 0)
		shaft.target = nearest(below);

	const bool up = elevator.stops[shaft.target] > cab.height;
	const bool pumps = up && HasPower(world, shaft.pump);
	shaft.withoutPump = up && !pumps ? shaft.withoutPump + dt : 0.0f;
	if (!elevator.pump.empty())
		world.SetControl(elevator.pump, up);
	if (shaft.withoutPump > kGivesUp)
	{
		for (int stop = 0; stop < count; ++stop)
			if (elevator.stops[stop] > cab.height)
				world.SetControl(elevator.CallOf(stop), false);
		shaft.target = nearest([&](int stop) { return called(stop) || below(stop); });
		shaft.withoutPump = 0.0f;
		return;
	}

	const float left = std::fabs(elevator.stops[shaft.target] - cab.height);
	float speed = std::fabs(cab.velocity);
	if (up && !pumps)
		speed = (std::max)(0.0f, speed - kStopsHard * dt);
	else
		speed = (std::min)({ speed + kSpeedUp * dt, elevator.speed, std::sqrt(2.0f * kSpeedUp * left) + 1e-3f });
	cab.velocity = up ? speed : -speed;
	cab.doing = up ? Cab::Doing::GoesUp : Cab::Doing::GoesDown;
	if (speed * dt < left)
	{
		cab.height += cab.velocity * dt;
		return;
	}
	// There.
	cab.height = elevator.stops[shaft.target];
	cab.velocity = 0.0f;
	cab.stop = shaft.target;
	shaft.target = -1;
	shaft.opening = true;
	shaft.held = 0.0f;
	world.SetControl(elevator.CallOf(cab.stop), false);
	if (!elevator.pump.empty())
		world.SetControl(elevator.pump, false);
}
