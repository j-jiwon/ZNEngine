#pragma once
#include "Graphics/ZNPipeline.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class Pipeline : public ZNPipeline
	{
	public:
		explicit Pipeline(const PipelineDesc& desc);
		id<MTLRenderPipelineState> GetState() const { return state; }

	private:
		id<MTLRenderPipelineState> state = nil;
	};
}
