#pragma once
#import <Metal/Metal.h>
#include "ZNFramework/UI/ZNImGuiLayer.h"

namespace ZNFramework
{
	class Window;

	// For .mm files only. ImGui counts in pixels here, as the window does, so panels are as large as on Windows.
	class ImGuiLayer : public ZNImGuiLayer
	{
	public:
		void Init(Window& window);
		void Shutdown() override;

		// Before BeginFrame(): where the panels of this frame are drawn, over what is there.
		void SetTarget(id<MTLCommandBuffer> frame, id<MTLTexture> target);
		void BeginFrame() override;
		void EndFrame() override;

	private:
		Window*                  window = nullptr;
		id<MTLCommandBuffer>     frame = nil;
		MTLRenderPassDescriptor* pass = nil;
		double                   lastTime = 0.0;
		bool                     focused = true;
	};
}
