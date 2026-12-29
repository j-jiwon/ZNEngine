#include "CubeTexture.h"
#import <ImageIO/ImageIO.h>
#include "ZNFramework/Graphics/Panorama.h"
#include "ZNFramework/Graphics/ZNPicture.h"
#include <map>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNCubeTexture* CreateCubeTexture(uint32 size, uint32 mips, TextureFormat format, uint32 count)
	{
		auto* texture = new CubeTexture();
		texture->Init(size, mips, format, count);
		return texture;
	}

	std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb)
	{
		// The same panorama at the same size is read once and shared, as long as somebody holds it.
		static std::map<std::tuple<std::filesystem::path, uint32, bool>, std::weak_ptr<CubeTexture>> loaded;
		std::weak_ptr<CubeTexture>& known = loaded[{ path, faceSize, srgb }];
		std::shared_ptr<CubeTexture> texture = known.lock();
		if (!texture)
		{
			texture = std::make_shared<CubeTexture>();
			texture->Load(path, faceSize, srgb);
			known = texture;
		}
		return texture;
	}
}

namespace
{
	// The bytes of the file as they are, without matching colors. Only a picture that says it is sRGB is made
	// linear, which is what the D3D12 side gets from DirectXTex.
	ZNPicture ReadPicture(CGImageSourceRef source, const std::string& name)
	{
		CGImageRef image = source ? CGImageSourceCreateImageAtIndex(source, 0, nullptr) : nullptr;
		if (!image)
		{
			if (source)
				CFRelease(source);
			throw std::runtime_error("cannot load " + name);
		}
		NSDictionary* about = CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source, 0, nullptr));
		NSDictionary* exif = about[(__bridge NSString*)kCGImagePropertyExifDictionary];
		const bool isSRGB = [exif[(__bridge NSString*)kCGImagePropertyExifColorSpace] intValue] == 1;

		ZNPicture picture;
		picture.width = static_cast<uint32>(CGImageGetWidth(image));
		picture.height = static_cast<uint32>(CGImageGetHeight(image));
		picture.pixels.resize(static_cast<size_t>(picture.width) * picture.height * 4);
		// In the color space of the picture itself, so that nothing is converted.
		CGColorSpaceRef colors = CGImageGetColorSpace(image);
		const bool isRGB = colors && CGColorSpaceGetModel(colors) == kCGColorSpaceModelRGB;
		CGColorSpaceRef target = isRGB ? CGColorSpaceRetain(colors) : CGColorSpaceCreateDeviceRGB();
		CGContextRef context = CGBitmapContextCreate(picture.pixels.data(), picture.width, picture.height, 8, picture.width * size_t(4), target,
			static_cast<uint32>(kCGImageAlphaNoneSkipLast) | static_cast<uint32>(kCGBitmapByteOrder32Big));
		if (context)
			CGContextDrawImage(context, CGRectMake(0, 0, picture.width, picture.height), image);
		const bool drawn = context != nullptr;
		CGContextRelease(context);
		CGColorSpaceRelease(target);
		CGImageRelease(image);
		CFRelease(source);
		if (!drawn)
			throw std::runtime_error("cannot read the pixels of " + name);

		if (isSRGB)
			LinearFromSRGB(picture.pixels);
		return picture;
	}
}

namespace ZNFramework::Platform::Metal
{
	ZNPicture ReadPicture(const std::vector<uint8>& file)
	{
		NSData* data = [NSData dataWithBytes:file.data() length:file.size()];
		return ::ReadPicture(CGImageSourceCreateWithData((__bridge CFDataRef)data, nullptr), "a picture in memory");
	}
}

void CubeTexture::Init(uint32 size, uint32 mips, TextureFormat format, uint32 count)
{
	MTLTextureDescriptor* desc = [MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:ToMetal(format) size:size mipmapped:NO];
	desc.mipmapLevelCount = mips;
	desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
	desc.storageMode = MTLStorageModePrivate;
	if (format == TextureFormat::Depth)
	{
		desc.textureType = MTLTextureTypeCubeArray;
		desc.arrayLength = count;
	}
	texture = [GetMetalDevice() newTextureWithDescriptor:desc];
	if (!texture)
		throw std::runtime_error("could not make a cube texture");
}

void CubeTexture::Load(const std::filesystem::path& path, uint32 sideSize, bool srgb)
{
	NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.string().c_str()]];
	const ZNPicture panorama = ::ReadPicture(CGImageSourceCreateWithURL((__bridge CFURLRef)url, nullptr), path.string());
	const std::vector<uint8> sides = PanoramaToCube(panorama.pixels, panorama.width, panorama.height, sideSize);

	MTLTextureDescriptor* desc = [MTLTextureDescriptor
		textureCubeDescriptorWithPixelFormat:srgb ? MTLPixelFormatRGBA8Unorm_sRGB : MTLPixelFormatRGBA8Unorm size:sideSize mipmapped:NO];
	texture = [GetMetalDevice() newTextureWithDescriptor:desc];
	if (!texture)
		throw std::runtime_error("could not make a cube texture");
	const NSUInteger rowBytes = sideSize * NSUInteger(4), sideBytes = rowBytes * sideSize;
	for (NSUInteger side = 0; side < 6; ++side)
		[texture replaceRegion:MTLRegionMake2D(0, 0, sideSize, sideSize)
		           mipmapLevel:0
		                 slice:side
		             withBytes:sides.data() + side * sideBytes
		           bytesPerRow:rowBytes
		         bytesPerImage:sideBytes];
}

MTLRenderPassDescriptor* CubeTexture::BeginPass(uint32 side, uint32 mip)
{
	MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
	const bool isDepth = texture.pixelFormat == kDepthFormat;
	MTLRenderPassAttachmentDescriptor* target = isDepth ? static_cast<MTLRenderPassAttachmentDescriptor*>(pass.depthAttachment)
	                                                    : static_cast<MTLRenderPassAttachmentDescriptor*>(pass.colorAttachments[0]);
	target.texture = texture;
	target.slice = side;
	target.level = mip;
	target.loadAction = MTLLoadActionClear;
	target.storeAction = MTLStoreActionStore;
	if (isDepth)
		pass.depthAttachment.clearDepth = 1.0;
	else
		pass.colorAttachments[0].clearColor = MTLClearColorMake(0.0, 0.0, 0.0, 1.0);
	return pass;
}
