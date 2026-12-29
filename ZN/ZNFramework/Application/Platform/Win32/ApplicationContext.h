#pragma once
#ifdef _WIN32
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Core/ZNTypes.h"
#include <memory>

namespace ZNFramework
{
	class ZNFrameDrawer;
	namespace Platform::Direct3D { class ImGuiLayer; }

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
		class ZNCommandQueue* commandQueue = nullptr;
		class ZNSwapChain* swapChain = nullptr;
		class ZNRootSignature* rootSignature = nullptr;
		class ZNTableDescriptorHeap* tableDescriptorHeap = nullptr;
		class ZNConstantBuffer* constantBuffer = nullptr;

		std::unique_ptr<ZNFrameDrawer> drawer;

		// ImGui
		Platform::Direct3D::ImGuiLayer* imguiLayer = nullptr;
	};
}

#endif
