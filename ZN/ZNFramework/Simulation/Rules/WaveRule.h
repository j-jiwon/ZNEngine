#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include <vector>

namespace ZNSim
{
	// Moves the top of the volumes that have `waves`: things that enter, leave or move through push the
	// water aside, and the waves run on, pass each other and come back from the walls. Fixed solid
	// objects that reach the surface stand in their way. Add it before VolumeRule, which lets things
	// float on the waves.
	//
	// The water is a height at each point of a grid, so there are no breaking waves and no drops. All
	// waves run at the speed of the longest one that fits.
	class WaveRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		// What it keeps for one volume besides the heights; same grid.
		struct Water
		{
			std::vector<float> speed;        // of the surface, upwards
			std::vector<float> pushed;       // water that objects take the place of, as a height
			std::vector<char>  open;         // no fixed object there
			bool               running = false;
		};
		std::vector<Water> waters;           // same order as World::GetVolumes()
		std::vector<float> scratch;
	};
}
