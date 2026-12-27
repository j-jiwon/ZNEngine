#pragma once

namespace ZNSim
{
	class World;

	// Something that changes the world as time passes: physics, water, electricity...
	class Rule
	{
	public:
		virtual ~Rule() = default;

		// The world was just (re)created: drop any state carried over from the previous run.
		virtual void Begin(World& world) {}

		// Advance the world by one fixed step.
		virtual void Step(World& world, float dt) = 0;
	};
}
