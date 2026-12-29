#pragma once
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class RenderTexture : public ZNRenderTexture
	{
	public:
		void Init(uint32 width, uint32 height, MTLPixelFormat format, bool depth);
		// Uses a texture that someone else made, such as the one the window shows next.
		void Wrap(id<MTLTexture> texture);

		void   Resize(uint32 width, uint32 height) override;
		uint32 GetWidth() const override  { return static_cast<uint32>(texture.width); }
		uint32 GetHeight() const override { return static_cast<uint32>(texture.height); }
		void   SetClearColor(float r, float g, float b, float a = 1.0f) override { clearColor = MTLClearColorMake(r, g, b, a); }

		id<MTLTexture> GetTexture() const { return texture; }
		id<MTLTexture> GetGray();   // to look at: the same texture, but with one number per pixel it is gray, not red
		// It was copied into: there is something to draw over.
		void SetFilled() { empty = false; }
		// To draw over what is there, or over the clear color the first time and when asked to.
		MTLRenderPassDescriptor* BeginPass(bool clear);
		// The same, as one part of a pass into several textures.
		void AddColor(MTLRenderPassDescriptor* pass, uint32 index, bool clear);
		void AddDepth(MTLRenderPassDescriptor* pass, bool clear);

	private:
		id<MTLTexture> texture = nil;
		id<MTLTexture> gray = nil;
		id<MTLTexture> depth = nil;   // may stay nil; the same as texture with the format Depth
		MTLClearColor  clearColor = { 0.0, 0.0, 0.0, 1.0 };
		bool           empty = true, depthEmpty = true;
	};
}
