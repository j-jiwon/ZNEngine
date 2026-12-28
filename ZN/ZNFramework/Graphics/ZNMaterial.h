#pragma once
#include <array>
#include <string>
#include "TextureType.h"
#include "ZNMaterialParams.h"

namespace ZNFramework
{
	class ZNShader;
	class ZNTexture;
	class ZNRenderTexture;

	class ZNMaterial
	{
	public:
		ZNMaterial() = default;
		virtual ~ZNMaterial();
		ZNMaterial(const ZNMaterial&) = delete;
		ZNMaterial& operator=(const ZNMaterial&) = delete;

		virtual void Init() {}

		void SetShader(ZNShader* inShader) { shader = inShader; }
		const ZNShader* GetShader() const { return shader; }
		void SetTexture(TextureType type, ZNTexture* texture);   // deletes it when done
		ZNTexture* GetTexture(TextureType type) const { return textures[static_cast<size_t>(type)]; }   // null if none
		// Use a rendered picture as albedo; null for the texture again. It must live as long as it is used.
		void SetAlbedo(ZNRenderTexture* texture) { albedoRendered = texture; }
		ZNRenderTexture* GetRenderedAlbedo() const { return albedoRendered; }   // null if none
		// Copy texture bindings from another material (non-owning — caller keeps ownership)
		void CopyTexturesFrom(const ZNMaterial* other);

		void SetParams(const MaterialParams& inParams) { params = inParams; }
		const MaterialParams& GetParams() const { return params; }

		virtual void Bind() = 0;
		// See ZNShader::ReadScene.
		bool ReadsScene() const;

	protected:
		static constexpr size_t kTextures = static_cast<size_t>(TextureType::Count);

		ZNShader* shader = nullptr;
		std::array<ZNTexture*, kTextures> textures = {};
		std::array<bool, kTextures>       ownsTexture = {};
		ZNRenderTexture* albedoRendered = nullptr;   // used in place of the albedo texture
		MaterialParams params;
	};
}
