#include "ZNBloom.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	void DrawInto(ZNRenderCommands& commands, ZNRenderTexture& target, const ZNPipeline& pipeline, ZNRenderTexture& source,
	              const float* threshold = nullptr)
	{
		commands.Begin(target);
		commands.SetPipeline(pipeline);
		commands.SetTexture(0, source);
		if (threshold)
			commands.SetConstants(0, threshold, sizeof(float));
		commands.Draw(3);
		commands.End();
	}
}

ZNBloom::ZNBloom(uint32 width, uint32 height)
{
	for (uint32 i = 0; i < kLevels; ++i)
		levels[i].reset(Platform::CreateRenderTexture(std::max<uint32>(width >> i, 1), std::max<uint32>(height >> i, 1), TextureFormat::RGBA16F, false));

	pickBright.reset(Platform::CreatePipeline({ L"bloom_threshold.hlsli", TextureFormat::RGBA16F }));
	shrink.reset(Platform::CreatePipeline({ L"bloom_downsample.hlsli", TextureFormat::RGBA16F }));
	grow.reset(Platform::CreatePipeline({ L"bloom_upsample.hlsli", TextureFormat::RGBA16F, BlendMode::Add }));
}

ZNBloom::~ZNBloom() = default;

void ZNBloom::Resize(uint32 width, uint32 height)
{
	for (uint32 i = 0; i < kLevels; ++i)
		levels[i]->Resize(std::max<uint32>(width >> i, 1), std::max<uint32>(height >> i, 1));
}

void ZNBloom::Draw(ZNRenderCommands& commands, ZNRenderTexture& sceneColor)
{
	DrawInto(commands, *levels[0], *pickBright, sceneColor, &threshold);
	for (uint32 i = 1; i < kLevels; ++i)
		DrawInto(commands, *levels[i], *shrink, *levels[i - 1]);
	for (uint32 i = kLevels - 1; i > 0; --i)
		DrawInto(commands, *levels[i - 1], *grow, *levels[i]);
}
