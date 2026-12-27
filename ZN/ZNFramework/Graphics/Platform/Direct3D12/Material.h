#pragma once
#include "Graphics/ZNMaterial.h"
#include "D3D12Utils.h"
#include <array>

namespace ZNFramework
{
	class ZNShader;
	class ZNTexture;
	class Texture;
	class RenderTexture;

	class Material : public ZNMaterial
	{
	public:
		~Material() override;
		void Init() override;
		void SetShader(ZNShader* shader) override;
		void SetTexture(TextureType type, ZNTexture* texture) override;
		void CopyTexturesFrom(const ZNMaterial* other) override;
		void SetParams(const MaterialParams& params) override;
		const MaterialParams& GetParams() const override { return params; }
		void Bind() override;
		bool ReadsScene() const override;

		void SetAlbedo(const ZNRenderTexture* texture) override;

	private:
		ZNShader* shader = nullptr;
		std::array<Texture*, static_cast<size_t>(TextureType::Count)> textures = {};
		std::array<bool,     static_cast<size_t>(TextureType::Count)> ownsTexture = {};
		MaterialParams params;

		const RenderTexture* albedoRendered = nullptr;   // used in place of the albedo texture
	};
}
