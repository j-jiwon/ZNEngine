#pragma once
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	// Writes into the command buffer of one frame.
	class RenderCommands : public ZNRenderCommands
	{
	public:
		explicit RenderCommands(id<MTLCommandBuffer> frame);

		void Begin(ZNRenderTexture& target, bool clear = false) override;
		void End() override;
		void SetPipeline(const ZNPipeline& pipeline) override;
		void SetTexture(uint32 slot, ZNRenderTexture& texture) override;
		void SetTexture(uint32 slot, const ZNTexture& texture) override;
		void SetConstants(uint32 slot, const void* data, uint32 bytes) override;
		void SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count) override;
		void Draw(uint32 vertices) override;
		void Draw(const ZNMesh& mesh, uint32 instances = 1) override;

	private:
		id<MTLCommandBuffer>        frame;
		id<MTLRenderCommandEncoder> pass = nil;
	};
}
