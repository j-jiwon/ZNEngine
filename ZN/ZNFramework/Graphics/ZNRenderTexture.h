#pragma once
#include "ZNFramework/Core/ZNTypes.h"

namespace ZNFramework
{
	// A picture that is drawn into (see ZNScene::AddOffscreenCamera) and then used as a texture.
	// Made with Platform::CreateRenderTexture.
	class ZNRenderTexture
	{
	public:
		virtual ~ZNRenderTexture() = default;

		virtual void   Resize(uint32 width, uint32 height) = 0;
		virtual uint32 GetWidth() const = 0;
		virtual uint32 GetHeight() const = 0;

		// What is there before anything is drawn. Black at first; a scene can set it to the color of its
		// surroundings (e.g. a uniform grey studio).
		virtual void SetClearColor(float r, float g, float b, float a = 1.0f) = 0;
	};
}
