#pragma once
#include "ZNFramework/Graphics/ZNRootSignature.h"
#include "D3D12Utils.h"

namespace ZNFramework
{
	class RootSignature : public ZNRootSignature
	{
	public:
		void Init() override;
	
		ComPtr<ID3D12RootSignature> GetSignature() { return signature; }

	private:
		void CreateRootSignature();
		void CreateSamplerDesc();

	private:
		ComPtr<ID3D12RootSignature> signature;
		D3D12_STATIC_SAMPLER_DESC samplerDesc[3];  // s0: default, s1: shadow comparison, s2: screen clamp
	};
}
