#include "WaterMesh.h"
#include "../../ZNFramework.h"
#include <algorithm>

using namespace ZNFramework;

void ZNFramework::BuildWaterVertices(const ZNSim::Volume& volume, const ZNSim::Surface& surface, float blend, std::vector<Vertex>& out)
{
	out.clear();
	const int countX = surface.countX, countZ = surface.countZ;
	const ZNVector3 half = volume.shape.halfExtents;
	const float stepX = 2.0f * half.x / (countX - 1), stepZ = 2.0f * half.z / (countZ - 1);
	const auto heightAt = [&](int x, int z) {
		const size_t k = static_cast<size_t>(std::clamp(z, 0, countZ - 1)) * countX + std::clamp(x, 0, countX - 1);
		return surface.previousHeight[k] + (surface.height[k] - surface.previousHeight[k]) * blend;
	};
	const auto place = [&](int x, int z, float y) { return ZNVector3(-half.x + x * stepX, y, -half.z + z * stepZ); };

	for (int z = 0; z < countZ; ++z)
		for (int x = 0; x < countX; ++x)
		{
			const float h = heightAt(x, z);
			const float l = heightAt(x - 1, z), r = heightAt(x + 1, z), n = heightAt(x, z - 1), f = heightAt(x, z + 1);
			const ZNVector3 normal = ZNVector3((l - r) / (2.0f * stepX), 1.0f, (n - f) / (2.0f * stepZ)).Normalize();
			const float crest = std::clamp((h - 0.25f * (l + r + n + f)) / (0.25f * stepX) - 0.15f, 0.0f, 1.0f);
			out.push_back(Vertex(place(x, z, half.y + h), ZNVector4(1.0f - crest, 1, 1, 1), ZNVector2(0, 0), normal));
		}
	const auto side = [&](int x, int z, const ZNVector3& normal) {
		out.push_back(Vertex(place(x, z, half.y + heightAt(x, z)), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), normal));
		out.push_back(Vertex(place(x, z, -half.y), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), normal));
	};
	for (int x = 0; x < countX; ++x) side(x, 0, ZNVector3(0, 0, -1));
	for (int x = 0; x < countX; ++x) side(x, countZ - 1, ZNVector3(0, 0, 1));
	for (int z = 0; z < countZ; ++z) side(0, z, ZNVector3(-1, 0, 0));
	for (int z = 0; z < countZ; ++z) side(countX - 1, z, ZNVector3(1, 0, 0));
}

std::vector<uint32> ZNFramework::BuildWaterIndices(const ZNSim::Surface& surface)
{
	std::vector<uint32> indices;
	const uint32 countX = surface.countX, countZ = surface.countZ;
	for (uint32 z = 0; z + 1 < countZ; ++z)
		for (uint32 x = 0; x + 1 < countX; ++x)
		{
			const uint32 a = z * countX + x;
			indices.insert(indices.end(), { a, a + countX, a + 1, a + 1, a + countX, a + countX + 1 });
		}
	uint32 first = countX * countZ;
	for (const uint32 count : { countX, countX, countZ, countZ })
	{
		for (uint32 i = 0; i + 1 < count; ++i)
		{
			const uint32 a = first + 2 * i;
			indices.insert(indices.end(), { a, a + 1, a + 2, a + 2, a + 1, a + 3 });
		}
		first += 2 * count;
	}
	return indices;
}
