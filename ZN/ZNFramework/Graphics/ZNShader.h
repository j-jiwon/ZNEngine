#pragma once
#include "ZNPipeline.h"
#include <filesystem>

namespace ZNFramework
{
	class ZNShader
	{
	public:
		ZNShader() = default;
		virtual ~ZNShader() = default;

		virtual void Load(const std::filesystem::path& file) { desc.shader = file.filename().wstring(); }
		virtual void Bind() {}   // only the D3D12 renderer
		virtual void EnableAlphaBlend() { desc.blend = BlendMode::Alpha; }
		virtual void EnableAdditiveBlend() { desc.blend = BlendMode::Add; }
		virtual void DisableDepthTest() { desc.depth = DepthMode::None; }
		virtual void DisableDepthWrite() { desc.depth = DepthMode::Read; }
		// Only for meshes whose triangles are all counterclockwise seen from outside.
		virtual void HideBackFaces() { desc.hideBackFaces = true; }
		// For objects drawn in the forward pass, which goes into the HDR scene color.
		virtual void TargetSceneColor() { desc.target = TextureFormat::RGBA16F; }
		// Also for the forward pass: gets the opaque scene drawn so far at t0, its world positions at t1 and
		// the sky at t2, in place of the material's textures. Drawn before the others there.
		void ReadScene() { readsScene = true; }
		bool ReadsScene() const { return readsScene; }

		// All of the above, for a renderer that makes its own pipeline of it (see ZNSceneDrawer).
		const PipelineDesc& GetDesc() const { return desc; }

	private:
		PipelineDesc desc = { L"", TextureFormat::RGBA8, BlendMode::None, DepthMode::Write };
		bool readsScene = false;
	};
}
