#pragma once
#include <string>
#include "TextureFormat.h"

namespace ZNFramework
{
	enum class BlendMode { None, Add };

	struct PipelineDesc
	{
		std::wstring  shader;                          // file in Resources/Shaders
		TextureFormat target = TextureFormat::RGBA8;   // what it draws into
		BlendMode     blend  = BlendMode::None;
	};

	// How something is drawn: the shader and the settings that go with it. Without depth and vertex
	// buffers so far, which is enough for effects over the whole picture (fullscreen.hlsli).
	// Made with Platform::CreatePipeline.
	class ZNPipeline
	{
	public:
		virtual ~ZNPipeline() = default;
	};
}
