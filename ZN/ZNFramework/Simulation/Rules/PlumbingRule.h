#pragma once
#include "NetworkSolver.h"
#include "ZNFramework/Simulation/Rule.h"
#include <vector>

namespace ZNSim
{
	// Finds how much water runs through every pipe of the world's plumbing, and fills and empties the
	// cisterns. Pressure comes from the mains and from height; pipes, bends and taps use it up. Water is
	// taken to follow a tap at once, which in a house is true within a fraction of a second.
	class PlumbingRule : public Rule
	{
	public:
		void Begin(World& world) override;
		void Step(World& world, float dt) override;

	private:
		void Solve(World& world);
		void Drain(World& world, size_t point, double flow);
		void Fill(World& world, size_t part, float in, float dt);

		// What does not change while the world runs, one per part.
		struct Ends
		{
			int    from = -1, to = -1;   // points, numbered
			double length = 0.0;
		};
		// The way out for waste water, one per point.
		struct Way
		{
			int   part = -1;     // the pipe that leads there
			int   next = -1;     // the point behind it
			float sign = 1.0f;   // against the pipe's own direction: -1
		};
		struct Bowl
		{
			std::vector<float> liters;   // up to each ring
			std::vector<float> areas;    // of each ring, m2
		};
		std::vector<Ends>   ends;
		std::vector<Bowl>   bowls;       // one per part, empty for all but basins
		std::vector<int>    basinAt;     // the basin that catches what falls at a point, or -1
		std::vector<float>  caught;      // l/s into each part
		std::vector<Way>    ways;
		std::vector<double> heights;     // of the points, m
		std::vector<char>   supplied;    // points with pressure: not the drains
		std::vector<double> flows;       // m3/s, one per part
		std::vector<double> pressures;   // at the points, as if they were at height 0, Pa
		std::vector<double> open;        // what the last solution was for, one per part and gravity
		std::vector<double> sums;
		NetworkSolver       solver;
	};
}
