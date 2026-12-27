#include "ZNAntialias.h"
#include "../ZNPipeline.h"
#include "../ZNRenderCommands.h"
#include "../ZNRenderTexture.h"
#include "../Platform/GraphicsAPI.h"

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
