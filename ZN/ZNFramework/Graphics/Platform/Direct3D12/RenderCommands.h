#pragma once
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class CommandQueue;
	class CubeRenderTexture;
	class RenderTexture;

	// Writes into the command list of the frame, and takes places for constants and textures from
	// ring buffers.
	class RenderCommands : public ZNRenderCommands
	{
	public:
		void Init(CommandQueue& owner);

		void StartPart(const char* name) override;
		void Begin(ZNRenderTexture& target, bool clear) override;
		void Begin(const std::vector<ZNRenderTexture*>& targets, ZNRenderTexture* depth, bool clear) override;
		void Begin(ZNCubeTexture& target, uint32 side, uint32 mip) override;
		void Begin(ZNCubeTexture& target, uint32 side, ZNRenderTexture& depth) override;
		void SetArea(float left, float top, float right, float bottom) override;
		void End() override;
		void Copy(ZNRenderTexture& from, ZNRenderTexture& to) override;
		void SetPipeline(const ZNPipeline& pipeline) override;
		void SetTexture(uint32 slot, ZNRenderTexture& texture) override;
		void SetTexture(uint32 slot, const ZNTexture& texture) override;
		void SetTexture(uint32 slot, const ZNCubeTexture& texture) override;
		void SetConstants(uint32 slot, const void* data, uint32 bytes) override;
		void SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count) override;
		void Draw(uint32 vertices) override;
		void Draw(const ZNMesh& mesh, uint32 instances) override;

		// What the texture is used for next. All of the above do this themselves.
		void Transition(RenderTexture& texture, D3D12_RESOURCE_STATES state);

	private:
		void Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES& from, D3D12_RESOURCE_STATES to);
		void Prepare(uint32 width, uint32 height);

		CommandQueue* queue = nullptr;
		ID3D12GraphicsCommandList* cmd = nullptr;
		float area[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		CubeRenderTexture* cube = nullptr;   // the one that is drawn into
	};
}
