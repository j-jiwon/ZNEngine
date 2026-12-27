#pragma once
#include "ZNFramework.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class RenderTexture : public ZNRenderTexture
	{
	public:
		void Init(uint32 width, uint32 height, MTLPixelFormat format);
		// Uses a texture that someone else made, such as the one the window shows next.
		void Wrap(id<MTLTexture> texture);

		void   Resize(uint32 width, uint32 height) override;
		uint32 GetWidth() const override  { return static_cast<uint32>(texture.width); }
		uint32 GetHeight() const override { return static_cast<uint32>(texture.height); }
		void   SetClearColor(float r, float g, float b, float a = 1.0f) override { clearColor = MTLClearColorMake(r, g, b, a); }

		id<MTLTexture> GetTexture() const { return texture; }
		// To draw over what is there, or over the clear color the first time.
		MTLRenderPassDescriptor* BeginPass();

	private:
		id<MTLTexture> texture = nil;
		MTLClearColor  clearColor = { 0.0, 0.0, 0.0, 1.0 };
		bool           empty = true;
	};
}
