#pragma once
#include "ZNFramework/Graphics/ZNMaterial.h"

namespace ZNFramework
{
	class Material : public ZNMaterial
	{
	public:
		void Init() override;
		void Bind() override;
	};
}
