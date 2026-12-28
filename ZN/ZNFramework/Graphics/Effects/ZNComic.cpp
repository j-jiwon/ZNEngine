#include "ZNComic.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <vector>

using namespace ZNFramework;

namespace
{
	// These must match comic.hlsli.
	struct ComicConstants
	{
		float cameraPosition[3], cameraDrawn;
		float cameraRight[3],    doorCount;
		float cameraUp[3],       time;
		float cameraForward[3],  padding;
		float halfView[2],       size[2];
	};
	static_assert(sizeof(ComicConstants) == 80);
	struct Door { float middle[3], halfWidth, across[3], halfHeight; };

	void Put(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
}

ZNComic::ZNComic() : pipeline(Platform::CreatePipeline({ L"comic.hlsli", TextureFormat::RGBA8 })) {}
ZNComic::~ZNComic() = default;

bool ZNComic::IsNeeded()
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	return context.GetCamera() && !context.GetStyleDoors().doors.empty();
}

void ZNComic::Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, ZNRenderTexture& baseColor, ZNRenderTexture& normal,
                   ZNRenderTexture& worldPosition, ZNRenderTexture& target)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	const StyleDoors& style = context.GetStyleDoors();
	const ZNCamera& camera = *context.GetCamera();

	std::vector<Door> doors;
	for (const StyleDoor& from : style.doors)
	{
		Door& door = doors.emplace_back();
		Put(door.middle, from.middle);
		Put(door.across, from.across);
		door.halfWidth = from.halfWidth;
		door.halfHeight = from.halfHeight;
	}

	ComicConstants constants = {};
	Put(constants.cameraPosition, camera.GetPosition());
	Put(constants.cameraRight, camera.GetRight());
	Put(constants.cameraUp, camera.GetUp());
	Put(constants.cameraForward, camera.GetForward());
	constants.cameraDrawn = style.cameraDrawn ? 1.0f : 0.0f;
	constants.doorCount = static_cast<float>(doors.size());
	constants.time = context.GetWaterTime();
	const ZNMatrix4 projection = camera.ProjectionMatrix();
	constants.halfView[0] = 1.0f / projection.value[0];
	constants.halfView[1] = 1.0f / projection.value[5];
	constants.size[0] = static_cast<float>(target.GetWidth());
	constants.size[1] = static_cast<float>(target.GetHeight());

	commands.Begin(target);
	commands.SetPipeline(*pipeline);
	commands.SetTexture(0, picture);
	commands.SetTexture(1, baseColor);
	commands.SetTexture(2, normal);
	commands.SetTexture(3, worldPosition);
	commands.SetBuffer(4, doors.data(), sizeof(Door), static_cast<uint32>(doors.size()));
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.Draw(3);
	commands.End();
}
