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
}

void RenderTexture::Init(uint32 width, uint32 height, MTLPixelFormat format, bool withDepth)
{
	MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
	desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	desc.storageMode = MTLStorageModePrivate;
	Wrap([GetMetalDevice() newTextureWithDescriptor:desc]);
	if (!withDepth)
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
	depth = nil;
	empty = true;
}

void RenderTexture::Resize(uint32 width, uint32 height)
{
	Init(width, height, texture.pixelFormat, depth != nil);
}

MTLRenderPassDescriptor* RenderTexture::BeginPass(bool clear)
{
	const bool fresh = clear || empty;
	MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
	pass.colorAttachments[0].texture = texture;
	pass.colorAttachments[0].loadAction = fresh ? MTLLoadActionClear : MTLLoadActionLoad;
	pass.colorAttachments[0].storeAction = MTLStoreActionStore;
	pass.colorAttachments[0].clearColor = clearColor;
	if (depth)
	{
		pass.depthAttachment.texture = depth;
		pass.depthAttachment.loadAction = fresh ? MTLLoadActionClear : MTLLoadActionLoad;
		pass.depthAttachment.storeAction = MTLStoreActionStore;
		pass.depthAttachment.clearDepth = 1.0;
	}
	empty = false;
	return pass;
}
