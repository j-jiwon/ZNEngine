#pragma once
#import <Metal/Metal.h>
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Graphics/TextureFormat.h"
#include "ZNFramework/UI/Platform/Mac/ImGuiLayer.h"
#include <memory>

namespace ZNFramework
{
	class Window;
	class ZNFrameDrawer;

	// For .mm files only.
	class ApplicationContext : public ZNApplicationContext
	{
	public:
		ApplicationContext();
		~ApplicationContext();

		void Initialize(ZNWindow* window, ZNGraphicsDevice* device) override;
		int MessageLoop() override;

	private:
		void OnResize(uint32 width, uint32 height);

		Window*             window = nullptr;
		id<MTLCommandQueue> queue = nil;
		ImGuiLayer          imgui;

		std::unique_ptr<ZNFrameDrawer> drawer;
	};
}
