#pragma once
#include <string>

namespace ZNFramework
{
	class ZNShader
	{
	public:
		ZNShader() = default;
		virtual ~ZNShader() = default;

		virtual void Load(const std::wstring& filepath) = 0;
		virtual void Bind() = 0;
		virtual void EnableAlphaBlend() {}
		virtual void EnableAdditiveBlend() {}
		virtual void DisableDepthTest() {}
		virtual void DisableDepthWrite() {}
		// Only for meshes whose triangles are all counterclockwise seen from outside.
		virtual void HideBackFaces() {}
		// For objects drawn in the forward pass, which goes into the HDR scene color.
		virtual void TargetSceneColor() {}
	};
}
