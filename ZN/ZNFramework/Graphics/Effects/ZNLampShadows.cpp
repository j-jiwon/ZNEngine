#include "ZNLampShadows.h"
#include "CubeSides.h"
#include "ZNFramework.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr int kFilledPerFrame = 4;   // switching on all lamps of a house at once must not make the picture stop

	constexpr int kSidesPerFrame = 6;    // of those that already have a shadow, but where something moves

	bool Same(const ZNVector3& a, const ZNVector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
}

ZNLampShadows::ZNLampShadows() = default;
ZNLampShadows::~ZNLampShadows() = default;

void ZNLampShadows::Prepare(ZNRenderCommands& commands)
{
	if (texture)
		return;
	texture.reset(Platform::CreateCubeTexture(1, 1, TextureFormat::Depth, 1));
	for (uint32 side = 0; side < 6; ++side)
	{
		commands.Begin(*texture, side);
		commands.End();
	}
}

void ZNLampShadows::Update(ZNRenderCommands& commands, const std::vector<ZNPointLight*>& lights, const Casters& casters)
{
	for (Slot& slot : slots)
		slot.light = nullptr;

	// Lamps swap places in the list as others go on and off, so they are found again by where they are.
	std::vector<const ZNPointLight*> looking;
	for (const ZNPointLight* light : lights)
	{
		if (!light || !light->GetCastShadow() || light->GetIntensity() <= 0.0f)
			continue;
		Slot* own = std::find_if(std::begin(slots), std::end(slots), [&](const Slot& slot) {
			return slot.filled && !slot.light && Same(slot.position, light->GetPosition()) && slot.radius == light->GetRadius(); });
		if (own != std::end(slots))
			own->light = light;
		else
			looking.push_back(light);
	}
	for (const ZNPointLight* light : looking)
	{
		// Rather a cube that was never used than one of a lamp that may go on again.
		Slot* own = std::find_if(std::begin(slots), std::end(slots), [](const Slot& slot) { return !slot.light && !slot.filled; });
		if (own == std::end(slots))
			own = std::find_if(std::begin(slots), std::end(slots), [](const Slot& slot) { return !slot.light; });
		if (own == std::end(slots))
			break;
		*own = Slot{ light->GetPosition(), light->GetRadius() };
		own->light = light;
	}

	// First those that have no shadow at all, then outdated ones.
	int lamps = kFilledPerFrame;
	for (uint32 i = 0; i < kLamps && lamps > 0; ++i)
		if (slots[i].light && !slots[i].filled)
		{
			Fill(commands, i, casters, 6);
			--lamps;
		}
	int sides = kSidesPerFrame;
	const uint32 start = first;
	for (uint32 k = 0; k < kLamps && sides > 0; ++k)
	{
		const uint32 i = (start + k) % kLamps;
		if (!slots[i].light || !slots[i].filled || slots[i].around == casters.around(*slots[i].light))
			continue;
		sides -= Fill(commands, i, casters, sides);
		first = i + 1;
	}
}

int ZNLampShadows::Fill(ZNRenderCommands& commands, uint32 index, const Casters& casters, int most)
{
	if (!hasRoom)
	{
		// The graphics card may still be told to clear the tiny one in this very frame.
		std::unique_ptr<ZNCubeTexture> large(Platform::CreateCubeTexture(kSize, 1, TextureFormat::Depth, kLamps));
		texture.swap(large);
		tiny = std::move(large);
		hasRoom = true;
	}

	Slot& slot = slots[index];
	ZNCamera camera;
	camera.SetPerspective(3.14159265f / 2.0f, 1.0f, kNear, slot.radius);
	int drawn = 0;
	for (uint32 side = 0; side < 6; ++side)
	{
		const CubeSide& to = GetCubeSide(side);
		camera.SetView(slot.position, slot.position + to.direction, to.up);
		const ZNMatrix4 view = camera.ViewProjectionMatrix();
		const uint64 version = casters.in(view);
		if (slot.filled && slot.in[side] == version)
			continue;
		if (drawn == most)
			return drawn;   // the rest in the next frame
		commands.Begin(*texture, index * 6 + side);
		casters.draw(view);
		commands.End();
		slot.in[side] = version;
		++drawn;
	}
	slot.around = casters.around(*slot.light);
	slot.filled = true;
	return drawn;
}

int ZNLampShadows::SlotOf(const ZNPointLight* light) const
{
	if (!light->GetCastShadow())
		return None;
	for (uint32 i = 0; i < kLamps; ++i)
		if (slots[i].light == light)
			return slots[i].filled ? static_cast<int>(i) : NotYet;
	return None;
}
