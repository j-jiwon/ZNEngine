#include "ZNAntialias.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"

using namespace ZNFramework;

ZNAntialias::ZNAntialias()
	: smooth(Platform::CreatePipeline({ L"antialias.hlsli", TextureFormat::RGBA8 }))
{}

ZNAntialias::~ZNAntialias() = default;

void ZNAntialias::Draw(ZNRenderCommands& commands, ZNRenderTexture& picture, ZNRenderTexture& target)
{
	commands.Begin(target);
	commands.SetPipeline(*smooth);
	commands.SetTexture(0, picture);
	commands.Draw(3);
	commands.End();
}
