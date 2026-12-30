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
		void Begin(const std::vector<ZNRenderTexture*>& targets, ZNRenderTexture* depth, bool clear = false) override;
		void Begin(ZNCubeTexture& target, uint32 side, uint32 mip = 0) override;
		void Begin(ZNCubeTexture& target, uint32 side, ZNRenderTexture& depth) override;
		void SetArea(float left = 0.0f, float top = 0.0f, float right = 1.0f, float bottom = 1.0f) override;
		void End() override;
		void Copy(ZNRenderTexture& from, ZNRenderTexture& to) override;
		void SetPipeline(const ZNPipeline& pipeline) override;
		void SetTexture(uint32 slot, ZNRenderTexture& texture) override;
		void SetTexture(uint32 slot, const ZNTexture& texture) override;
		void SetTexture(uint32 slot, const ZNCubeTexture& texture) override;
		void SetConstants(uint32 slot, const void* data, uint32 bytes) override;
		void SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count) override;
		void Draw(uint32 vertices) override;
		void Draw(const ZNMesh& mesh, uint32 instances = 1) override;

	private:
		void Start(MTLRenderPassDescriptor* desc);
		void Bind(id<MTLTexture> texture, uint32 slot);   // for both shaders

		id<MTLCommandBuffer>        frame;
		id<MTLRenderCommandEncoder> pass = nil;
		float                       area[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	};
}
