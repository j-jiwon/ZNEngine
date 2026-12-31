#pragma once
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "D3D12Utils.h"
#include <memory>

namespace ZNFramework
{
	// Made on another thread, because compiling takes long and there are many. One that is needed sooner
	// is made, or waited for, by who asks.
	class Pipeline : public ZNPipeline
	{
	public:
		explicit Pipeline(const PipelineDesc& desc);
		ID3D12PipelineState* GetState() const;   // throws when it cannot be made

	private:
		struct Work;
		std::shared_ptr<Work> work;
	};
}
