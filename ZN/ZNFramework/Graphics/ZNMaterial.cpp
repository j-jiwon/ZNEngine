#include "ZNMaterial.h"
#include "ZNShader.h"
#include "ZNTexture.h"
#include "ZNFramework.h"

using namespace ZNFramework;

ZNMaterial::~ZNMaterial()
{
	static_assert(kTextures == static_cast<size_t>(TextureType::Count));
	for (size_t i = 0; i < kTextures; ++i)
		if (ownsTexture[i])
			delete textures[i];
}

void ZNMaterial::SetTexture(TextureType type, ZNTexture* texture)
{
	const size_t index = static_cast<size_t>(type);
	if (index >= kTextures)
		return;
	if (ownsTexture[index])
		delete textures[index];
	textures[index]    = texture;
	ownsTexture[index] = true;
	if (type == TextureType::Albedo)
		params.useAlbedoTexture = texture ? 1.0f : 0.0f;
	else if (type == TextureType::ARM)
		params.useARMTexture = texture ? 1.0f : 0.0f;
}

void ZNMaterial::CopyTexturesFrom(const ZNMaterial* other)
{
	if (!other)
		return;
	for (size_t i = 0; i < kTextures; ++i)
	{
		if (!other->textures[i])
			continue;
		if (ownsTexture[i])
			delete textures[i];
		textures[i]    = other->textures[i];
		ownsTexture[i] = false;   // borrowed: the other material owns it
	}
}

bool ZNMaterial::ReadsScene() const
{
	return shader && shader->ReadsScene();
}
