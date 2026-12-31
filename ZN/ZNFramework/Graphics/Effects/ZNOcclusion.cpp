#include "ZNOcclusion.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <cstring>

using namespace ZNFramework;

namespace
{
	// Must match cbOcclusion in occlusion_common.hlsli.
	struct OcclusionConstants
	{
		ZNMatrix4 view, projection, lightViewProj;
		float cameraPosition[3];
		float shadowMapSize;
		float toLight[3];
		float softCorners;
	};
	static_assert(sizeof(OcclusionConstants) == 224);

	constexpr uint32 kSmaller = 4;   // the picture for wide corners. Must match SMALLER and occlusion_small.hlsli
}

ZNOcclusion::ZNOcclusion(uint32 width, uint32 height)
	: raw(Platform::CreateRenderTexture(width, height, TextureFormat::RG8, false))
	, smooth(Platform::CreateRenderTexture(width, height, TextureFormat::RG8, false))
	, find(Platform::CreatePipeline({ L"occlusion.hlsli", TextureFormat::RG8 }))
	, blur(Platform::CreatePipeline({ L"occlusion_blur.hlsli", TextureFormat::RG8 }))
{}

ZNOcclusion::~ZNOcclusion() = default;

void ZNOcclusion::DrawWide(ZNRenderCommands& commands, ZNRenderTexture& worldPosition, ZNRenderTexture& normal, const void* constants, uint32 bytes)
{
	const uint32 width = (raw->GetWidth() + kSmaller - 1) / kSmaller, height = (raw->GetHeight() + kSmaller - 1) / kSmaller;
	if (!wide)
	{
		smallPosition.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false));
		smallNormal.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false));
		wide.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RG8, false));
		makeSmall.reset(Platform::CreatePipeline({ L"occlusion_small.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::None, { TextureFormat::RGBA16F } }));
		findWide.reset(Platform::CreatePipeline({ L"occlusion_wide.hlsli", TextureFormat::RG8 }));
	}
	else if (wide->GetWidth() != width || wide->GetHeight() != height)
		for (ZNRenderTexture* texture : { smallPosition.get(), smallNormal.get(), wide.get() })
			texture->Resize(width, height);

	commands.Begin({ smallPosition.get(), smallNormal.get() }, nullptr);
	commands.SetPipeline(*makeSmall);
	commands.SetTexture(0, worldPosition);
	commands.SetTexture(1, normal);
	commands.Draw(3);
	commands.End();

	commands.Begin(*wide);
	commands.SetPipeline(*findWide);
	commands.SetTexture(0, *smallPosition);
	commands.SetTexture(1, *smallNormal);
	commands.SetConstants(0, constants, bytes);
	commands.Draw(3);
	commands.End();
}

void ZNOcclusion::Resize(uint32 width, uint32 height)
{
	raw->Resize(width, height);
	smooth->Resize(width, height);
}

void ZNOcclusion::Draw(ZNRenderCommands& commands, ZNRenderTexture& worldPosition, ZNRenderTexture& normal, ZNRenderTexture& shadowMap)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ZNCamera* camera = context.GetCamera();
	if (!camera)
		return;

	OcclusionConstants constants = {};
	constants.view = camera->ViewMatrix();
	constants.projection = camera->ProjectionMatrix();
	const ZNVector3 position = camera->GetPosition();
	memcpy(constants.cameraPosition, &position, sizeof(constants.cameraPosition));
	if (const ZNDirectionalLight* sun = context.GetDirectionalLight())
	{
		const ZNVector3 direction = sun->GetDirection();
		constants.toLight[0] = -direction.x;
		constants.toLight[1] = -direction.y;
		constants.toLight[2] = -direction.z;
		constants.lightViewProj = sun->GetLightViewProjectionMatrix();
		constants.shadowMapSize = static_cast<float>(shadowMap.GetWidth());
	}

	constants.softCorners = context.GetSoftCorners();

	const bool corners = constants.softCorners > 0.0f;
	if (corners)
		DrawWide(commands, worldPosition, normal, &constants, sizeof(constants));

	commands.Begin(*raw);
	commands.SetPipeline(*find);
	commands.SetTexture(0, worldPosition);
	commands.SetTexture(1, normal);
	commands.SetTexture(2, shadowMap);
	commands.SetTexture(3, shadowMap);
	commands.SetTexture(4, corners ? *wide : normal);   // not read without them
	commands.SetTexture(5, corners ? *smallPosition : worldPosition);
	commands.SetTexture(6, corners ? *smallNormal : normal);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.Draw(3);
	commands.End();

	const float eye[4] = { position.x, position.y, position.z, 0.0f };
	commands.Begin(*smooth);
	commands.SetPipeline(*blur);
	commands.SetTexture(0, *raw);
	commands.SetTexture(1, worldPosition);
	commands.SetTexture(2, normal);
	commands.SetConstants(0, eye, sizeof(eye));
	commands.Draw(3);
	commands.End();
}
