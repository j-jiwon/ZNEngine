#pragma once

namespace ZNFramework
{
	class ZNGraphicsDevice
	{
	public:
		ZNGraphicsDevice() = default;
		virtual ~ZNGraphicsDevice() noexcept = default;

		virtual float GetGpuMemoryUsageMB() const { return 0.0f; }
		virtual float GetGpuMemoryBudgetMB() const { return 0.0f; }
	};
}
