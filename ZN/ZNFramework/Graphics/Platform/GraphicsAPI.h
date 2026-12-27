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
#endif

	inline ZNGraphicsDevice* CreateGraphicsDevice()
	{
		return Direct3D::CreateGraphicsDevice();
	}
	inline ZNCommandQueue* CreateCommandQueue()
	{
		return Direct3D::CreateCommandQueue();
	}
	inline ZNSwapChain* CreateSwapChain()
	{
		return Direct3D::CreateSwapChain();
	}
	inline ZNRootSignature* CreateRootSignature()
	{
		return Direct3D::CreateRootSignature();
	}
	inline ZNShader* CreateShader()
	{
		return Direct3D::CreateShader();
	}
	inline ZNMesh* CreateMesh()
	{
		return Direct3D::CreateMesh();
	}
	inline ZNTexture* CreateTexture()
	{
		return Direct3D::CreateTexture();
	}
	inline ZNRenderTexture* CreateRenderTexture(uint32 width, uint32 height, TextureFormat format = TextureFormat::RGBA8, bool depth = true)
	{
		return Direct3D::CreateRenderTexture(width, height, format, depth);
	}
	inline ZNPipeline* CreatePipeline(const PipelineDesc& desc)
	{
		return Direct3D::CreatePipeline(desc);
	}
	// From a panorama picture. The same picture at the same size is loaded once and shared.
	inline std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::wstring& path, uint32 faceSize, bool srgb)
	{
		return Direct3D::LoadCubeTexture(path, faceSize, srgb);
	}
	inline ZNConstantBuffer* CreateConstantBuffer()
	{
		return Direct3D::CreateConstantBuffer();
	}
	inline ZNTableDescriptorHeap* CreateTableDescriptorHeap()
	{
		return Direct3D::CreateTableDescriptorHeap();
	}
	inline ZNDepthStencilBuffer* CreateDepthStencilBuffer()
	{
		return Direct3D::CreateDepthStencilBuffer();
	}
	inline ZNMaterial* CreateMaterial()
	{
		return Direct3D::CreateMaterial();
	}
	inline ZNModelLoader* CreateModelLoader()
	{
		return Direct3D::CreateModelLoader();
	}
	inline ZNDirectionalLight* CreateDirectionalLight()
	{
		return Direct3D::CreateDirectionalLight();
	}
	inline ZNSpotLight* CreateSpotLight()
	{
		return Direct3D::CreateSpotLight();
	}
	inline ZNPointLight* CreatePointLight()
	{
		return Direct3D::CreatePointLight();
	}
}
