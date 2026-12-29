#include "ApplicationContext.h"
#include "ZNFramework.h"
#include "ZNFramework/Application/Platform/ApplicationPlatform.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderCommands.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderTexture.h"
#include "ZNFramework/Scene/ZNFrameDrawer.h"
#include "ZNFramework/UI/GBufferPreview.h"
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

	drawer = std::make_unique<ZNFrameDrawer>(own.Width(), own.Height());
	imgui.Init(own);
	own.AddEventHandler(this,
		[this](uint32 newWidth, uint32 newHeight) { OnResize(newWidth, newHeight); },
		[this](MouseEvent event) { OnMouseEvent(event); },
		[this](KeyboardEvent event) { OnKeyboardEvent(event); });
	window = &own;
}

void ApplicationContext::OnResize(uint32 width, uint32 height)
{
	drawer->Resize(width, height);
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
			drawer->Draw(commands, currentScene, screen);
			if (drawUI)
				drawUI();
			if (ZNGraphicsContext::GetInstance().IsGBufferShown())
				DrawGBufferPreview(drawer->GetSceneDrawer());
			imgui.EndFrame();

			[frame presentDrawable:drawable];
			[frame commit];
		}
	}
}
