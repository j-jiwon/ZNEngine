#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include <vector>

namespace ZNSim
{
	// Finds how warm the water in the world's plumbing is: it takes its warmth along through the pipes,
	// mixes where they meet, and slowly becomes as warm as the air. Also runs the water heaters, which
	// start when somebody draws hot water. Add it after PlumbingRule and CircuitRule.
	class HeatRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		void Mix(const World& world);
		void Heat(World& world, size_t part, float dt);
		void Cool(World& world, float seconds);

		// What does not change while the world runs, one per part.
		struct Ends
		{
			int   from = -1, to = -1;   // points, numbered
			float cell = 0.0f;          // litres in one of the pieces a pipe is cut into
			std::vector<int>   runs;    // Heater: indices into World::GetObjects()
			std::vector<float> areas;   // Basin: of each ring, m2
		};
		std::vector<Ends>  ends;
		std::vector<float> degrees;     // of the water at the points
		std::vector<float> liters, warmth;   // what flows into the points right now
		std::vector<float> held;        // Basin: litres in the last step
		int                steps = 0;
	};
}
