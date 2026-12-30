#pragma once
#include "ZNFramework/Core/ZNTypes.h"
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

	// What the panels show of it. Only the D3D12 one exists, the Mac has none.
	class ZNCommandQueue
	{
	public:
		ZNCommandQueue() = default;
		virtual ~ZNCommandQueue() noexcept = default;

		virtual float GetGpuFrameTimeMs() const { return 0.0f; }
		virtual const std::vector<GpuPassTiming>& GetGpuPassTimings() const
		{
			static const std::vector<GpuPassTiming> empty;
			return empty;
		}
	};
}
