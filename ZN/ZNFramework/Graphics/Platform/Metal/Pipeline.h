#pragma once
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class Pipeline : public ZNPipeline
	{
	public:
		explicit Pipeline(const PipelineDesc& desc);
		id<MTLRenderPipelineState> GetState() const { return state; }
		id<MTLDepthStencilState>   GetDepth() const { return depth; }

		bool HidesBackFaces() const { return hideBackFaces; }

	private:
		id<MTLRenderPipelineState> state = nil;
		id<MTLDepthStencilState>   depth = nil;
		bool                       hideBackFaces = false;
	};
}
