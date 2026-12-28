#pragma once

namespace ZNFramework
{
	// Six pictures around a point: a sky, or what a scene reflects.
	// Made with Platform::LoadCubeTexture, Platform::CreateCubeTexture or ZNCommandQueue::AddCubemapCapture.
	class ZNCubeTexture
	{
	public:
		virtual ~ZNCubeTexture() = default;
	};
}
