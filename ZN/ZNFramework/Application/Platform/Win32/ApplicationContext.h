#pragma once
#ifdef _WIN32
#include "ZNFramework/Application/ZNApplicationContext.h"
#include "ZNFramework/Core/ZNTypes.h"


namespace ZNFramework
{
	class ApplicationContext : public ZNApplicationContext
	{
	public:
		ApplicationContext();
		~ApplicationContext();

		int MessageLoop() override;

		void Initialize(ZNWindow* inWindow, ZNGraphicsDevice* inDevice) override;

		void OnResize(uint32 width, uint32 height);

		void Render();
		void RenderBegin();
		void RenderEnd();

	private:
		// Initialize() steps, in order
		void CreateCoreResources(ZNGraphicsDevice* inDevice);
		void RegisterWindowEvents(ZNWindow* inWindow);
		void InitializeImGui(ZNWindow* inWindow);
		void RegisterRenderCallbacks();

		// window
		class ZNTimer* timer;

		// render
		class ZNGraphicsDevice* device = nullptr;
		class ZNCommandQueue* commandQueue = nullptr;
		class ZNSwapChain* swapChain = nullptr;
		class ZNRootSignature* rootSignature = nullptr;
		class ZNTableDescriptorHeap* tableDescriptorHeap = nullptr;
		class ZNShader* shadowDepthShader = nullptr;
		class ZNConstantBuffer* constantBuffer = nullptr;
		class ZNDepthStencilBuffer* depthStencilBuffer = nullptr;

		// ImGui
		class ZNImGuiLayer* imguiLayer = nullptr;
	};
}

#endif