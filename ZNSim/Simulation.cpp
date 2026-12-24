#include "Simulation.h"
#include <algorithm>
#include <utility>

using namespace ZNSim;

namespace
{
	// A long hitch (loading, dragging the window) must not be caught up on all at once: the extra
	// steps would make the next frame slow too, and so on.
	constexpr double kMaxFrameSeconds = 0.1;
}

Simulation::Simulation(WorldDesc desc)
	: initial(std::move(desc)), world(initial)
{
}

void Simulation::AddRule(std::unique_ptr<Rule> rule)
{
	rule->Begin(world);
	rules.push_back(std::move(rule));
}

void Simulation::Advance(double realSeconds)
{
	if (!playing)
		return;

	pending += std::clamp(realSeconds, 0.0, kMaxFrameSeconds) * speed;
	while (pending >= kStepSeconds)
	{
		StepOnce();
		pending -= kStepSeconds;
	}
}

void Simulation::Step(int count)
{
	for (int i = 0; i < count; ++i)
		StepOnce();
	// Show the step just taken rather than the moment before it. Advance() continues from here.
	if (count > 0)
		pending = kStepSeconds;
}

void Simulation::StepOnce()
{
	for (Object& object : world.GetObjects())
		object.previousPose = object.pose;
	for (const auto& rule : rules)
		rule->Step(world, static_cast<float>(kStepSeconds));
	++stepCount;
}

void Simulation::Reset()
{
	world = World(initial);
	stepCount = 0;
	pending = 0.0;
	for (const auto& rule : rules)
		rule->Begin(world);
}

float Simulation::GetBlend() const
{
	return static_cast<float>(std::clamp(pending / kStepSeconds, 0.0, 1.0));
}

Pose Simulation::GetBlendedPose(const Object& object) const
{
	const float t = GetBlend();
	Pose pose;
	pose.position = object.previousPose.position * (1.0f - t) + object.pose.position * t;
	pose.rotation = ZNQuaternion::Slerp(object.previousPose.rotation, object.pose.rotation, t);
	return pose;
}
