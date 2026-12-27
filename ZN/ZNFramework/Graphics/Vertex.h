#pragma once
#include "ZNFramework/Math/ZNVector2.h"
#include "ZNFramework/Math/ZNVector3.h"
#include "ZNFramework/Math/ZNVector4.h"

namespace ZNFramework
{
	struct Vertex
	{
		Vertex() {}

		Vertex(ZNVector3 p, ZNVector4 c, ZNVector2 u, ZNVector3 n = ZNVector3(0, 0, 1))
			: pos(p), color(c), uv(u), normal(n)
		{
		}

		ZNVector3 pos;
		ZNVector4 color;
		ZNVector2 uv;
		ZNVector3 normal;
	};
}
