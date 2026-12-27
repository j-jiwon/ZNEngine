#pragma once
#include <filesystem>

namespace ZNFramework
{
	class ZNShader
	{
	public:
		ZNShader() = default;
		virtual ~ZNShader() = default;

		virtual void Load(const std::filesystem::path& file) = 0;
		virtual void Bind() = 0;
		virtual void EnableAlphaBlend() {}
		virtual void EnableAdditiveBlend() {}
		virtual void DisableDepthTest() {}
		virtual void DisableDepthWrite() {}
		// Only for meshes whose triangles are all counterclockwise seen from outside.
		virtual void HideBackFaces() {}
		// For objects drawn in the forward pass, which goes into the HDR scene color.
		virtual void TargetSceneColor() {}
		// Also for the forward pass: gets the opaque scene drawn so far at t0, its world positions at t1 and
		// the sky at t2, in place of the material's textures. Drawn before the others there.
		virtual void ReadScene() {}
		virtual bool ReadsScene() const { return false; }
	};
}
