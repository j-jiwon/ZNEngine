#include "RenderTexture.h"
#include <stdexcept>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth)
	{
		if (depth)
			throw std::runtime_error("render textures with depth are not written for Metal yet");
		auto* texture = new RenderTexture();
		texture->Init(width, height, ToMetal(format));
		return texture;
	}
}

void RenderTexture::Init(uint32 width, uint32 height, MTLPixelFormat format)
{
	MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
	desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	desc.storageMode = MTLStorageModePrivate;
	Wrap([GetMetalDevice() newTextureWithDescriptor:desc]);
}

void RenderTexture::Wrap(id<MTLTexture> inTexture)
{
	if (!inTexture)
		throw std::runtime_error("could not make a texture");
	texture = inTexture;
	empty = true;
}

void RenderTexture::Resize(uint32 width, uint32 height)
{
	Init(width, height, texture.pixelFormat);
}

MTLRenderPassDescriptor* RenderTexture::BeginPass()
{
	MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
	pass.colorAttachments[0].texture = texture;
	pass.colorAttachments[0].loadAction = empty ? MTLLoadActionClear : MTLLoadActionLoad;
	pass.colorAttachments[0].storeAction = MTLStoreActionStore;
	pass.colorAttachments[0].clearColor = clearColor;
	empty = false;
	return pass;
}
