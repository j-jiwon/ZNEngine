#pragma once
#include "ZNFramework/Core/ZNTypes.h"

namespace ZNFramework
{
	class ZNConstantBuffer
	{
	public:
		ZNConstantBuffer() = default;
		virtual ~ZNConstantBuffer() = default;

		virtual void Init(uint32 inSize, uint32 inCount) = 0;
	};
}
