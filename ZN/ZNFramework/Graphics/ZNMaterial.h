#pragma once
#include <string>
#include "ZNMaterialParams.h"

namespace ZNFramework
{
	class ZNShader;
	class ZNTexture;
	class ZNRenderTexture;
	enum class TextureType : unsigned char;

	class ZNMaterial
	{
	public:
		ZNMaterial() = default;
		virtual ~ZNMaterial() = default;

		virtual void Init() = 0;
		virtual void SetShader(ZNShader* shader) = 0;
		virtual void SetTexture(TextureType type, ZNTexture* texture) = 0;
		// Use a rendered picture as albedo; null for the texture again. It must live as long as it is used.
		virtual void SetAlbedo(const ZNRenderTexture* texture) = 0;
		// Copy texture bindings from another material (non-owning — caller keeps ownership)
		virtual void CopyTexturesFrom(const ZNMaterial* other) = 0;
		virtual void SetParams(const MaterialParams& params) = 0;
		virtual const MaterialParams& GetParams() const = 0;
		virtual void Bind() = 0;
		// See ZNShader::ReadScene.
		virtual bool ReadsScene() const { return false; }
	};
}
