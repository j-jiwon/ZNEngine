#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNSwapChain.h"
#include <string>
#include <vector>

namespace ZNFramework
{
	// One per part of the frame (see ZNRenderCommands::StartPart).
	struct GpuPassTiming
	{
		std::string name;
		float       ms = 0.0f;
	};

	class ZNSwapChain;

	class ZNCommandQueue
	{
	public:
		ZNCommandQueue() = default;
		virtual ~ZNCommandQueue() noexcept = default;

		virtual void Init(ZNSwapChain* inSwapChain) = 0;
		virtual void RenderBegin() = 0;
		virtual void RenderEnd() = 0;
		virtual void FlushResourceQueue() = 0;
		virtual void WaitSync() = 0;

		virtual float GetGpuFrameTimeMs() const { return 0.0f; }
		virtual const std::vector<GpuPassTiming>& GetGpuPassTimings() const
		{
			static const std::vector<GpuPassTiming> empty;
			return empty;
		}
	};
}
