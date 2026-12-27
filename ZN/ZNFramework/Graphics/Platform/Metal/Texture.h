#pragma once
#include "ZNFramework/Graphics/ZNTexture.h"
#include "MetalUtils.h"

namespace ZNFramework
{
	class Texture : public ZNTexture
	{
	public:
		void Init(const std::wstring& path, bool srgb) override;
		void InitFromMemory(const void* data, size_t size, bool srgb) override;
		void InitSolidColor(uint8 r, uint8 g, uint8 b, uint8 a) override;

		id<MTLTexture> GetTexture() const { return texture; }

	private:
		id<MTLTexture> texture = nil;
	};
}
