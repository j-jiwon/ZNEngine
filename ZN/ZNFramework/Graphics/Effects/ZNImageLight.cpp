#include "ZNImageLight.h"
#include "CubeSides.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"

using namespace ZNFramework;

namespace
{
	constexpr uint32 kIrradianceSize = 32, kPrefilteredSize = 128, kTableSize = 256;
	constexpr uint32 kMips = 5;   // must match deferred_lighting.hlsli
}

ZNImageLight::ZNImageLight()
	: fillTable(Platform::CreatePipeline({ L"ibl_brdf_lut.hlsli", TextureFormat::RGBA16F }))
	, spread(Platform::CreatePipeline({ L"ibl_irradiance.hlsli", TextureFormat::RGBA16F }))
	, blur(Platform::CreatePipeline({ L"ibl_prefilter.hlsli", TextureFormat::RGBA16F }))
	, table(Platform::CreateRenderTexture(kTableSize, kTableSize, TextureFormat::RGBA16F, false))
	, irradiance(Platform::CreateCubeTexture(kIrradianceSize, 1, TextureFormat::RGBA16F))
	, prefiltered(Platform::CreateCubeTexture(kPrefilteredSize, kMips, TextureFormat::RGBA16F))
{}

ZNImageLight::~ZNImageLight() = default;

void ZNImageLight::Prepare(ZNRenderCommands& commands)
{
	if (black)
		return;
	black = MakeBlackCube(commands);

	commands.Begin(*table);
	commands.SetPipeline(*fillTable);
	commands.Draw(3);
	commands.End();
}

void ZNImageLight::Update(ZNRenderCommands& commands, const ZNCubeTexture* surroundings)
{
	Prepare(commands);
	active = surroundings != nullptr;
	if (!surroundings || surroundings == source)
		return;
	source = surroundings;

	const auto draw = [&](ZNCubeTexture& target, const ZNPipeline& pipeline, uint32 side, uint32 mip) {
		const CubeSideConstants constants(side, static_cast<float>(mip) / (kMips - 1));
		commands.Begin(target, side, mip);
		commands.SetPipeline(pipeline);
		commands.SetTexture(0, *surroundings);
		commands.SetConstants(0, &constants, sizeof(constants));
		commands.Draw(3);
		commands.End();
	};
	for (uint32 side = 0; side < 6; ++side)
	{
		draw(*irradiance, *spread, side, 0);
		for (uint32 mip = 0; mip < kMips; ++mip)
			draw(*prefiltered, *blur, side, mip);
	}
}

const ZNCubeTexture& ZNImageLight::GetIrradiance() const { return active ? *irradiance : *black; }
const ZNCubeTexture& ZNImageLight::GetPrefiltered() const { return active ? *prefiltered : *black; }
