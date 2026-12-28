#include "ZNLampShadows.h"
#include "CubeSides.h"
#include "ZNFramework.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	constexpr int kFilledPerFrame = 4;   // switching on all lamps of a house at once must not make the picture stop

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

void ZNLampShadows::Update(ZNRenderCommands& commands, const std::vector<ZNPointLight*>& lights, uint64 casters,
                           const std::function<void(const ZNMatrix4&)>& draw)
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
		*own = Slot{ light->GetPosition(), light->GetRadius(), 0, false, light };
	}

	// First those that have no shadow at all, then outdated ones.
	int left = kFilledPerFrame;
	for (const bool outdated : { false, true })
		for (uint32 i = 0; i < kLamps && left > 0; ++i)
		{
			Slot& slot = slots[i];
			if (!slot.light || slot.filled != outdated || (outdated && slot.casters == casters))
				continue;
			Fill(commands, i, draw);
			slot.casters = casters;
			slot.filled = true;
			--left;
		}
}

void ZNLampShadows::Fill(ZNRenderCommands& commands, uint32 slot, const std::function<void(const ZNMatrix4&)>& draw)
{
	if (!hasRoom)
	{
		// The graphics card may still be told to clear the tiny one in this very frame.
		std::unique_ptr<ZNCubeTexture> large(Platform::CreateCubeTexture(kSize, 1, TextureFormat::Depth, kLamps));
		texture.swap(large);
		tiny = std::move(large);
		hasRoom = true;
	}

	ZNCamera camera;
	camera.SetPerspective(3.14159265f / 2.0f, 1.0f, kNear, slots[slot].radius);
	for (uint32 side = 0; side < 6; ++side)
	{
		const CubeSide& to = GetCubeSide(side);
		camera.SetView(slots[slot].position, slots[slot].position + to.direction, to.up);
		commands.Begin(*texture, slot * 6 + side);
		draw(camera.ViewProjectionMatrix());
		commands.End();
	}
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
