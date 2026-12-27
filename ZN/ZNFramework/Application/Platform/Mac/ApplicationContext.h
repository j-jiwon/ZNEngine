#pragma once
#import <Metal/Metal.h>
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Graphics/TextureFormat.h"
#include "ZNFramework/UI/Platform/Mac/ImGuiLayer.h"
#include <memory>

namespace ZNFramework
{
	class RenderCommands;
	class RenderTexture;
	class Window;
	class ZNAntialias;
	class ZNBloom;
	class ZNRenderTexture;
	class ZNSceneDrawer;
	class ZNToneMapping;

	// For .mm files only. Draws with what is written on the common layer: ZNSceneDrawer and the effects.
	class ApplicationContext : public ZNApplicationContext
	{
	public:
		ApplicationContext();
		~ApplicationContext();

		void Initialize(ZNWindow* window, ZNGraphicsDevice* device) override;
		int MessageLoop() override;

	private:
		void OnResize(uint32 width, uint32 height);
		void Render(RenderCommands& commands, RenderTexture& screen);

		Window*             window = nullptr;
		id<MTLCommandQueue> queue = nil;
		ImGuiLayer          imgui;

		std::unique_ptr<ZNRenderTexture> sceneColor, picture;
		std::unique_ptr<ZNRenderTexture> positions;   // only drawn while the camera is under water
		std::unique_ptr<ZNSceneDrawer>   drawer;
		std::unique_ptr<ZNBloom>         bloom;
		std::unique_ptr<ZNToneMapping>   toneMapping;
		std::unique_ptr<ZNAntialias>     antialias;
	};
}
