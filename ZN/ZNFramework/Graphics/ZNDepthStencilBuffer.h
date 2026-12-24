#pragma once

namespace ZNFramework
{
	class ZNDepthStencilBuffer
	{
	public:
		ZNDepthStencilBuffer() = default;
		virtual ~ZNDepthStencilBuffer() = default;

		virtual void Init() = 0;
	};
}