#pragma once
#include "RenderTexture.h"

namespace ZNFramework
{
    class ShadowMap
    {
    public:
        void Init(uint32 width = 2048, uint32 height = 2048);
        void Resize(uint32 width, uint32 height);

        // DSV for shadow pass rendering
        D3D12_CPU_DESCRIPTOR_HANDLE GetDSV() const { return dsvHandle; }

        // SRV for sampling in lighting pass
        D3D12_CPU_DESCRIPTOR_HANDLE GetSRV() const { return texture.GetSRVCpuHandle(); }

        ID3D12Resource* GetResource() const { return texture.GetResource(); }
        RenderTexture& GetTexture() { return texture; }

        uint32 GetWidth() const { return width; }
        uint32 GetHeight() const { return height; }

    private:
        void CreateShadowMapResource();
        void CreateDSV();

    private:
        RenderTexture texture;   // only read as one; drawn into through dsvHandle
        ComPtr<ID3D12DescriptorHeap> dsvHeap;

        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = {};

        uint32 width = 2048;
        uint32 height = 2048;
    };
}
