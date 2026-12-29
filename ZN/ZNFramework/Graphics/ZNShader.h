#pragma once
#include "ZNPipeline.h"
#include <filesystem>

namespace ZNFramework
{
	// Which shader an object is drawn with, and how. ZNSceneDrawer makes the pipeline of it when it is needed.
	class ZNShader
	{
	public:
		void Load(const std::filesystem::path& file) { desc.shader = file.filename().wstring(); }
		void EnableAlphaBlend() { desc.blend = BlendMode::Alpha; }
		void EnableAdditiveBlend() { desc.blend = BlendMode::Add; }
		void DisableDepthTest() { desc.depth = DepthMode::None; }
		void DisableDepthWrite() { desc.depth = DepthMode::Read; }
		// Only for meshes whose triangles are all counterclockwise seen from outside.
		void HideBackFaces() { desc.hideBackFaces = true; }
		// For objects drawn in the forward pass, which goes into the HDR scene color.
		void TargetSceneColor() { desc.target = TextureFormat::RGBA16F; }
		// Also for the forward pass: gets the opaque scene drawn so far at t0, its world positions at t1 and
		// the sky at t2, in place of the material's textures. Drawn before the others there.
		void ReadScene() { readsScene = true; }
		bool ReadsScene() const { return readsScene; }

		// All of the above.
		const PipelineDesc& GetDesc() const { return desc; }

	private:
		PipelineDesc desc = { L"", TextureFormat::RGBA8, BlendMode::None, DepthMode::Write };
		bool readsScene = false;
	};
}
