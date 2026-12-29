#include "RenderTexture.h"
#include <stdexcept>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth)
	{
		auto* texture = new RenderTexture();
		texture->Init(width, height, ToMetal(format), depth);
		return texture;
	}

	uint64 GetUIImage(ZNRenderTexture& texture, int)
	{
		return reinterpret_cast<uint64>((__bridge void*)static_cast<RenderTexture&>(texture).GetGray());
	}
}

void RenderTexture::Init(uint32 width, uint32 height, MTLPixelFormat format, bool withDepth)
{
	MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
	desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	desc.storageMode = MTLStorageModePrivate;
	Wrap([GetMetalDevice() newTextureWithDescriptor:desc]);
	if (format == kDepthFormat)
		depth = texture;
	if (!withDepth || depth)
		return;
	desc.pixelFormat = kDepthFormat;
	desc.usage = MTLTextureUsageRenderTarget;
	depth = [GetMetalDevice() newTextureWithDescriptor:desc];
	if (!depth)
		throw std::runtime_error("could not make a depth texture");
}

void RenderTexture::Wrap(id<MTLTexture> inTexture)
{
	if (!inTexture)
		throw std::runtime_error("could not make a texture");
	texture = inTexture;
	gray = nil;
	depth = nil;
	empty = depthEmpty = true;
}

id<MTLTexture> RenderTexture::GetGray()
{
	if (texture.pixelFormat != kDepthFormat && texture.pixelFormat != MTLPixelFormatR32Float)
		return texture;
	if (!gray)
		gray = [texture newTextureViewWithPixelFormat:texture.pixelFormat
		                                  textureType:MTLTextureType2D
		                                       levels:NSMakeRange(0, 1)
		                                       slices:NSMakeRange(0, 1)
		                                      swizzle:MTLTextureSwizzleChannelsMake(MTLTextureSwizzleRed, MTLTextureSwizzleRed, MTLTextureSwizzleRed, MTLTextureSwizzleOne)];
	return gray;
}

void RenderTexture::Resize(uint32 width, uint32 height)
{
	Init(width, height, texture.pixelFormat, depth != nil);
}

MTLRenderPassDescriptor* RenderTexture::BeginPass(bool clear)
{
	MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
	if (texture != depth)
		AddColor(pass, 0, clear);
	if (depth)
		AddDepth(pass, clear);
	return pass;
}

void RenderTexture::AddColor(MTLRenderPassDescriptor* pass, uint32 index, bool clear)
{
	pass.colorAttachments[index].texture = texture;
	pass.colorAttachments[index].loadAction = clear || empty ? MTLLoadActionClear : MTLLoadActionLoad;
	pass.colorAttachments[index].storeAction = MTLStoreActionStore;
	pass.colorAttachments[index].clearColor = clearColor;
	empty = false;
}

void RenderTexture::AddDepth(MTLRenderPassDescriptor* pass, bool clear)
{
	pass.depthAttachment.texture = depth;
	pass.depthAttachment.loadAction = clear || depthEmpty ? MTLLoadActionClear : MTLLoadActionLoad;
	pass.depthAttachment.storeAction = MTLStoreActionStore;
	pass.depthAttachment.clearDepth = 1.0;
	depthEmpty = false;
}
