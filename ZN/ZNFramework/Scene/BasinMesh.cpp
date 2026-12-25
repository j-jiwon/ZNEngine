#include "BasinMesh.h"
#include "../../ZNFramework.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

namespace
{
	constexpr float kPi = 3.14159265f;
	constexpr int   kSpokes = 48, kCircles = 24;    // of a surface
	constexpr int   kSides = 10, kRows = 24;        // of a jet
	constexpr float kIntoWall = 0.003f;             // so that no gap shows between the water and the wall, m
	constexpr float kSpout = 0.007f;                // radius, m

	// From the deepest point to the wall, at a height above it.
	float WallDistance(const ZNSim::PipePart& basin, float height, float angle)
	{
		const auto& rings = basin.rings;
		size_t next = 0;
		while (next < rings.size() && rings[next].height < height)
			++next;
		if (next == 0)
			return rings.front().RadiusAt(angle);
		if (next == rings.size())
			return rings.back().RadiusAt(angle);
		const float part = (height - rings[next - 1].height) / (rings[next].height - rings[next - 1].height);
		return rings[next - 1].RadiusAt(angle) * (1.0f - part) + rings[next].RadiusAt(angle) * part;
	}
}

float ZNFramework::BasinWallAt(const ZNSim::PipePart& basin, float x, float z)
{
	const float angle = std::atan2(z, x), distance = std::sqrt(x * x + z * z);
	float below = 0.0f, inside = 0.0f;
	for (const ZNSim::PipePart::Ring& ring : basin.rings)
	{
		const float radius = ring.RadiusAt(angle);
		if (radius >= distance)
			return radius > inside && below > 0.0f ? below + (ring.height - below) * (distance - inside) / (radius - inside) : 0.0f;
		below = ring.height;
		inside = radius;
	}
	return below;
}

void ZNFramework::BuildBasinVertices(const ZNSim::PipePart& basin, float depth, const BasinMotion& motion, std::vector<Vertex>& out)
{
	out.clear();
	ZNVector3 wall[kSpokes];
	float width = 0.0f;
	for (int i = 0; i < kSpokes; ++i)
	{
		const float angle = 2.0f * kPi * i / kSpokes, distance = WallDistance(basin, depth, angle) + kIntoWall;
		wall[i] = ZNVector3(distance * std::cos(angle), 0.0f, distance * std::sin(angle));
		width = (std::max)(width, distance);
	}
	// Ripples start where the water falls in, if that is in the water and not on the wall.
	const float spot = std::sqrt(motion.middle.x * motion.middle.x + motion.middle.z * motion.middle.z);
	const bool  falls = spot < 0.8f * WallDistance(basin, depth, std::atan2(motion.middle.z, motion.middle.x));
	const ZNVector3 middle = falls ? ZNVector3(motion.middle.x, 0.0f, motion.middle.z) : ZNVector3();
	const float wave = std::clamp(0.2f * width, 0.03f, 0.10f), number = 2.0f * kPi / wave;
	const float fade = 2.5f * wave, turning = number * 0.25f;   // they run outwards at 0.25 m/s
	const float ripples = (std::min)(motion.ripples, 0.3f * depth);

	const auto heightAt = [&](float distance, float angle) {
		const float phase = number * distance - turning * motion.time + 3.0f * motion.swirl * angle;
		const float start = (std::min)(distance / (0.3f * wave), 1.0f);
		return ripples * std::exp(-distance / fade) * start * std::sin(phase)
			- motion.swirl * (std::min)(0.03f, 0.5f * depth) * std::exp(-distance * distance / (0.03f * 0.03f));
	};
	out.push_back(Vertex(ZNVector3(middle.x, depth + heightAt(0.0f, 0.0f), middle.z), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), ZNVector3(0, 1, 0)));
	for (int ring = 1; ring <= kCircles; ++ring)
		for (int i = 0; i < kSpokes; ++i)
		{
			const float part = static_cast<float>(ring) / kCircles, inward = 0.35f * part + 0.65f * part * part;   // closer together in the middle
			const ZNVector3 way = wall[i] - middle;
			const float whole = way.Length(), distance = inward * whole, angle = std::atan2(way.z, way.x);
			const ZNVector3 out1 = way * (1.0f / whole), side(-out1.z, 0.0f, out1.x);
			const float height = heightAt(distance, angle);
			const float slope = (heightAt(distance + 0.002f, angle) - heightAt(distance - 0.002f, angle)) / 0.004f;
			const float turn = (heightAt(distance, angle + 0.02f) - heightAt(distance, angle - 0.02f)) / (0.04f * (std::max)(distance, 0.01f));
			const ZNVector3 normal = (ZNVector3(0, 1, 0) - out1 * slope - side * turn).Normalize();
			const float crest = ripples > 0.0f ? std::clamp(1.2f * height / 0.006f - 0.4f, 0.0f, 0.6f) : 0.0f;
			out.push_back(Vertex(middle + way * inward + ZNVector3(0, depth + height, 0), ZNVector4(1.0f - crest, 1, 1, 1), ZNVector2(0, 0), normal));
		}
}

std::vector<uint32> ZNFramework::BuildBasinIndices()
{
	std::vector<uint32> indices;
	const auto at = [](int ring, int i) { return static_cast<uint32>(1 + (ring - 1) * kSpokes + i % kSpokes); };
	for (int i = 0; i < kSpokes; ++i)
	{
		indices.insert(indices.end(), { 0u, at(1, i + 1), at(1, i) });
		for (int ring = 1; ring < kCircles; ++ring)
			indices.insert(indices.end(), { at(ring, i), at(ring, i + 1), at(ring + 1, i), at(ring + 1, i), at(ring, i + 1), at(ring + 1, i + 1) });
	}
	return indices;
}

void ZNFramework::BuildJetVertices(float liters, float length, float time, std::vector<Vertex>& out)
{
	out.clear();
	const float flow = 0.001f * liters;
	const float start = (std::max)(flow / (kPi * kSpout * kSpout), 0.3f);
	for (int row = 0; row <= kRows; ++row)
	{
		const float down = length * row / kRows, speed = std::sqrt(start * start + 2.0f * 9.81f * down);
		const float shiver = 1.0f + 0.14f * (std::min)(down / 0.05f, 1.0f) * std::sin(110.0f * down - 45.0f * time);
		const float radius = (std::max)(std::sqrt(flow / (kPi * speed)), 0.002f) * shiver;
		for (int i = 0; i < kSides; ++i)
		{
			const float angle = 2.0f * kPi * i / kSides;
			const ZNVector3 way(std::cos(angle), 0.0f, std::sin(angle));
			out.push_back(Vertex(way * radius + ZNVector3(0, -down, 0), ZNVector4(1, 1, 1, 1), ZNVector2(0, 0), way));
		}
	}
}

std::vector<uint32> ZNFramework::BuildJetIndices()
{
	std::vector<uint32> indices;
	for (uint32 row = 0; row < kRows; ++row)
		for (uint32 i = 0; i < kSides; ++i)
		{
			const uint32 a = row * kSides + i, b = row * kSides + (i + 1) % kSides;
			indices.insert(indices.end(), { a, b, a + kSides, a + kSides, b, b + kSides });
		}
	return indices;
}
