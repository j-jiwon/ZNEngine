#pragma once
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class Pipeline : public ZNPipeline
	{
	public:
		explicit Pipeline(const PipelineDesc& desc);
		ID3D12PipelineState* GetState() const { return state.Get(); }

	private:
		ComPtr<ID3D12PipelineState> state;
	};
}
