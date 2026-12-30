#pragma once

#include <windows.h>
#include <wrl.h>
#include <dxgi1_4.h>
#include "DirectX/d3dx12.h"
#include <system_error>
#include <assert.h>
#include <D3Dcompiler.h>

#include "DirectXTex/DirectXTex.h"
#include "DirectXTex/DirectXTex.inl"

#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Graphics/TextureFormat.h"

//#include <DirectXMath.h>
//#include <DirectXCollision.h>
//#include <unordered_map>

using namespace Microsoft::WRL;

inline void ThrowIfFailed(HRESULT hr)
{
    if (FAILED(hr))
    {
        auto msg = std::system_category().message(hr);
		printf("RESULT: 0x%08X\n", hr);
        throw std::exception(msg.c_str());
    }
}

inline DXGI_FORMAT ToDXGI(ZNFramework::TextureFormat format)
{
	switch (format)
	{
	case ZNFramework::TextureFormat::RGBA16F: return DXGI_FORMAT_R16G16B16A16_FLOAT;
	case ZNFramework::TextureFormat::RG8:     return DXGI_FORMAT_R8G8_UNORM;
	case ZNFramework::TextureFormat::R32F:    return DXGI_FORMAT_R32_FLOAT;
	case ZNFramework::TextureFormat::RG11B10F: return DXGI_FORMAT_R11G11B10_FLOAT;
	case ZNFramework::TextureFormat::Depth:   return DXGI_FORMAT_D32_FLOAT;
	default:                                  return DXGI_FORMAT_R8G8B8A8_UNORM;
	}
}

// Of textures that shaders read, vertex shaders included.
constexpr D3D12_RESOURCE_STATES kReadable = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

enum class CBV_REGISTER : uint8
{
	b0,
	b1,
	b2,
	b3,
	b4,

	END
};

enum class SRV_REGISTER : uint8
{
	t0 = static_cast<uint8>(CBV_REGISTER::END),
	t1,
	t2,
	t3,
	t4,
	t5,
	t6,
	t7,
	t8,
	t9,
	t10,
	t11,
	t12,
	t13,
	t14,

	END
};

enum
{
	SWAP_CHAIN_BUFFER_COUNT = 3,   // more than 2: without tearing, one is on screen and one waits for it
	CBV_REGISTER_COUNT = CBV_REGISTER::END,
	SRV_REGISTER_COUNT = static_cast<uint8>(SRV_REGISTER::END) - CBV_REGISTER_COUNT,
	REGISTER_COUNT = CBV_REGISTER_COUNT + SRV_REGISTER_COUNT,   // of one draw, see RootSignature.cpp
};

#ifndef ReleaseCom
#define ReleaseCom(x) { if(x){ x->Release(); x = 0; } }
#endif

//namespace VectorMath {
//	constexpr DirectX::XMFLOAT4X4 Identity4X4() {
//		DirectX::XMFLOAT4X4 i{
//			1.0f, 0.0f, 0.0f, 0.0f,
//			0.0f, 1.0f, 0.0f, 0.0f,
//			0.0f, 0.0f, 1.0f, 0.0f,
//			0.0f, 0.0f, 0.0f, 1.0f };
//
//		return i;
//	}
//} 
/*
namespace VectorMath {
	constexpr DirectX::XMFLOAT4X4 Identity4X4() {
		DirectX::XMFLOAT4X4 i{
			1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 1.0f };

		return i;
	}
} 

namespace D3D12Utils {
    constexpr UINT CalcConstantBufferByteSize(UINT byteSize)
    {
        return (byteSize + 255) & ~255;
    }
	template <typename T>
	
	class UploadBuffer {
	public:

		UploadBuffer(ID3D12Device* device, std::uint32_t elementCount, bool isConstantBuffer)
			: mIsConstantBuffer{ isConstantBuffer } {
			if (isConstantBuffer)
				byteSize = D3D12Utils::CalcConstantBufferByteSize(sizeof(T));

			D3D12_HEAP_PROPERTIES prop{};
			prop.Type = D3D12_HEAP_TYPE_UPLOAD;

			D3D12_RESOURCE_DESC desc{};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = elementCount * byteSize;
			desc.Height = 1;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.Format = DXGI_FORMAT_UNKNOWN;
			desc.SampleDesc.Count = 1;
			desc.SampleDesc.Quality = 0;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
			desc.Flags = D3D12_RESOURCE_FLAG_NONE;

			ThrowIfFailed(device->CreateCommittedResource(
				&prop,
				D3D12_HEAP_FLAG_NONE,
				&desc,
				D3D12_RESOURCE_STATE_GENERIC_READ,
				nullptr,
				IID_PPV_ARGS(&uploadBuffer)));

			ThrowIfFailed(uploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mappedData)));

		}
		~UploadBuffer() {
			if (uploadBuffer)
				uploadBuffer->Unmap(0, nullptr);

			uploadBuffer = nullptr;
		}

		ID3D12Resource* GetResource() const {
			return uploadBuffer.Get();
		}

		void CopyData(int elementIndex, const T& data) {
			memcpy(&mappedData[elementIndex * byteSize], &data, sizeof(T));
		}

		UploadBuffer(const UploadBuffer& rhs) = delete;
		UploadBuffer& operator=(const UploadBuffer& rhs) = delete;

	private:
		bool mIsConstantBuffer{ false };
		std::uint32_t byteSize{};

		Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer{};
		BYTE* mappedData{ nullptr };
	};

	Microsoft::WRL::ComPtr<ID3DBlob> CompileShader(
		const std::wstring& filename,
		const D3D_SHADER_MACRO* defines,
		const std::string& entrypoint,
		const std::string& target);

	Microsoft::WRL::ComPtr<ID3D12Resource> CreateDefaultBuffer(
		ID3D12Device* device,
		ID3D12GraphicsCommandList* cmdList,
		const void* initData,
		UINT64 byteSize,
		Microsoft::WRL::ComPtr<ID3D12Resource>& uploadBuffer);
}
*/