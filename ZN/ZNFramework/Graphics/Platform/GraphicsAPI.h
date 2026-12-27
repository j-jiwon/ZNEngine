#pragma once
#include "ZNFramework.h"
#include <memory>
#include <string>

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
		std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::wstring& path, uint32 faceSize, bool srgb);
		ZNConstantBuffer* CreateConstantBuffer();
		ZNTableDescriptorHeap* CreateTableDescriptorHeap();
		ZNDepthStencilBuffer* CreateDepthStencilBuffer();
		ZNMaterial* CreateMaterial();
		ZNModelLoader* CreateModelLoader();
		ZNDirectionalLight* CreateDirectionalLight();
		ZNSpotLight* CreateSpotLight();
		ZNPointLight* CreatePointLight();
	}
	namespace Native = Direct3D;
#elif defined(__APPLE__)
	// What the effects need. The rest of the list above is still to come.
	namespace Metal
	{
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

#if defined(_WIN32)

	inline ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return Native::CreateGraphicsDevice();
	}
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
	// From a panorama picture. The same picture at the same size is loaded once and shared.
	inline std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::wstring& path, uint32 faceSize, bool srgb)
	{
		return Native::LoadCubeTexture(path, faceSize, srgb);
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
	inline ZNMaterial* CreateMaterial()
	{
		return Native::CreateMaterial();
	}
	inline ZNModelLoader* CreateModelLoader()
	{
		return Native::CreateModelLoader();
	}
	inline ZNDirectionalLight* CreateDirectionalLight()
	{
		return Native::CreateDirectionalLight();
	}
	inline ZNSpotLight* CreateSpotLight()
	{
		return Native::CreateSpotLight();
	}
	inline ZNPointLight* CreatePointLight()
	{
		return Native::CreatePointLight();
	}
#endif
}
