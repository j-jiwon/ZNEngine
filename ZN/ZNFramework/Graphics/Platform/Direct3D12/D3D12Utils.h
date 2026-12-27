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
	default:                                  return DXGI_FORMAT_R8G8B8A8_UNORM;
	}
}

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

	END
};

enum
{
	SWAP_CHAIN_BUFFER_COUNT = 3,   // more than 2: without tearing, one is on screen and one waits for it
	CBV_REGISTER_COUNT = CBV_REGISTER::END,
	SRV_REGISTER_COUNT = static_cast<uint8>(SRV_REGISTER::END) - CBV_REGISTER_COUNT,
	REGISTER_COUNT = CBV_REGISTER_COUNT + SRV_REGISTER_COUNT,

	// Global SRV registers appended after the per-material t0~t5 GBuffer range in the
	// shared root signature's descriptor table (see RootSignature.cpp): shadow map,
	// env cube, IBL irradiance, IBL prefiltered specular, IBL BRDF LUT, occlusion,
	// lamp shadows. The visible
	// skybox (SkyboxPass/SkyboxRenderer) is NOT in this global set — it uses its own
	// dedicated per-pass descriptor heap (t0/t1 local to that shader), same as
	// IBLBaker's own internal textures.
	GLOBAL_SRV_COUNT = 7,

	// Total descriptor count for a heap laid out to match the root signature's single
	// descriptor table (b0~b4 CBVs, then t0~t5 GBuffer + GLOBAL_SRV_COUNT global SRVs).
	// Every dedicated per-pass descriptor heap (DeferredLightingPass,
	// IBLBaker) is sized off this so they can never drift out of sync
	// with the root signature.
	TOTAL_DESCRIPTOR_TABLE_SIZE = CBV_REGISTER_COUNT + SRV_REGISTER_COUNT + GLOBAL_SRV_COUNT,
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