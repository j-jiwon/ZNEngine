#pragma once
#include "ZNFramework/Core/ZNTypes.h"

namespace ZNFramework
{
	// The pictures of a material.
	enum class TextureType : uint8
	{
		Albedo = 0,   // t0: Base color
		Normal = 1,   // t1: Normal map
		ARM = 2,      // t2: AO(R), Roughness(G), Metallic(B)
		Emissive = 3, // t4, not t3 (see Material::Bind's register table)
		Count = 4
	};
}
