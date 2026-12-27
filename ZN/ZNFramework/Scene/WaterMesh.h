#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Simulation/World.h"
#include <vector>

namespace ZNFramework
{
	struct Vertex;

	// The mesh of a volume whose surface moves (ZNSim::WaveRule): a grid for the top, then a strip down
	// each of the four sides. Positions are around the volume's middle. `blend` is how far the moment is
	// between the last two steps.
	void BuildWaterVertices(const ZNSim::Volume& volume, const ZNSim::Surface& surface, float blend, std::vector<Vertex>& out);
	std::vector<uint32> BuildWaterIndices(const ZNSim::Surface& surface);
}
