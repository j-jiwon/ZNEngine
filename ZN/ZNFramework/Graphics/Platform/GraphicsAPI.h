#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Graphics/TextureFormat.h"
#include <filesystem>
#include "ZNFramework/Graphics/ZNPicture.h"
#include <memory>
#include <string>

namespace ZNFramework
{
	class ZNGraphicsDevice;
	class ZNCommandQueue;
	class ZNSwapChain;
	class ZNRootSignature;
	class ZNShader;
	class ZNMesh;
	class ZNTexture;
	class ZNRenderTexture;
	class ZNPipeline;
	class ZNCubeTexture;
	class ZNConstantBuffer;
	class ZNTableDescriptorHeap;
	class ZNDepthStencilBuffer;
	class ZNMaterial;
	class ZNModelLoader;
	class ZNDirectionalLight;
	class ZNSpotLight;
	class ZNPointLight;
	struct PipelineDesc;
}

namespace ZNFramework::Platform
{
#if defined(_WIN32)
	namespace Direct3D
	{
		ZNGraphicsDevice* CreateGraphicsDevice();
		ZNCommandQueue* CreateCommandQueue();
		ZNSwapChain* CreateSwapChain();
		ZNRootSignature* CreateRootSignature();
		ZNShader* CreateShader();
		ZNMesh* CreateMesh();
		ZNTexture* CreateTexture();
		ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth);
		ZNPipeline* CreatePipeline(const PipelineDesc& desc);
		ZNCubeTexture* CreateCubeTexture(uint32 size, uint32 mips, TextureFormat format, uint32 count);
		std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb);
		ZNPicture ReadPicture(const std::vector<uint8>& file);
		ZNConstantBuffer* CreateConstantBuffer();
		ZNTableDescriptorHeap* CreateTableDescriptorHeap();
		ZNDepthStencilBuffer* CreateDepthStencilBuffer();
		ZNMaterial* CreateMaterial();
		uint64 GetUIImage(const ZNRenderTexture& texture, int slot);
	}
	namespace Native = Direct3D;
#elif defined(__APPLE__)
	// What a scene needs. The rest of the list above belongs to the D3D12 renderer.
	namespace Metal
	{
		ZNGraphicsDevice* CreateGraphicsDevice();
		ZNShader* CreateShader();
		ZNMesh* CreateMesh();
		ZNTexture* CreateTexture();
		ZNMaterial* CreateMaterial();
		ZNCubeTexture* CreateCubeTexture(uint32 size, uint32 mips, TextureFormat format, uint32 count);
		std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb);
		ZNPicture ReadPicture(const std::vector<uint8>& file);
		ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth);
		ZNPipeline* CreatePipeline(const PipelineDesc& desc);
		uint64 GetUIImage(const ZNRenderTexture& texture, int slot);
	}
	namespace Native = Metal;
#endif

	inline ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format = TextureFormat::RGBA8, bool depth = true)
	{
		return Native::CreateRenderTexture(width, height, format, depth);
	}
	// Drawn into with ZNRenderCommands, one side at a time. With TextureFormat::Depth it is an array of `count`
	// cubes, also when there is only one (TextureCubeArray in the shader).
	inline ZNCubeTexture* CreateCubeTexture(uint32 size, uint32 mips = 1, TextureFormat format = TextureFormat::RGBA8, uint32 count = 1)
	{
		return Native::CreateCubeTexture(size, mips, format, count);
	}
	inline ZNPipeline* CreatePipeline(const PipelineDesc& desc)
	{
		return Native::CreatePipeline(desc);
	}
	inline ZNShader* CreateShader()
	{
		return Native::CreateShader();
	}
	inline ZNMesh* CreateMesh()
	{
		return Native::CreateMesh();
	}
	inline ZNTexture* CreateTexture()
	{
		return Native::CreateTexture();
	}
	inline ZNMaterial* CreateMaterial()
	{
		return Native::CreateMaterial();
	}
	// From a panorama picture. The same picture at the same size is loaded once and shared.
	inline std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb)
	{
		return Native::LoadCubeTexture(path, faceSize, srgb);
	}

	// The values in a picture file (png, jpg) as they are, without matching colors. Throws when it cannot.
	inline ZNPicture ReadPicture(const std::vector<uint8>& file)
	{
		return Native::ReadPicture(file);
	}

	inline ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return Native::CreateGraphicsDevice();
	}

	// For ImGui::Image, in this frame. A slot is a place for one picture; 8 to 47 are for the app.
	inline uint64 GetUIImage(const ZNRenderTexture& texture, int slot)
	{
		return Native::GetUIImage(texture, slot);
	}

	// The same on every platform.
	ZNModelLoader* CreateModelLoader();
	ZNDirectionalLight* CreateDirectionalLight();
	ZNSpotLight* CreateSpotLight();
	ZNPointLight* CreatePointLight();

#if defined(_WIN32)

	inline ZNCommandQueue* CreateCommandQueue()
	{
		return Native::CreateCommandQueue();
	}
	inline ZNSwapChain* CreateSwapChain()
	{
		return Native::CreateSwapChain();
	}
	inline ZNRootSignature* CreateRootSignature()
	{
		return Native::CreateRootSignature();
	}
	inline ZNConstantBuffer* CreateConstantBuffer()
	{
		return Native::CreateConstantBuffer();
	}
	inline ZNTableDescriptorHeap* CreateTableDescriptorHeap()
	{
		return Native::CreateTableDescriptorHeap();
	}
	inline ZNDepthStencilBuffer* CreateDepthStencilBuffer()
	{
		return Native::CreateDepthStencilBuffer();
	}
#endif
}
