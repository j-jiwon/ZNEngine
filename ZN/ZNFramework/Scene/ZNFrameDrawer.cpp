#include "ZNFrameDrawer.h"
#include "ZNScene.h"
#include "ZNSceneDrawer.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNDrawing.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"

using namespace ZNFramework;

ZNFrameDrawer::ZNFrameDrawer(uint32 width, uint32 height)
	: sceneColor(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false))
	, picture(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA8, false))
	, drawnPicture(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA8, false))
	, sceneDrawer(std::make_unique<ZNSceneDrawer>(width, height))
	, bloom(std::make_unique<ZNBloom>(width, height))
	, toneMapping(std::make_unique<ZNToneMapping>())
	, drawing(std::make_unique<ZNDrawing>())
	, antialias(std::make_unique<ZNAntialias>())
{}

ZNFrameDrawer::~ZNFrameDrawer() = default;

void ZNFrameDrawer::Resize(uint32 width, uint32 height)
{
	sceneColor->Resize(width, height);
	picture->Resize(width, height);
	drawnPicture->Resize(width, height);
	sceneDrawer->Resize(width, height);
	bloom->Resize(width, height);
}

void ZNFrameDrawer::Draw(ZNRenderCommands& commands, ZNScene* scene, ZNRenderTexture& screen)
{
	if (!scene)
	{
		commands.Begin({ &screen }, nullptr, true);
		commands.End();
		return;
	}

	scene->SyncGraphicsContext();
	sceneDrawer->Draw(commands, *scene, *sceneColor);
	const SurfaceTextures surfaces = sceneDrawer->GetSurfaces();

	commands.StartPart("Bloom");
	bloom->SetThreshold(scene->GetBloomThreshold());
	bloom->Draw(commands, *sceneColor);
	commands.StartPart("Tone mapping");
	toneMapping->SetBloomIntensity(scene->GetBloomIntensity());
	toneMapping->Draw(commands, *sceneColor, bloom->GetResult(), surfaces.worldPosition, *picture);
	const bool drawn = ZNDrawing::IsNeeded();
	if (drawn)
	{
		commands.StartPart("Drawing");
		drawing->Draw(commands, *picture, surfaces.baseColor, surfaces.normal, surfaces.worldPosition, *drawnPicture);
	}
	commands.StartPart("Antialiasing");
	antialias->Draw(commands, drawn ? *drawnPicture : *picture, screen);
}
