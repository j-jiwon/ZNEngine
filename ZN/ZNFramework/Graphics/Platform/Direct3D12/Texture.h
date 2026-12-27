#pragma once
#include "ZNFramework/Graphics/ZNTexture.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class Texture : public ZNTexture
	{
	public:
		void Init(const std::wstring& path, bool srgb) override;
		void InitFromMemory(const void* data, size_t size, bool srgb) override;
		void InitSolidColor(uint8 r, uint8 g, uint8 b, uint8 a) override;
		D3D12_CPU_DESCRIPTOR_HANDLE GetCpuHandle() const { return srvHandle; }

	private:
		void CreateTexture(const std::wstring& path);
		void UploadToGPU(const std::string& source);
		void CreateView(const std::string& source, bool srgb);

	private:
		DirectX::ScratchImage image;
		ComPtr<ID3D12Resource> tex2d;
		ComPtr<ID3D12DescriptorHeap> srvHeap;
		D3D12_CPU_DESCRIPTOR_HANDLE srvHandle;
	};
}
