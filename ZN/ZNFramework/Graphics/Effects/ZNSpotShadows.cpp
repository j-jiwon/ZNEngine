#include "ZNSpotShadows.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace ZNFramework;

namespace
{
	constexpr size_t kListed = 8;
	void Set(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
	float CosDegrees(float angle) { return cos(angle * 3.14159f / 180.0f); }
}

ZNSpotShadows::View::View(const ZNSpotLight& light)
	: position(light.GetPosition()), forward(light.GetDirection().Normalize()), range(light.GetShadowRange())
{
	right = ZNVector3::Cross(std::fabs(forward.y) < 0.9f ? ZNVector3(0.0f, 1.0f, 0.0f) : ZNVector3(0.0f, 0.0f, 1.0f), forward).Normalize();
	up = ZNVector3::Cross(forward, right);
	spread = 1.05f * std::tan((std::min)(light.GetOuterCutoffAngle(), 80.0f) * 3.14159265f / 180.0f);
}

ZNSpotShadows::ZNSpotShadows() = default;
ZNSpotShadows::~ZNSpotShadows() = default;

bool ZNSpotShadows::CastsShadow(const ZNSpotLight* light)
{
	return light && light->GetShadowRange() > kNear && light->GetIntensity() > 0.0f;
}

void ZNSpotShadows::Prepare(ZNRenderCommands& commands)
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

void ZNSpotShadows::Update(ZNRenderCommands& commands, const std::vector<ZNSpotLight*>& lights, const Casters& casters)
{
	// One that is off keeps its side until another light needs it.
	for (Slot& slot : slots)
		if (slot.light && std::find(lights.begin(), lights.end(), slot.light) == lights.end())
			slot = Slot();

	for (const ZNSpotLight* light : lights)
	{
		if (!CastsShadow(light))
			continue;
		Slot* own = std::find_if(std::begin(slots), std::end(slots), [&](const Slot& slot) { return slot.light == light; });
		if (own == std::end(slots))
			own = std::find_if(std::begin(slots), std::end(slots), [&](const Slot& slot) { return !CastsShadow(slot.light); });
		if (own == std::end(slots))
			break;
		if (own->light != light)
		{
			*own = Slot();
			own->light = light;
		}

		if (!hasRoom)
		{
			// The graphics card may still be told to clear the tiny one in this very frame.
			tiny = std::move(texture);
			texture.reset(Platform::CreateCubeTexture(kSize, 1, TextureFormat::Depth, kSpots / 6));
			hasRoom = true;
		}

		const View from(*light);
		ZNCamera camera;
		camera.SetPerspective(2.0f * std::atan(from.spread), 1.0f, kNear, from.range);
		camera.SetView(from.position, from.position + from.forward, from.up);
		const ZNMatrix4 view = camera.ViewProjectionMatrix();
		const uint64 version = casters.in(view);
		if (own->filled && own->in == version && std::memcmp(&own->view, &view, sizeof(view)) == 0)
			continue;
		commands.Begin(*texture, static_cast<uint32>(own - slots));
		casters.draw(view);
		commands.End();
		own->view = view;
		own->in = version;
		own->filled = true;
	}
}

int ZNSpotShadows::SlotOf(const ZNSpotLight* light) const
{
	if (CastsShadow(light))
		for (uint32 i = 0; i < kSpots; ++i)
			if (slots[i].light == light && slots[i].filled)
				return static_cast<int>(i);
	return -1;
}

std::vector<ZNSpotShadows::Row> ZNSpotShadows::ListLights(int& count) const
{
	std::vector<Row> rows;
	for (const ZNLight* light : ZNGraphicsContext::GetInstance().GetSpotLights())
	{
		if (!light || light->GetType() != LightType::Spot || rows.size() == kListed)
			continue;
		const ZNSpotLight& from = static_cast<const ZNSpotLight&>(*light);
		Row& row = rows.emplace_back();
		Set(row.position, from.GetPosition());
		Set(row.direction, from.GetDirection());
		Set(row.color, from.GetColor());
		row.intensity = from.GetIntensity();
		row.inner = CosDegrees(from.GetInnerCutoffAngle());
		row.outer = CosDegrees(from.GetOuterCutoffAngle());
		row.attenuation[0] = from.GetConstantAttenuation();
		row.attenuation[1] = from.GetLinearAttenuation();
		row.attenuation[2] = from.GetQuadraticAttenuation();
		row.shadow = static_cast<float>(SlotOf(&from));
		const View view(from);
		if (row.shadow >= 0.0f)
			Set(row.direction, view.forward);
		Set(row.right, view.right);
		Set(row.up, view.up);
		row.spread = view.spread;
		row.range = view.range;
	}
	count = static_cast<int>(rows.size());
	rows.resize((std::max<size_t>)(rows.size(), 1));
	return rows;
}
