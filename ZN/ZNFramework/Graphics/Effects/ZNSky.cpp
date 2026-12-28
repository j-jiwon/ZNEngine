#include "ZNSky.h"
#include "CubeSides.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"

using namespace ZNFramework;

ZNSky::ZNSky()
	: behind(Platform::CreatePipeline({ L"skybox_resolve.hlsli", TextureFormat::RGBA16F }))
	, side(Platform::CreatePipeline({ L"skybox_background.hlsli", TextureFormat::RGBA8 }))   // as cubemap captures are
{}

ZNSky::~ZNSky() = default;

void ZNSky::Draw(ZNRenderCommands& commands, ZNCamera& camera, ZNRenderTexture& depth, const ZNCubeTexture* sky, ZNRenderTexture& target)
{
	const ZNCubeTexture& texture = Existing(commands, sky);
	const ZNVector3 forward = camera.GetForward(), right = camera.GetRight(), up = camera.GetUp();
	const ZNMatrix4 projection = camera.ProjectionMatrix();
	const float constants[] = {   // cbSkybox in skybox_resolve.hlsli
		forward.x, forward.y, forward.z, projection._11 != 0.0f ? 1.0f / projection._11 : 1.0f,
		right.x,   right.y,   right.z,   projection._22 != 0.0f ? 1.0f / projection._22 : 1.0f,
		up.x,      up.y,      up.z,      0.0f,
	};

	commands.Begin({ &target }, nullptr);
	commands.SetPipeline(*behind);
	commands.SetTexture(0, depth);
	commands.SetTexture(1, texture);
	commands.SetConstants(0, constants, sizeof(constants));
	commands.Draw(3);
	commands.End();
}

void ZNSky::DrawSide(ZNRenderCommands& commands, const ZNCubeTexture* sky, ZNCubeTexture& target, uint32 index)
{
	const ZNCubeTexture& texture = Existing(commands, sky);
	const CubeSideConstants constants(index);
	commands.Begin(target, index);
	commands.SetPipeline(*side);
	commands.SetTexture(0, texture);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.Draw(3);
	commands.End();
}

const ZNCubeTexture& ZNSky::Existing(ZNRenderCommands& commands, const ZNCubeTexture* sky)
{
	if (!sky && !black)
		black = MakeBlackCube(commands);
	return sky ? *sky : *black;
}
