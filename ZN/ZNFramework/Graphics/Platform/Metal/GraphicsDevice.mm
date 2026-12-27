#include "MetalUtils.h"
#include "ZNFramework/Graphics/ZNGraphicsDevice.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"

namespace ZNFramework
{
	// The card itself comes from GetMetalDevice(). This is what the panels show about it.
	class GraphicsDevice : public ZNGraphicsDevice
	{
	public:
		float GetGpuMemoryUsageMB() const override  { return GetMetalDevice().currentAllocatedSize / (1024.0f * 1024.0f); }
		float GetGpuMemoryBudgetMB() const override { return GetMetalDevice().recommendedMaxWorkingSetSize / (1024.0f * 1024.0f); }
	};
}

namespace ZNFramework::Platform::Metal
{
	ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return new GraphicsDevice();
	}
}
