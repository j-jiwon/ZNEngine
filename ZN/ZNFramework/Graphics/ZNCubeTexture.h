#pragma once

namespace ZNFramework
{
	// Six pictures around a point: a sky, or what a scene reflects.
	// Made with Platform::LoadCubeTexture or Platform::CreateCubeTexture.
	class ZNCubeTexture
	{
	public:
		virtual ~ZNCubeTexture() = default;
	};
}
