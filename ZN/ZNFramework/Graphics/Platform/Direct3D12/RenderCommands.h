#pragma once
#include "Graphics/ZNRenderCommands.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class RenderTexture;

	// Writes into the command list of the frame, and takes the places for constants and textures from the
	// same ring buffers as the meshes.
	class RenderCommands : public ZNRenderCommands
	{
	public:
		void Init(ID3D12GraphicsCommandList* list) { cmd = list; }

		void Begin(ZNRenderTexture& target) override;
		void End() override {}
		void SetPipeline(const ZNPipeline& pipeline) override;
		void SetTexture(uint32 slot, ZNRenderTexture& texture) override;
		void SetConstants(uint32 slot, const void* data, uint32 bytes) override;
		void Draw(uint32 vertices) override;

	private:
		void Transition(RenderTexture& texture, D3D12_RESOURCE_STATES state);

		ID3D12GraphicsCommandList* cmd = nullptr;
	};
}
