#pragma once
#include "RenderTexture.h"
#include "ZNFramework/Graphics/Effects/ZNLighting.h"

namespace ZNFramework
{
    // What the scene looks like at each pixel, before it is lit.
    class GBufferManager
    {
    public:
        enum Target { BaseColor, Normal, DepthCopy, WorldPos, ARM, Emissive, Count };

        void Init(uint32 width, uint32 height);
        void Resize(uint32 width, uint32 height);

        RenderTexture& Get(Target target) { return textures[target]; }
        SurfaceTextures GetSurface();   // the same for the lighting
        static const char* GetName(Target target);   // in the render graph

        D3D12_CPU_DESCRIPTOR_HANDLE GetBaseColorSRV() const { return textures[BaseColor].GetSRVCpuHandle(); }
        D3D12_CPU_DESCRIPTOR_HANDLE GetNormalSRV()    const { return textures[Normal].GetSRVCpuHandle(); }
        D3D12_CPU_DESCRIPTOR_HANDLE GetDepthCopySRV() const { return textures[DepthCopy].GetSRVCpuHandle(); }
        D3D12_CPU_DESCRIPTOR_HANDLE GetWorldPosSRV()  const { return textures[WorldPos].GetSRVCpuHandle(); }
        D3D12_CPU_DESCRIPTOR_HANDLE GetARMSRV()       const { return textures[ARM].GetSRVCpuHandle(); }
        D3D12_CPU_DESCRIPTOR_HANDLE GetEmissiveSRV()  const { return textures[Emissive].GetSRVCpuHandle(); }
        ID3D12Resource* GetDepthCopyResource() const { return textures[DepthCopy].GetResource(); }

    private:
        RenderTexture textures[Count];
    };
}
