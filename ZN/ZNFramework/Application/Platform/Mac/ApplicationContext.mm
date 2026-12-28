#include "ApplicationContext.h"
#include "ZNFramework.h"
#include "ZNFramework/Application/Platform/ApplicationPlatform.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNDrawing.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderCommands.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderTexture.h"
#include "ZNFramework/Scene/ZNSceneDrawer.h"
#include "ZNFramework/Window/Platform/Mac/Window.h"
#include <chrono>
#include <thread>

using namespace ZNFramework;

ZNApplicationContext* ZNFramework::CreateContext()
{
	return new ApplicationContext();
}

ApplicationContext::ApplicationContext() = default;

ApplicationContext::~ApplicationContext()
{
	if (!window)
		return;
	window->RemoveEventHandler(this);
	imgui.Shutdown();
}

void ApplicationContext::Initialize(ZNWindow* inWindow, ZNGraphicsDevice* device)
{
	Window& own = static_cast<Window&>(*inWindow);
	ZNGraphicsContext::GetInstance().SetDevice(device);

	own.GetLayer().device = GetMetalDevice();
	own.GetLayer().pixelFormat = ToMetal(TextureFormat::RGBA8);
	queue = [GetMetalDevice() newCommandQueue];

	const uint32 width = own.Width(), height = own.Height();
	sceneColor.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA16F, false));
	picture.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA8, false));
	drawnPicture.reset(Platform::CreateRenderTexture(width, height, TextureFormat::RGBA8, false));
	drawer = std::make_unique<ZNSceneDrawer>(width, height);
	bloom = std::make_unique<ZNBloom>(width, height);
	toneMapping = std::make_unique<ZNToneMapping>();
	drawing = std::make_unique<ZNDrawing>();
	antialias = std::make_unique<ZNAntialias>();

	imgui.Init(own);
	own.AddEventHandler(this,
		[this](uint32 newWidth, uint32 newHeight) { OnResize(newWidth, newHeight); },
		[this](MouseEvent event) { OnMouseEvent(event); },
		[this](KeyboardEvent event) { OnKeyboardEvent(event); });
	window = &own;
}

void ApplicationContext::OnResize(uint32 width, uint32 height)
{
	sceneColor->Resize(width, height);
	picture->Resize(width, height);
	drawnPicture->Resize(width, height);
	drawer->Resize(width, height);
	bloom->Resize(width, height);
	FitCamera(width, height);
}

int ApplicationContext::MessageLoop()
{
	ZNTimer timer;
	timer.Reset();
	uint64 frameIndex = 0;
	while (true)
	{
		@autoreleasepool
		{
			if (!window->PollEvents())
				return 0;

			// Waits for the display, which also keeps the frame rate in step with it.
			id<CAMetalDrawable> drawable = window->IsMinimized() ? nil : [window->GetLayer() nextDrawable];
			if (!drawable)
			{
				timer.Reset();
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
				continue;
			}

			ZNLog::Get().SetFrame(++frameIndex);
			ZNGameObject::FlushDrawCalls();
			timer.Tick();
			UpdateScene(timer.DeltaTime());

			id<MTLCommandBuffer> frame = [queue commandBuffer];
			RenderCommands commands(frame);
			RenderTexture  screen;
			screen.Wrap(drawable.texture);

			imgui.SetTarget(frame, drawable.texture);
			imgui.BeginFrame();
			if (currentScene)
				Render(commands, screen);
			if (drawUI)
				drawUI();
			imgui.EndFrame();

			[frame presentDrawable:drawable];
			[frame commit];
		}
	}
}

void ApplicationContext::Render(RenderCommands& commands, RenderTexture& screen)
{
	currentScene->SyncGraphicsContext();
	drawer->Draw(commands, *currentScene, *sceneColor);
	bloom->SetThreshold(currentScene->GetBloomThreshold());
	bloom->Draw(commands, *sceneColor);
	toneMapping->SetBloomIntensity(currentScene->GetBloomIntensity());
	toneMapping->Draw(commands, *sceneColor, bloom->GetResult(), drawer->GetPositions(), *picture);
	if (ZNDrawing::IsNeeded())
		drawing->Draw(commands, *picture, drawer->GetBaseColors(), drawer->GetNormals(), drawer->GetPositions(), *drawnPicture);
	antialias->Draw(commands, ZNDrawing::IsNeeded() ? *drawnPicture : *picture, screen);
}
