// The pinball board on the Mac: the same scene as in TestApp, drawn with Metal and simple light.
// Hold and release Space to launch, Z and / (or the arrows) for the flippers. V is the next view, P stops
// the time, R starts again, Esc closes the window. The panels and sounds are still to come.
#include "TestApp/Scenes/PinballScene.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Effects/ZNAntialias.h"
#include "ZNFramework/Graphics/Effects/ZNBloom.h"
#include "ZNFramework/Graphics/Effects/ZNToneMapping.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderCommands.h"
#include "ZNFramework/Graphics/Platform/Metal/RenderTexture.h"
#include "ZNFramework/Scene/ZNSceneDrawer.h"
#include "ZNFramework/Window/Platform/Mac/Window.h"
#include <imgui.h>
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <thread>

using namespace ZNFramework;

namespace
{
	std::unique_ptr<ZNRenderTexture> MakeTexture(uint32 width, uint32 height, TextureFormat format, bool depth = false)
	{
		return std::unique_ptr<ZNRenderTexture>(Platform::CreateRenderTexture(width, height, format, depth));
	}

	void FitCamera(const ZNScene& scene, uint32 width, uint32 height)
	{
		if (ZNCamera* camera = scene.GetCamera())
			camera->SetPerspective(camera->GetFieldOfView(), static_cast<float>(width) / height, 0.1f, 100.0f);
	}

	void MoveCamera(const ZNScene& scene, const ZNWindow& window, float seconds)
	{
		if (!scene.GetCamera() || !scene.CameraMovesFreely())
			return;
		const auto axis = [&](KEY_TYPE more, KEY_TYPE less) {
			return (window.IsKeyDown(static_cast<int>(more)) ? 1.0f : 0.0f) - (window.IsKeyDown(static_cast<int>(less)) ? 1.0f : 0.0f);
		};
		scene.GetCamera()->ProcessMovement(ZNVector3(axis(KEY_TYPE::KEY_D, KEY_TYPE::KEY_A), axis(KEY_TYPE::KEY_E, KEY_TYPE::KEY_Q),
		                                             axis(KEY_TYPE::KEY_W, KEY_TYPE::KEY_S)), seconds);
	}

	void Run()
	{
		Window window;
		window.Create(1920, 1080);
		CAMetalLayer* layer = window.GetLayer();
		layer.device = GetMetalDevice();
		layer.pixelFormat = ToMetal(TextureFormat::RGBA8);
		id<MTLCommandQueue> queue = [GetMetalDevice() newCommandQueue];

		const uint32 width = window.Width(), height = window.Height();
		const auto sceneColor = MakeTexture(width, height, TextureFormat::RGBA16F, true);
		const auto picture = MakeTexture(width, height, TextureFormat::RGBA8);
		const auto nowhere = MakeTexture(1, 1, TextureFormat::RGBA16F);   // world positions, only read under water
		sceneColor->SetClearColor(0.004f, 0.005f, 0.012f);
		ZNSceneDrawer drawer;
		ZNBloom       bloom(width, height);
		ZNToneMapping toneMapping;
		ZNAntialias   antialias;

		ImGui::CreateContext();   // scenes ask it whether someone is typing
		PinballScene scene;
		scene.Initialize();
		ZNScene::SetActiveScene(&scene);
		FitCamera(scene, width, height);
		bloom.SetThreshold(scene.GetBloomThreshold());
		toneMapping.SetBloomIntensity(scene.GetBloomIntensity());

		bool running = true;
		window.AddEventHandler(&window,
			[&](uint32 newWidth, uint32 newHeight)
			{
				sceneColor->Resize(newWidth, newHeight);
				picture->Resize(newWidth, newHeight);
				bloom.Resize(newWidth, newHeight);
				FitCamera(scene, newWidth, newHeight);
			},
			[&](MouseEvent event)
			{
				if (scene.GetCamera())
					scene.GetCamera()->ProcessMouse(event);
				scene.OnMouseEvent(event);
			},
			[&](KeyboardEvent event)
			{
				if (event.type == KEY_TYPE::KEY_ESC)
					running = false;
				scene.OnKeyboardEvent(event);
			});

		printf("%s, %u x %u\n", GetMetalDevice().name.UTF8String, width, height);
		fflush(stdout);

		ZNTimer timer;
		timer.Reset();
		float since = 0.0f;
		int   frames = 0;
		while (running)
		{
			@autoreleasepool
			{
				if (!window.PollEvents())
					break;
				timer.Tick();
				MoveCamera(scene, window, timer.DeltaTime());
				scene.Update(timer.DeltaTime());
				since += timer.DeltaTime();
				if (since >= 1.0f)
				{
					char title[64];
					snprintf(title, sizeof(title), "ZNEngine | Metal | %.0f FPS", frames / since);
					window.SetTitle(title);
					since = 0.0f;
					frames = 0;
				}

				// Waits for the display, which also keeps the frame rate in step with it.
				id<CAMetalDrawable> drawable = window.IsMinimized() ? nil : [layer nextDrawable];
				if (!drawable)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
					continue;
				}
				++frames;

				id<MTLCommandBuffer> frame = [queue commandBuffer];
				RenderCommands commands(frame);
				RenderTexture  screen;
				screen.Wrap(drawable.texture);

				commands.Begin(*nowhere);
				commands.End();

				drawer.Draw(commands, scene, *sceneColor);
				bloom.Draw(commands, *sceneColor);
				toneMapping.Draw(commands, *sceneColor, bloom.GetResult(), *nowhere, *picture);
				antialias.Draw(commands, *picture, screen);

				[frame presentDrawable:drawable];
				[frame commit];
			}
		}
		window.RemoveEventHandler(&window);
	}
}

int main()
{
	@autoreleasepool
	{
		try
		{
			Run();
		}
		catch (const std::exception& error)
		{
			fprintf(stderr, "stopped: %s\n", error.what());
			return 1;
		}
	}
	return 0;
}
