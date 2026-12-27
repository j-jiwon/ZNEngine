// The first picture on the Mac: a test picture that goes through the engine's own bloom, tone mapping and
// antialiasing, drawn with Metal. Space stops the time, Esc closes the window.
#include "ZNFramework.h"
#include "Graphics/Effects/ZNAntialias.h"
#include "Graphics/Effects/ZNBloom.h"
#include "Graphics/Effects/ZNToneMapping.h"
#include "Graphics/Platform/Metal/RenderCommands.h"
#include "Graphics/Platform/Metal/RenderTexture.h"
#include "Window/Platform/Mac/Window.h"
#include <chrono>
#include <cstdio>
#include <exception>
#include <memory>
#include <thread>

using namespace ZNFramework;

namespace
{
	std::unique_ptr<ZNRenderTexture> MakeTexture(uint32 width, uint32 height, TextureFormat format)
	{
		return std::unique_ptr<ZNRenderTexture>(Platform::CreateRenderTexture(width, height, format, false));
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
		const auto scene = MakeTexture(width, height, TextureFormat::RGBA16F);
		const auto picture = MakeTexture(width, height, TextureFormat::RGBA8);
		const auto nowhere = MakeTexture(1, 1, TextureFormat::RGBA16F);   // world positions, only read under water
		const std::unique_ptr<ZNPipeline> draw(Platform::CreatePipeline({ L"test_picture.hlsli", TextureFormat::RGBA16F }));
		ZNBloom       bloom(width, height);
		ZNToneMapping toneMapping;
		ZNAntialias   antialias;

		bool running = true, stopped = false;
		window.AddEventHandler(&window,
			[&](uint32 newWidth, uint32 newHeight)
			{
				scene->Resize(newWidth, newHeight);
				picture->Resize(newWidth, newHeight);
				bloom.Resize(newWidth, newHeight);
			},
			nullptr,
			[&](KeyboardEvent event)
			{
				if (event.state != KEY_STATE::DOWN)
					return;
				if (event.type == KEY_TYPE::KEY_ESC)
					running = false;
				if (event.type == KEY_TYPE::KEY_SPACE)
					stopped = !stopped;
			});

		printf("%s, %u x %u\n", GetMetalDevice().name.UTF8String, width, height);
		fflush(stdout);

		ZNTimer timer;
		timer.Reset();
		float time = 0.0f, since = 0.0f;
		int   frames = 0;
		while (running)
		{
			@autoreleasepool
			{
				if (!window.PollEvents())
					break;
				timer.Tick();
				if (!stopped)
					time += timer.DeltaTime();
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

				const float constants[2] = { static_cast<float>(window.Width()) / window.Height(), time };
				commands.Begin(*scene);
				commands.SetPipeline(*draw);
				commands.SetConstants(0, constants, sizeof(constants));
				commands.Draw(3);
				commands.End();

				bloom.Draw(commands, *scene);
				toneMapping.Draw(commands, *scene, bloom.GetResult(), *nowhere, *picture);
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
