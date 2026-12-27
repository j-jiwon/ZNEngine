#include "ZNToneMapping.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	// Must match cbToneMapping in tonemap.hlsli.
	struct ToneMappingConstants
	{
		float bloomIntensity;
		float time;
		float halfView[2];
		float waterColor[3];
		float waterDensity;
		float cameraPosition[3];
		float waterSurface;
		float cameraRight[3];
		float waterLight;
		float cameraUp[3];
		float padding0;
		float cameraForward[3];
		float padding1;
	};
	static_assert(sizeof(ToneMappingConstants) == 96);

	void Put(float (&to)[3], const ZNVector3& from)
	{
		to[0] = from.x;
		to[1] = from.y;
		to[2] = from.z;
	}
}

ZNToneMapping::ZNToneMapping()
	: pipeline(Platform::CreatePipeline({ L"tonemap.hlsli", TextureFormat::RGBA8 }))
{}

ZNToneMapping::~ZNToneMapping() = default;

void ZNToneMapping::Draw(ZNRenderCommands& commands, ZNRenderTexture& sceneColor, ZNRenderTexture& bloom,
                         ZNRenderTexture& worldPosition, ZNRenderTexture& target)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ToneMappingConstants constants = {};
	constants.bloomIntensity = bloomIntensity;
	constants.time = context.GetWaterTime();

	const UnderWater& water = context.GetUnderWater();
	if (ZNCamera* camera = context.GetCamera(); camera && water.density > 0.0f)
	{
		const ZNMatrix4 projection = camera->ProjectionMatrix();
		constants.halfView[0] = 1.0f / projection.value[0];
		constants.halfView[1] = 1.0f / projection.value[5];
		Put(constants.waterColor, water.color);
		constants.waterDensity = water.density;
		constants.waterSurface = water.surface;
		Put(constants.cameraPosition, camera->GetPosition());
		Put(constants.cameraRight, camera->GetRight());
		Put(constants.cameraUp, camera->GetUp());
		Put(constants.cameraForward, camera->GetForward());
		if (ZNDirectionalLight* sun = context.GetDirectionalLight())
			constants.waterLight = 0.6f * sun->GetAmbientIntensity() + 0.3183f * sun->GetIntensity() * std::max<float>(0.0f, -sun->GetDirection().y);
	}

	commands.Begin(target);
	commands.SetPipeline(*pipeline);
	commands.SetTexture(0, sceneColor);
	commands.SetTexture(1, bloom);
	commands.SetTexture(2, worldPosition);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.Draw(3);
	commands.End();
}
