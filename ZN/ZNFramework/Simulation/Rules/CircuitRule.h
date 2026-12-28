#pragma once
#include "NetworkSolver.h"
#include "ZNFramework/Simulation/Rule.h"
#include <vector>

namespace ZNSim
{
	// Finds the voltages and currents in the world's circuit, and tells the objects that use or carry
	// electricity how much that is (Object::power). Sources are steady: what mains does 60 times a second
	// evens out in a lamp anyway. Also trips the breakers.
	class CircuitRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		bool Changed(const World& world);
		void Solve(World& world);
		void WatchBreakers(World& world, float dt);

		// What does not change while the world runs, one per part.
		struct Ends
		{
			int from = 0, to = 0;   // points, numbered
			std::vector<int> objects;   // indices into World::GetObjects()
		};
		std::vector<Ends>   ends;
		int                 pointCount = 0;

		// What the last answer was found for: a house has hundreds of parts, and mostly nothing happens.
		struct Values
		{
			float volts = 0.0f, ohms = 0.0f, watts = 0.0f;
			bool  connects = false;
			bool operator==(const Values&) const = default;
		};
		std::vector<Values> values;   // one per part
		unsigned            controlChanges = 0;

		std::vector<int>    island;   // per point: a point it is connected to, itself for the one that counts as 0 V
		std::vector<double> volts;
		NetworkSolver       solver;
	};
}
