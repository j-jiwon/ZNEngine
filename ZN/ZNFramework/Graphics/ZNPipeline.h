#pragma once
#include <string>
#include <vector>
#include "TextureFormat.h"

namespace ZNFramework
{
	enum class BlendMode { None, Add, Alpha };
	// None is for targets without depth. The others hide what is behind; Read leaves the depth as it is.
	enum class DepthMode { None, Write, Read };

	struct PipelineDesc
	{
		std::wstring  shader;                          // file in Resources/Shaders
		TextureFormat target = TextureFormat::RGBA8;   // what it draws into
		BlendMode     blend  = BlendMode::None;
		DepthMode     depth  = DepthMode::None;

		std::vector<TextureFormat> moreTargets;        // when it draws into several at once
		// Leaves out the triangles that are seen from behind. Meshes whose front is counterclockwise only.
		bool          hideBackFaces = false;
		bool          wireframe = false;               // only the edges of the triangles, on both sides
	};

	// How something is drawn: the shader and the settings that go with it. Either over the whole picture
	// (fullscreen.hlsli), or meshes, whose shader takes POSITION, COLOR, TEXCOORD and NORMAL in this order.
	// Both sides of a triangle are drawn. With target Depth nothing is painted: the pixel shader is not used.
	// Made with Platform::CreatePipeline.
	class ZNPipeline
	{
	public:
		virtual ~ZNPipeline() = default;
	};
}
