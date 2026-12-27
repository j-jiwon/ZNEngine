#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Graphics/TextureFormat.h"
#include <filesystem>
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
		std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb);
		ZNConstantBuffer* CreateConstantBuffer();
		ZNTableDescriptorHeap* CreateTableDescriptorHeap();
		ZNDepthStencilBuffer* CreateDepthStencilBuffer();
		ZNMaterial* CreateMaterial();
		ZNModelLoader* CreateModelLoader();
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
		std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path& path, uint32 faceSize, bool srgb);
		ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format, bool depth);
		ZNPipeline* CreatePipeline(const PipelineDesc& desc);
	}
	namespace Native = Metal;
#endif

	inline ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format = TextureFormat::RGBA8, bool depth = true)
	{
		return Native::CreateRenderTexture(width, height, format, depth);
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

	inline ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return Native::CreateGraphicsDevice();
	}

	// The same on every platform.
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
	inline ZNModelLoader* CreateModelLoader()
	{
		return Native::CreateModelLoader();
	}
#endif
}
