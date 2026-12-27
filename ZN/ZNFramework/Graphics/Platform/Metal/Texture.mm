#include "Texture.h"
#import <MetalKit/MetalKit.h>
#include <filesystem>
#include <stdexcept>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNTexture* CreateTexture()
	{
		return new Texture();
	}
}

namespace
{
	id<MTLTexture> Load(NSData* picture, bool srgb, const std::string& name)
	{
		static MTKTextureLoader* loader = [[MTKTextureLoader alloc] initWithDevice:GetMetalDevice()];
		NSDictionary* options = @{
			MTKTextureLoaderOptionSRGB : @(srgb),
			MTKTextureLoaderOptionAllocateMipmaps : @YES,
			MTKTextureLoaderOptionGenerateMipmaps : @YES };
		NSError* error = nil;
		id<MTLTexture> texture = picture ? [loader newTextureWithData:picture options:options error:&error] : nil;
		if (!texture)
			throw std::runtime_error("cannot load " + name + (error ? std::string(": ") + error.localizedDescription.UTF8String : std::string()));
		return texture;
	}
}

void Texture::Init(const std::wstring& path, bool srgb)
{
	const std::string file = std::filesystem::path(path).string();
	texture = Load([NSData dataWithContentsOfFile:[NSString stringWithUTF8String:file.c_str()]], srgb, file);
}

void Texture::InitFromMemory(const void* data, size_t size, bool srgb)
{
	texture = Load([NSData dataWithBytes:data length:size], srgb, "a picture inside a model");
}

void Texture::InitSolidColor(uint8 r, uint8 g, uint8 b, uint8 a)
{
	MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:1 height:1 mipmapped:NO];
	texture = [GetMetalDevice() newTextureWithDescriptor:desc];
	if (!texture)
		throw std::runtime_error("could not make a texture");
	const uint8 color[4] = { r, g, b, a };
	[texture replaceRegion:MTLRegionMake2D(0, 0, 1, 1) mipmapLevel:0 withBytes:color bytesPerRow:sizeof(color)];
}
