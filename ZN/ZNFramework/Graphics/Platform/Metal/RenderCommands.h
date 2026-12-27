#pragma once
#include "Graphics/ZNRenderCommands.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	// Writes into the command buffer of one frame.
	class RenderCommands : public ZNRenderCommands
	{
	public:
		explicit RenderCommands(id<MTLCommandBuffer> frame);

		void Begin(ZNRenderTexture& target) override;
		void End() override;
		void SetPipeline(const ZNPipeline& pipeline) override;
		void SetTexture(uint32 slot, ZNRenderTexture& texture) override;
		void SetConstants(uint32 slot, const void* data, uint32 bytes) override;
		void Draw(uint32 vertices) override;

	private:
		id<MTLCommandBuffer>        frame;
		id<MTLRenderCommandEncoder> pass = nil;
	};
}
