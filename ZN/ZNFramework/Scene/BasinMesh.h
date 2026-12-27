#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNFramework
{
	struct Vertex;

	// How the water in a basin moves. The simulation only knows how much there is; this is for the eye.
	struct BasinMotion
	{
		ZNVector3 middle;            // where it falls in, from the deepest point. Rings of ripples start here
		float     ripples = 0.0f;    // height of them, m
		float     swirl = 0.0f;      // of a toilet: 1 while the water is sucked out
		float     time = 0.0f;       // s
	};

	// The surface of `depth` metres of water in a basin, around its deepest point.
	void BuildBasinVertices(const ZNSim::PipePart& basin, float depth, const BasinMotion& motion, std::vector<Vertex>& out);
	std::vector<uint32> BuildBasinIndices();

	// Water that falls straight down from the origin: the faster, the thinner. `liters` a second.
	void BuildJetVertices(float liters, float length, float time, std::vector<Vertex>& out);
	std::vector<uint32> BuildJetIndices();

	// How high the wall of a basin is at this distance from its deepest point.
	float BasinWallAt(const ZNSim::PipePart& basin, float x, float z);
}
