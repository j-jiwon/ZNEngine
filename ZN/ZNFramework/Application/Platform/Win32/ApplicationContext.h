#pragma once
#ifdef _WIN32
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class CommandQueue;
	class ImGuiLayer;
	class SwapChain;
	class ZNFrameDrawer;

	class ApplicationContext : public ZNApplicationContext
	{
	public:
		ApplicationContext();
		~ApplicationContext();

		int MessageLoop() override;

		void Initialize(ZNWindow* inWindow, ZNGraphicsDevice* inDevice) override;

		void OnResize(uint32 width, uint32 height);

		void Render();

	private:
		// Initialize() steps, in order
		void CreateCoreResources(ZNGraphicsDevice* inDevice);
		void RegisterWindowEvents(ZNWindow* inWindow);
		void InitializeImGui(ZNWindow* inWindow);

		// window
		class ZNTimer* timer;

		// render
		class ZNGraphicsDevice* device = nullptr;
		CommandQueue* commandQueue = nullptr;
		SwapChain* swapChain = nullptr;

		std::unique_ptr<ZNFrameDrawer> drawer;

		// ImGui
		ImGuiLayer* imguiLayer = nullptr;
	};
}

#endif
