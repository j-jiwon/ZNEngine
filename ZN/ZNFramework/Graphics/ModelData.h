#pragma once
#include "TextureType.h"
#include "Vertex.h"
#include "ZNMaterialParams.h"
#include <string>
#include <vector>

namespace ZNFramework
{
	// What a model file holds (see ZNModelLoader).
	struct MeshData
	{
		std::vector<Vertex> vertices;
		std::vector<uint32> indices;
		uint32 materialIndex = 0;
	};

	struct MaterialData
	{
		MaterialParams params;
		std::wstring texturePaths[static_cast<size_t>(TextureType::Count)];
		// Populated instead of texturePaths when the source texture is embedded in the
		// model file itself (e.g. GLB) rather than referencing a file on disk.
		std::vector<uint8> embeddedTextureData[static_cast<size_t>(TextureType::Count)];
	};

	struct ModelData
	{
		std::vector<MeshData> meshes;
		std::vector<MaterialData> materials;
	};
}
