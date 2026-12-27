#pragma once

#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

using int8 = std::int8_t;
using int16 = std::int16_t;
using int32 = std::int32_t;
using int64 = std::int64_t;
using uint8 = std::uint8_t;
using uint16 = std::uint16_t;
using uint32 = std::uint32_t;
using uint64 = std::uint64_t;

#include "ZNFramework/Math/ZNPoint.h"
#include "ZNFramework/Math/ZNVector2.h"
#include "ZNFramework/Math/ZNVector3.h"
#include "ZNFramework/Math/ZNVector4.h"

#include "ZNFramework/Math/ZNMatrix2.h"
#include "ZNFramework/Math/ZNMatrix3.h"
#include "ZNFramework/Math/ZNMatrix4.h"

#include "ZNFramework/Math/ZNLinearTransform2.h"
#include "ZNFramework/Math/ZNLinearTransform3.h"
#include "ZNFramework/Math/ZNAffineTransform2.h"
#include "ZNFramework/Math/ZNAffineTransform3.h"

#include "ZNFramework/Graphics/ZNColor.h"
#include "ZNFramework/Scene/ZNCamera.h"
#include "ZNFramework/Core/ZNTimer.h"
#include "ZNFramework/Core/ZNLog.h"

#include "ZNFramework/Window/ZNInputDef.h"

#include "ZNFramework/Application/ZNApplication.h"
#include "ZNFramework/Window/ZNWindow.h"
#include "ZNFramework/Graphics/ZNGraphicsDevice.h"
#include "ZNFramework/Graphics/ZNCommandQueue.h"
#include "ZNFramework/Graphics/ZNSwapChain.h"
#include "ZNFramework/Graphics/ZNRootSignature.h"
#include "ZNFramework/Graphics/ZNMesh.h"
#include "ZNFramework/Graphics/ZNShader.h"
#include "ZNFramework/Graphics/ZNConstantBuffer.h"
#include "ZNFramework/Graphics/ZNTableDescriptorHeap.h"
#include "ZNFramework/Graphics/ZNTexture.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNDepthStencilBuffer.h"
#include "ZNFramework/Graphics/ZNMaterial.h"
#include "ZNFramework/Graphics/ZNModelLoader.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include "ZNFramework/Graphics/ZNMeshFactory.h"
#include "ZNFramework/Graphics/ZNMaterialFactory.h"

#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Math/ZNTransform.h"

namespace ZNFramework
{
	struct Vertex
	{
		Vertex() {}

		Vertex(ZNVector3 p, ZNVector4 c, ZNVector2 u, ZNVector3 n = ZNVector3(0, 0, 1))
			: pos(p), color(c), uv(u), normal(n)
		{
		}

		ZNVector3 pos;
		ZNVector4 color;
		ZNVector2 uv;
		ZNVector3 normal;
	};

	// Transform matrices for shader (cbTransform : register(b0))
	struct TransformMatrices
	{
		ZNMatrix4 world;
		ZNMatrix4 view;
		ZNMatrix4 projection;
	};

	enum class TextureType : uint8
	{
		Albedo = 0,   // t0: Base color
		Normal = 1,   // t1: Normal map
		ARM = 2,      // t2: AO(R), Roughness(G), Metallic(B)
		Emissive = 3, // t4, not t3 (see Material::Bind's register table)
		Count = 4
	};

	// Light data for shader (cbLight : register(b2))
	struct LightData
	{
		// Primary light (can be any type)
		ZNVector3 position = ZNVector3(0.0f, 0.0f, 0.0f); // Light position (for point/spot)
		int lightType = 0; // 0=Directional, 1=Point, 2=Spot

		ZNVector3 direction = ZNVector3(0.0f, -1.0f, 0.0f); // Light direction (world space)
		float intensity = 1.0f;

		ZNVector3 color = ZNVector3(1.0f, 1.0f, 1.0f); // Light color
		float ambientIntensity = 0.2f; // Ambient light intensity

		ZNVector3 cameraPos = ZNVector3(0.0f, 0.0f, 0.0f); // Camera position for specular
		float cutoffAngle = 0.0f; // Spot light inner cutoff angle (cosine)

		// Attenuation for point/spot lights
		float constant = 1.0f;
		float linear = 0.09f;
		float quadratic = 0.032f;
		float outerCutoffAngle = 0.0f; // Spot light outer cutoff angle (cosine)

		// Secondary directional light (always active)
		ZNVector3 dirLightDirection = ZNVector3(0.0f, -1.0f, 0.0f); // Directional light direction
		float dirLightIntensity = 0.0f; // 0 = disabled

		ZNVector3 dirLightColor = ZNVector3(1.0f, 1.0f, 1.0f); // Directional light color
		float dirLightPadding = 0.0f; // Padding for 16-byte alignment
	};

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

// Include Scene headers after Transform definition to avoid circular dependencies
#include "ZNFramework/Scene/ZNScene.h"
#include "ZNFramework/Scene/ZNGameObject.h"

#ifdef __APPLE__
extern "C" int _NSGetExecutablePath(char* path, uint32_t* size);   // from <mach-o/dyld.h>
#endif

inline std::filesystem::path GetExecutablePath()
{
#ifdef __APPLE__
	char buffer[4096];
	uint32_t size = sizeof(buffer);
	if (_NSGetExecutablePath(buffer, &size) != 0)
		return std::filesystem::current_path();
	return std::filesystem::canonical(buffer).parent_path();
#else
	wchar_t buffer[MAX_PATH];
	GetModuleFileNameW(nullptr, buffer, MAX_PATH);
	std::filesystem::path exePath(buffer);
	return exePath.parent_path();
#endif
}

inline std::filesystem::path GetResourcePath()
{
	// Beside the exe when packaged, else in the folder of the repository: somewhere above the build folder.
	const std::filesystem::path start = GetExecutablePath();
	for (std::filesystem::path folder = start; ; folder = folder.parent_path())
	{
		if (std::filesystem::exists(folder / L"Resources" / L"Shaders"))
			return folder / L"Resources";
		if (folder == folder.parent_path())
			return start / L"Resources";   // nowhere: whoever opens a file there reports it
	}
}
